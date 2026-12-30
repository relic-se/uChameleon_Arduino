// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_ENVELOPE_H
#define _UCHAMELEON_DSP_ENVELOPE_H

#include "dsp/Util.h"

// Envelope follower: tracks the level of a signal (0.0 to 1.0)
class Envelope
{

public:
    // Times in seconds for the envelope to rise to and fall from the signal
    Envelope(float attack = 0.002f, float release = 0.1f)
    {
        setAttack(attack);
        setRelease(release);
    };

    void setAttack(float value)
    {
        _attack = timeToShare(value);
    };

    void setRelease(float value)
    {
        _release = timeToShare(value);
    };

    // Latest level
    float get()
    {
        return _value;
    };

    DSP_INLINE float process(float value)
    {
        value = fabsf(value);
        return _value += (value > _value ? _attack : _release) * (value - _value);
    };

private:
    float _attack, _release;
    float _value = 0.0f;

};

#endif
