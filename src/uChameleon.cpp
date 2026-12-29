// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "uChameleon.h"

#include <numeric>
#include <pico/stdlib.h>

uChameleon uchameleon;

float global_rate_scale = 0.0, global_W_scale = 0.0;
uint8_t global_tick = 0;

void loop()
{
    #ifdef SINGLE_CORE
    uchameleon.update();
    #else
    // MIDI.read(); // Read MIDI UART messages
    while (rp2040.fifo.available()) {
        uchameleon.updateControls(rp2040.fifo.pop());
    }
    #endif
};

#ifndef SINGLE_CORE

bool core1_separate_stack = true;

void setup1()
{
    // Do nothing
};

void loop1()
{
    uchameleon.update();
};

#endif

uChameleon::uChameleon() :
    codec(SAMPLE_RATE, BIT_DEPTH),
    button0(_PIN_BTN0),
    button1(_PIN_BTN1),
    switch0(_PIN_SW0),
    switch1(_PIN_SW1),
    _i2s(INPUT_PULLUP)
{
    // This runs during static initialisation, before other global objects
    // (Wire, Serial1) are guaranteed to exist, so only plain GPIO is set up
    // here. Everything else is configured in begin().

    // Hold the pedal in true bypass until begin() has run
    pinMode(_PIN_BYPASS, OUTPUT);
    digitalWrite(_PIN_BYPASS, LOW);

    pinMode(_PIN_ADC_MUX, OUTPUT);
    digitalWrite(_PIN_ADC_MUX, LOW);
};

// With a main clock, arduino-pico divides the system clock by whole numbers
// only, so that MCLK, BCLK and LRCLK stay locked to each other. The system
// clock therefore has to be a multiple of the clocks of both PIO programs or
// the sample rate ends up well off (50 kHz instead of 48 kHz with the clock
// chosen by I2S::setSysClk at 32-bit). An exact multiple is usually not
// possible with the system PLL, so the nearest clock above it is used: at
// 48 kHz this is 147.6 MHz, which gives a sample rate of 48046.875 Hz (+0.1%).
static bool setAudioSysClk()
{
    const uint32_t mclk_pio = (uint32_t) SAMPLE_RATE * _MCLK_MULTIPLIER * 2;
    const uint32_t bclk_pio = (uint32_t) SAMPLE_RATE * BIT_DEPTH * 2 * 4;
    const uint64_t unit = std::lcm((uint64_t) mclk_pio, (uint64_t) bclk_pio);
    if (unit > F_CPU) return false;

    // Try the highest multiple within the nominal system clock first. Never
    // go below the exact multiple: the dividers are rounded down, so a slower
    // system clock would select the next divider and a far higher rate.
    for (uint64_t target = F_CPU / unit * unit; target >= unit; target -= unit) {
        const uint32_t first = (uint32_t) ((target + 999) / 1000);
        const uint32_t last = first + first / 200; // within 0.5%
        for (uint32_t khz = first; khz <= last; khz++) {
            uint vco, postdiv1, postdiv2;
            if (check_sys_clock_khz(khz, &vco, &postdiv1, &postdiv2)) {
                return set_sys_clock_khz(khz, false);
            }
        }
    }
    return false;
};

void uChameleon::configure()
{
    if (_configured) return;
    _configured = true;

    // Configure SysClk
    // Falls back to the clock chosen by the I2S library, with which the codec
    // still runs in step with the bus but possibly at a different sample rate
    if (!setAudioSysClk()) _i2s.setSysClk(SAMPLE_RATE);

    analogReadResolution(_ADC_BIT_DEPTH);
    analogWriteResolution(_ADC_BIT_DEPTH);
    analogWriteFreq(_PWM_FREQUENCY);

    pinMode(_PIN_LED0, OUTPUT);
    analogWrite(_PIN_LED0, 0);

    pinMode(_PIN_LED1, OUTPUT);
    analogWrite(_PIN_LED1, 0);

    // MIDI UART
    _UART_SERIAL_PORT.setRX(_PIN_UART_RX);
    _UART_SERIAL_PORT.setTX(_PIN_UART_TX);
    _UART_SERIAL_PORT.begin(31250);

    // Codec I2C
    _I2C_WIRE.setSDA(_PIN_SDA);
    _I2C_WIRE.setSCL(_PIN_SCL);
    _I2C_WIRE.setClock(_I2C_SPEED);
    _I2C_WIRE.begin();

    // I2S
    _i2s.setBCLK(_PIN_BCLK); // LRCLK is BCLK + 1
    _i2s.setDOUT(_PIN_DOUT);
    _i2s.setDIN(_PIN_DIN);
    _i2s.setMCLK(_PIN_MCLK);
    _i2s.setMCLKmult(_MCLK_MULTIPLIER);
    _i2s.setFrequency(SAMPLE_RATE);
    _i2s.setBitsPerSample(BIT_DEPTH);
    _i2s.setStereo(CHANNEL_COUNT > 1);
    _i2s.setBuffers(BUFFER_COUNT, BUFFER_SIZE / sizeof(int32_t));
};

bool uChameleon::begin()
{
    if (_running) return false;

    configure();

    // I2S Init
    // The codec is clocked from MCLK, so the clocks must be running before
    // the codec is configured.
    if (!_i2s.begin()) return false;

    if (!beginCodec()) {
        _i2s.end();
        return false;
    }

    /// Initial Control State
    _needs_update = true;
    updateCodec();

    // Discard the input that was captured while the codec was starting up
    int32_t l_word, r_word;
    while (_i2s.available()) {
        _i2s.read32(&l_word, &r_word);
    }

    // Allow filter and LFO updates to run during setup
    _control_timer = SAMPLE_RATE / CONTROL_RATE; // Initiate first control update
    control_tick(_control_timer);
    _running = true;

    return true;
};

bool uChameleon::beginCodec()
{
    // Codec Init
    // The codec uses the main clock from the I2S bus directly, without its
    // PLL. begin() leaves the DAC and ADC volumes at their minimum, they are
    // set below and by updateCodec().
    if (!codec.setClockMCLKDirect(_MCLK_MULTIPLIER)) return false;
    if (!codec.begin(_PIN_RST, _I2C_WIRE)) return false;

    bool ok = true;

    // Codec Configuration

    /// Connect Input to MICPGA
    /// Left: balanced input 2 (IN2L positive, IN2R negative)
    ok &= codec.connectLeftInput(TLV320AIC3204_INPUT_2, TLV320AIC3204_IMPEDANCE_40K, true);
    ok &= codec.setLeftInputGain(0.0); // dB
    if (CHANNEL_COUNT > 1) {
        /// Right: balanced input 3 (IN3R positive, IN3L negative). Input 2 is
        /// not available to the right channel as a balanced pair, both of its
        /// pins are used by the left channel.
        ok &= codec.connectRightInput(TLV320AIC3204_INPUT_3, TLV320AIC3204_IMPEDANCE_40K, true);
        ok &= codec.setRightInputGain(0.0); // dB
    }

    /// Setup DAC Output
    ok &= codec.enableLeftDAC();
    ok &= codec.enableLeftDACtoLeftLineOutput();
    if (CHANNEL_COUNT > 1) {
        ok &= codec.enableRightDAC();
        ok &= codec.enableRightDACtoRightLineOutput();
    }

    /// Setup ADC Input
    ok &= codec.setLeftADCVolume(0.0); // dB
    ok &= codec.enableLeftADC();
    ok &= codec.disableLeftADCMute();
    if (CHANNEL_COUNT > 1) {
        ok &= codec.setRightADCVolume(0.0); // dB
        ok &= codec.enableRightADC();
        ok &= codec.disableRightADCMute();
    }

    /// Setup Passthrough Input Mixer
    ok &= codec.enableLeftInputPassthrough();
    ok &= codec.enableLeftInputtoLeftLineOutput();
    if (CHANNEL_COUNT > 1) {
        ok &= codec.enableRightInputPassthrough();
        ok &= codec.enableRightInputtoRightLineOutput();
    }

    /// Line Output
    ok &= codec.enableLeftLineOutput();
    ok &= codec.setLeftLineOutputGain(0); // dB
    ok &= codec.disableLeftLineOutputMute();
    if (CHANNEL_COUNT > 1) {
        ok &= codec.enableRightLineOutput();
        ok &= codec.setRightLineOutputGain(0); // dB
        ok &= codec.disableRightLineOutputMute();
    }

    return ok;
};

void uChameleon::updateCodec()
{
    if (!_needs_update) return;
    _needs_update = false;

    bool dac_muted = _bypass || _mix <= 0.01 || _level <= 0.01;
    if (dac_muted) codec.enableLeftDACMute();
    else codec.disableLeftDACMute();
    if (CHANNEL_COUNT > 1) {
        if (dac_muted) codec.enableRightDACMute();
        else codec.disableRightDACMute();
    }

    float dac_volume = -63.5 * (1.0 - min(_mix * 2.0, 1.0) * _level);
    codec.setLeftDACVolume(dac_volume);
    if (CHANNEL_COUNT > 1) {
        codec.setRightDACVolume(dac_volume);
    }

    // The passthrough volume only reaches -30.1 dB, below that it is muted
    float input_volume = 0.0;
    if (!_bypass && (_mix >= 0.99 || _level <= 0.01)) {
        input_volume = TLV320AIC3204_VOLUME_MUTED;
    } else if (!_bypass) {
        input_volume = -30.1 * (1.0 - min(2.0 - _mix * 2.0, 1.0) * _level);
    }
    codec.setLeftInputPassthroughVolume(input_volume);
    if (CHANNEL_COUNT > 1) {
        codec.setRightInputPassthroughVolume(input_volume);
    }

    digitalWrite(_PIN_BYPASS, !_bypass);
};

void uChameleon::updatePots()
{
    for (size_t i = 0; i < 3; i++) {
        _pots[i] = (float) analogRead(_PIN_ADC0 + i) / _ADC_MAX;
    }

    digitalWrite(_PIN_ADC_MUX, HIGH);
    delay(1);

    for (size_t i = 0; i < 3; i++) {
        _pots[3 + i] = (float) analogRead(_PIN_ADC0 + i) / _ADC_MAX;
    }

    digitalWrite(_PIN_ADC_MUX, LOW);
};

float uChameleon::getPot(size_t index)
{
    index %= 6;
    return _pots[index];
};

void uChameleon::setMix(float value)
{
    value = constrain(value, 0.0, 1.0);
    if (abs(value - _mix) > 0.001) {
        _mix = value;
        _needs_update = true;
    }
};

void uChameleon::setLevel(float value)
{
    value = constrain(value, 0.0, 1.0);
    if (abs(value - _level) > 0.001) {
        _level = value;
        _needs_update = true;
    }
};

void uChameleon::setBypass(bool value)
{
    if (value != _bypass) {
        _bypass = value;
        _needs_update = true;
    }
};

bool uChameleon::isBypassed()
{
    return _bypass;
};

// Sample conversion between signed 32-bit I2S words and floats in [-1.0, 1.0].
// Everything stays in single precision so that it runs on the FPU.

#define _SAMPLE_SCALE 2147483648.0f // 2^31
#define _SAMPLE_WORD_MAX 2147483520 // largest int32_t that a float can hold exactly

static inline float word_to_float(int32_t word)
{
    return (float) word * (1.0f / _SAMPLE_SCALE);
};

static inline int32_t float_to_word(float value)
{
    value *= _SAMPLE_SCALE;
    if (value >= (float) _SAMPLE_WORD_MAX) return _SAMPLE_WORD_MAX;
    if (value <= -_SAMPLE_SCALE) return INT32_MIN;
    return (int32_t) value;
};

void uChameleon::update()
{
    if (!_running) return;

    if (_control_timer >= SAMPLE_RATE / CONTROL_RATE) {
        // Update control logic
        #ifndef SINGLE_CORE
        // Trigger on core0. Never block the audio core: if core0 has fallen
        // behind and the FIFO is full, this control update is skipped.
        rp2040.fifo.push_nb(_control_timer);
        #else
        updateControls(_control_timer);
        #endif

        _control_timer = 0;
    }

    size_t count = 0;

    // If this core fell behind, the output ran dry while input piled up.
    // Processing that backlog would leave it queued in the output for good,
    // heard as extra latency, so drop it instead.
    size_t backlog = _i2s.available() / _FRAME_BYTES;
    if (_MAX_BACKLOG_FRAMES > 0 && backlog > _MAX_BACKLOG_FRAMES) {
        int32_t l_drop, r_drop;
        for (; backlog > 0; backlog--) {
            if (!_i2s.read32(&l_drop, &r_drop)) break;
            count++;
        }
    }

    // Fill buffer
    size_t limit = count + _BUFFER_FRAMES;
    int32_t l_word = 0, r_word = 0;
    float l = 0.0, r = 0.0;
    while (count < limit && _i2s.available() >= (int) _FRAME_BYTES) {
        // Read left and right samples from input buffer
        if (!_i2s.read32(&l_word, &r_word)) continue;
        count++;

        // Convert integer words to float values
        l = word_to_float(l_word);
        if (CHANNEL_COUNT > 1) {
            r = word_to_float(r_word);
        }

        // Process audio through user code
        updateAudio(&l, &r);

        // Convert float values to integer words
        l_word = float_to_word(l);
        if (CHANNEL_COUNT > 1) {
            r_word = float_to_word(r);
        }

        // Send left and right samples to output buffer
        _i2s.write32(l_word, r_word);
    }

    _control_timer += count;
};

void uChameleon::updateControls(size_t samples)
{
    // Update controls
    updatePots();
    button0.update();
    button1.update();
    switch0.update();
    switch1.update();

    // Update values needed for processing filters and LFOs
    control_tick(samples);

    #ifdef SINGLE_CORE
    // Read MIDI UART messages
    // MIDI.read();
    #endif

    // Run user control code
    updateControl(samples);

    // Update mix, level, and bypass
    updateCodec();
};
