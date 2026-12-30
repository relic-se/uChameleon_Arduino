// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_H
#define _UCHAMELEON_H

#include "Arduino.h"
#include <I2S.h>
#include <TLV320AIC3204.h>
#include <Wire.h>

#include "Switch.h"
#include "uChameleonConfig.h"

#define _FRAME_BYTES (2 * sizeof(int32_t))
#define _BUFFER_FRAMES (BUFFER_SIZE / _FRAME_BYTES)

// Input backlog (in frames) beyond which update() drops samples to recover.
// Two of the buffers are always in use by the hardware, so the input can queue
// BUFFER_COUNT - 2 buffers at most. The limit is half of that, which is far
// enough below the maximum to be reached after a stall and above the single
// buffer that is queued in normal running.
#define _MAX_BACKLOG_FRAMES (_BUFFER_FRAMES * ((BUFFER_COUNT - 2) / 2))

// Time in ms which begin() waits for the audio core to start the I2S
#define _I2S_BEGIN_TIMEOUT 1000

// Pin Configuration

#define _PIN_UART_TX 0
#define _PIN_UART_RX 1

#define _PIN_STEMMA_SDA 2
#define _PIN_STEMMA_SCL 3

#define _PIN_RST 4
#define _PIN_MCLK 5
#define _PIN_BCLK 6
#define _PIN_WCLK 7
#define _PIN_DOUT 8
#define _PIN_DIN 9

#define _PIN_BYPASS 10

#define _PIN_BTN0 12
#define _PIN_BTN1 13

#define _PIN_SW0 14
#define _PIN_SW1 15

#define _PIN_LED0 16
#define _PIN_LED1 17

#define _PIN_SDA 20
#define _PIN_SCL 21

// Main clock of the codec in Hz. It is divided down from the system clock, the
// nearest frequency to the preferred one which suits the sample rate is used
// (15 MHz from a 150 MHz system clock, 12.5 MHz from 125 MHz).
#define _MCLK_PREFERRED 15000000
#define _MCLK_MIN 2000000
#define _MCLK_MAX 25000000

#define _PIN_ADC_MUX 22

// Power save pin of the regulator of the Pico, high for its PWM mode. On the
// boards with wifi it is a pin of the wifi chip instead, see beginPowerSupply().
#define _PIN_SMPS_MODE 23
#define _PIN_SMPS_MODE_WIFI 65 // pin 1 of the wifi chip, which the core numbers from 64
#define _PIN_WIFI_CS 25 // on a board with wifi
#define _PIN_VSYS 29    // a third of the supply voltage
#define _PIN_ADC0 26
#define _PIN_ADC1 27
#define _PIN_ADC2 28

#define _ADC_BIT_DEPTH 16

// Time in microseconds for the potentiometer readings to settle after the
// multiplexer (CD4053) is switched. Measured at under 10 us on the board.
#define _ADC_MUX_SETTLE 50

// Smoothing of the potentiometer values, see readPots().
// A reading within _POT_NOISE of the value (as a share of full travel) is
// filtered with a time constant of _POT_STEADY_TIME seconds. From _POT_MOVING
// away it is filtered with _POT_MOVING_TIME, with a gradual change in between.
// The readings on the board vary by about 1% either way.
#define _POT_NOISE 0.015f
#define _POT_MOVING 0.04f
#define _POT_STEADY_TIME 0.5f
#define _POT_MOVING_TIME 0.03f
#define _POT_FIRST_READINGS 16
#define _ADC_MAX ((1 << _ADC_BIT_DEPTH) - 1)

// The PWM of the LEDs runs at a multiple of the sample rate, see beginLeds()
#define _LED_PWM_MULTIPLE_MIN 2
#define _LED_PWM_MULTIPLE_MAX 6

// Range of the volumes of the codec in dB, below which the signal is muted
#define _MIN_DAC_VOLUME -63.5f
#define _MIN_PASSTHROUGH_VOLUME -30.1f

#define _I2C_WIRE Wire
#define _I2C_SPEED 400000 // fast mode (codec maximum)

#define _UART_SERIAL_PORT Serial1

class uChameleon
{

public:
    uChameleon();
    bool begin();

    void setMix(float value);
    void setLevel(float value);
    void setBypass(bool value);
    bool isBypassed();

    // Analog gain of the input, ahead of the ADC, in dB. It is added to
    // INPUT_GAIN, the gain which brings an instrument up to the level of the
    // codec, and the sum is kept within the 0.0 dB to 47.5 dB of the codec.
    // It adds less noise than the same gain applied to the samples, but the
    // input clips sooner by as much.
    void setInputGain(float value);
    float getInputGain();

    // Gain of the line output from -6 dB to 29 dB, which starts at
    // OUTPUT_GAIN. It applies to the dry signal of the mix as well, but not
    // to the true bypass.
    void setOutputGain(int value);
    int getOutputGain();

    // Brightness of the LEDs from 0.0 to 1.0
    void setLed(size_t index, float value);
    void setLeds(float value);
    void setLeds(float left, float right);

    void update();
    void updateControls(size_t samples);

    TLV320AIC3204 codec;

    Switch button0;
    Switch button1;
    Switch switch0;
    Switch switch1;

    float getPot(size_t index);

protected:
    void configure();
    void beginPowerSupply();
    bool beginI2S();
    void beginLeds();
    bool beginMainClock();
    bool setMainClock(uint32_t sys_clk, uint32_t divider);
    bool beginCodec();
    void updateCodec();
    void updatePots();
    void readPots(size_t offset);

private:
    I2S _i2s;
    int32_t _words[_BUFFER_FRAMES * 2]; // a buffer of frames on its way through update()

    bool _configured = false;
    bool _running = false;
    volatile bool _i2s_requested = false, _i2s_started = false;
    size_t _control_timer = 0;

    bool _bypass = true;
    float _mix = 0.0;
    float _level = 1.0;
    uint32_t _led_period = 0; // system clock cycles, 0 until the PWM is set up
    bool _needs_update = true;
    float _input_gain = 0.0; // added to INPUT_GAIN
    int _output_gain = OUTPUT_GAIN;

    float _pots[6] = {};
    bool _pots_valid = false;

};

// User Functions
void updateControl(size_t samples);

// Called for every frame. It is placed in RAM along with what the compiler
// builds into it, like the audio loop which calls it (see update()).
void updateAudio(float *l, float *r) __attribute__((section(".time_critical.updateAudio")));

// Global Instance
extern uChameleon uchameleon;

extern void loop();

#ifndef SINGLE_CORE
extern bool core1_separate_stack;
extern void setup1();
extern void loop1();
#endif


#define RECIP_SAMPLE_RATE (1.0 / SAMPLE_RATE)

extern float global_rate_scale, global_W_scale;
extern uint8_t global_tick;
static void control_tick(size_t samples) {
    global_rate_scale = (float)samples * RECIP_SAMPLE_RATE;
    global_W_scale = (2.0 * PI) * RECIP_SAMPLE_RATE;
    global_tick++;
};

#endif
