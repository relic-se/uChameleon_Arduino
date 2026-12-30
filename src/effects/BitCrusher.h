// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_BITCRUSHER_H
#define _UCHAMELEON_EFFECTS_BITCRUSHER_H

#include "dsp/Util.h"

// Reduces the resolution (bit depth) and the sample rate of the signal, for
// the sound of early digital equipment.
class BitCrusher
{

public:
    BitCrusher(float bits = 8.0f, float rate = DSP_SAMPLE_RATE)
    {
        setBits(bits);
        setRate(rate);
    };

    // Resolution in bits, from 1.0 to 24.0. It does not have to be whole.
    void setBits(float value)
    {
        _steps = exp2f(clampf(value, 1.0f, 24.0f) - 1.0f);
    };

    // Sample rate in Hz, up to the sample rate of the device
    void setRate(float value)
    {
        _increment = clampf(value, 1.0f, DSP_SAMPLE_RATE) * DSP_SAMPLE_PERIOD;
    };

    DSP_INLINE float process(float value)
    {
        // Take a new sample of the input at the reduced rate and hold it
        _phase += _increment;
        if (_phase >= 1.0f) {
            _phase -= 1.0f;
            float steps = _steps;
            _held = floorf(value * steps + 0.5f) / steps;
        }
        return _held;
    };

private:
    float _steps, _increment;
    float _phase = 1.0f;
    float _held = 0.0f;

};

#endif
