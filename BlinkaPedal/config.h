// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _CONFIG_H
#define _CONFIG_H

#define PIN_I2S_MCLK    3
#define PIN_I2S_BCLK    4
#define PIN_I2S_LRCLK   5
#define PIN_I2S_DOUT    6
#define PIN_I2S_DIN     7
#define PIN_BTN0        10
#define PIN_BTN1        11
#define PIN_I2C_SDA     20
#define PIN_I2C_SCL     21
#define PIN_LED0        22
#define PIN_ADC_0       26
#define PIN_ADC_1       27
#define PIN_ADC_2       28

#define I2C_WIRE        Wire1
#define I2C_SPEED       1000000 // fast mode plus

#define SAMPLE_RATE     48000
#define BITS_PER_SAMPLE 16
#define CHANNEL_COUNT   1

#endif
