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

// Audio Configuration

#ifndef SAMPLE_RATE
#define SAMPLE_RATE 48000
#endif

#ifndef BIT_DEPTH
#define BIT_DEPTH 32
#endif

#ifndef CHANNEL_COUNT
#define CHANNEL_COUNT 1
#endif

#ifndef BUFFER_COUNT
#define BUFFER_COUNT 6
#endif

// Size of each I2S buffer in bytes. With 32-bit samples a frame is two words,
// so 128 bytes is 16 frames (0.33 ms at 48 kHz). The round trip from input to
// output takes about 2 ms with 128 bytes and 4.8 ms with 512 bytes.
//
// On a single core the control update runs between buffers and holds up the
// audio while it does, so the buffers are larger to cover it.
#ifndef BUFFER_SIZE
#ifdef SINGLE_CORE
#define BUFFER_SIZE 256
#else
#define BUFFER_SIZE 128
#endif
#endif

#define _FRAME_BYTES (2 * sizeof(int32_t))
#define _BUFFER_FRAMES (BUFFER_SIZE / _FRAME_BYTES)

// Input backlog (in frames) beyond which update() drops samples to recover.
// Two of the buffers are always in use by the hardware, so the input can queue
// BUFFER_COUNT - 2 buffers at most. The limit is half of that, which is far
// enough below the maximum to be reached after a stall and above the single
// buffer that is queued in normal running.
#define _MAX_BACKLOG_FRAMES (_BUFFER_FRAMES * ((BUFFER_COUNT - 2) / 2))

#ifndef CONTROL_RATE
#define CONTROL_RATE 32 // hz
#endif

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

#define _PWM_FREQUENCY 100000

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
    bool beginMainClock();
    bool setMainClock(uint32_t sys_clk, uint32_t divider);
    bool beginCodec();
    void updateCodec();
    void updatePots();
    void readPots(size_t offset);

private:
    I2S _i2s;

    bool _configured = false;
    bool _running = false;
    size_t _control_timer = 0;

    bool _bypass = true;
    float _mix = 0.0;
    float _level = 1.0;
    bool _needs_update = true;

    float _pots[6] = {};
    bool _pots_valid = false;

};

// User Functions
void updateControl(size_t samples);
void updateAudio(float *l, float *r);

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
