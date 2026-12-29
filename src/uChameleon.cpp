// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "uChameleon.h"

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
    _i2s(INPUT_PULLUP),
    button0(_PIN_BTN0),
    button1(_PIN_BTN1),
    switch0(_PIN_SW0),
    switch1(_PIN_SW1)
{
    analogReadResolution(_ADC_BIT_DEPTH);
    analogWriteResolution(_ADC_BIT_DEPTH);
    analogWriteFreq(_PWM_FREQUENCY);

    _UART_SERIAL_PORT.setRX(_PIN_UART_RX);
    _UART_SERIAL_PORT.setTX(_PIN_UART_TX);

    _i2s.setBCLK(_PIN_BCLK); // LRCLK is BCLK + 1
    _i2s.setDOUT(_PIN_DOUT);
    _i2s.setDIN(_PIN_DIN);
    _i2s.setFrequency(SAMPLE_RATE);
    _i2s.setBitsPerSample(BIT_DEPTH);
    _i2s.setStereo(CHANNEL_COUNT > 1);
    _i2s.setBuffers(BUFFER_COUNT, BUFFER_SIZE / sizeof(uint32_t));

    pinMode(_PIN_BYPASS, OUTPUT);
    digitalWrite(_PIN_BYPASS, LOW);

    pinMode(_PIN_LED0, OUTPUT);
    analogWrite(_PIN_LED0, 0);

    pinMode(_PIN_LED1, OUTPUT);
    analogWrite(_PIN_LED1, 0);

    _I2C_WIRE.setSDA(_PIN_SDA);
    _I2C_WIRE.setSCL(_PIN_SCL);
    _I2C_WIRE.setClock(_I2C_SPEED);
    
    pinMode(_PIN_ADC_MUX, OUTPUT);
    digitalWrite(_PIN_ADC_MUX, LOW);
};

bool uChameleon::begin()
{
    if (_running) return false;

    // Configure SysClk
    _i2s.setSysClk(SAMPLE_RATE);

    // MIDI UART
    _UART_SERIAL_PORT.begin(31250);

    // Codec Init
    _I2C_WIRE.begin();
    if (!codec.begin(_PIN_RST, _I2C_WIRE)) return false;
    _active = true;

    // Codec Configuration

    /// Connect Input to MICPGA
    codec.connectLeftInput(TLV320AIC3204_INPUT_2, TLV320AIC3204_IMPEDANCE_40K, true);
    codec.setLeftInputGain(0.0); // dB
    if (CHANNEL_COUNT > 1) {
        codec.connectRightInput(TLV320AIC3204_INPUT_2, TLV320AIC3204_IMPEDANCE_40K, true);
        codec.setRightInputGain(0.0); // dB
    }

    /// Setup DAC Output
    codec.enableLeftDAC();
    codec.enableLeftDACtoLeftLineOutput();
    if (CHANNEL_COUNT > 1) {
        codec.enableRightDAC();
        codec.enableRightDACtoRightLineOutput();
    }

    /// Setup ADC Input
    codec.setLeftADCVolume(0.0); // dB
    codec.enableLeftADC();
    codec.disableLeftADCMute();
    if (CHANNEL_COUNT > 1) {
        codec.setRightADCVolume(0.0); // dB
        codec.enableRightADC();
        codec.disableRightADCMute();
    }

    /// Setup Passthrough Input Mixer
    codec.enableLeftInputPassthrough();
    codec.enableLeftInputtoLeftLineOutput();
    if (CHANNEL_COUNT > 1) {
        codec.enableRightInputPassthrough();
        codec.enableRightInputtoRightLineOutput();
    }

    /// Line Output
    codec.enableLeftLineOutput();
    codec.setLeftLineOutputGain(0); // dB
    codec.disableLeftLineOutputMute();
    if (CHANNEL_COUNT > 1) {
        codec.enableRightLineOutput();
        codec.setRightLineOutputGain(0); // dB
        codec.disableRightLineOutputMute();
    }

    /// Initial Control State
    updateCodec();

    // I2S Init
    _i2s.begin();
    
    // Allow filter and LFO updates to run during setup
    _control_timer = SAMPLE_RATE / CONTROL_RATE; // Initiate first control update
    control_tick(_control_timer);
    _running = true;

    return true;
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

    float input_volume = 0.0;
    if (!_bypass && _mix >= 0.99) {
        input_volume = -99.9;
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
        _pots[i] = (float) analogRead(_PIN_ADC0 + i) / __UINT32_MAX__;
    }

    digitalWrite(_PIN_ADC_MUX, HIGH);
    delay(1);

    for (size_t i = 0; i < 3; i++) {
        _pots[3 + i] = (float) analogRead(_PIN_ADC0 + i) / __UINT32_MAX__;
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

void uChameleon::update()
{
    if (!_running) return;

    if (_control_timer >= SAMPLE_RATE / CONTROL_RATE) {
        // Update control logic
        #ifndef SINGLE_CORE
        rp2040.fifo.push(_control_timer); // trigger on core0
        #else
        updateControls(_control_timer);
        #endif

        _control_timer = 0;
    }

    // Fill buffer
    size_t count = 0;
    int32_t l_word = 0, r_word = 0;
    float l = 0.0, r = 0.0;
    while (count < BUFFER_SIZE && _i2s.available()) {
        // Read left and right samples from input buffer
        if (!_i2s.read32(&l_word, &r_word)) continue;
        count++;

        // Convert integer words to float values
        l = constrain((float) l_word / __INT32_MAX__, -1.0, 1.0);
        if (CHANNEL_COUNT > 1) {
            r = constrain((float) r_word / __INT32_MAX__, -1.0, 1.0);
        }

        // Process audio through user code
        updateAudio(&l, &r);

        // Convert float values to integer words
        l_word = (uint32_t)(constrain(l, -1.0, 1.0) * __INT32_MAX__);
        if (CHANNEL_COUNT > 1) {
            r_word = (uint32_t)(constrain(r, -1.0, 1.0) * __INT32_MAX__);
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
