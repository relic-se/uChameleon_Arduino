// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_UTIL_H
#define _UCHAMELEON_DSP_UTIL_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "uChameleonConfig.h"

// Everything in dsp/ and effects/ works on single precision floats, with
// samples in the range of -1.0 to 1.0, so that it runs on the FPU of the
// microcontroller. Take care to write constants with the `f` suffix, a
// constant without it turns the whole expression into double precision, which
// is calculated in software.

#define DSP_PI 3.14159265358979f
#define DSP_SAMPLE_RATE ((float) SAMPLE_RATE)
#define DSP_SAMPLE_PERIOD (1.0f / (float) SAMPLE_RATE)

static inline float clampf(float value, float minimum, float maximum)
{
    return value < minimum ? minimum : (value > maximum ? maximum : value);
};

static inline float lerpf(float a, float b, float position)
{
    return a + (b - a) * position;
};

static inline float dbToGain(float db)
{
    return powf(10.0f, db * 0.05f);
};

static inline float gainToDb(float gain)
{
    return 20.0f * log10f(gain > 1e-9f ? gain : 1e-9f);
};

static inline float semitonesToRatio(float semitones)
{
    return exp2f(semitones * (1.0f / 12.0f));
};

// Share of the distance to its target which a one-pole filter moves on each
// sample, for a time constant in seconds
static inline float timeToShare(float time)
{
    if (time <= 0.0f) return 1.0f;
    return 1.0f - expf(-DSP_SAMPLE_PERIOD / time);
};

// Sine of a phase from 0.0 to 1.0 (one cycle), within 0.1% of full scale.
// It is cheap enough to call for every sample.
static inline float fastSin(float phase)
{
    float x = phase < 0.5f ? phase : phase - 1.0f;
    float y = 8.0f * x - 16.0f * x * fabsf(x);
    return 0.225f * (y * fabsf(y) - y) + y;
};

// Tangent of an angle from 0 to 1.42 radians, within 4% (1% up to 1.2)
static inline float fastTan(float x)
{
    float x2 = x * x;
    return x * (15.0f - x2) / (15.0f - 6.0f * x2);
};

// Limits a sample to -1.0 to 1.0 with a smooth knee. Samples below about 0.3
// are passed almost unchanged.
static inline float softClip(float value)
{
    if (value >= 1.5f) return 1.0f;
    if (value <= -1.5f) return -1.0f;
    return value - (4.0f / 27.0f) * value * value * value;
};

#endif
