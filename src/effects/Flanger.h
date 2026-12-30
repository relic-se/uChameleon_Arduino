// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_FLANGER_H
#define _UCHAMELEON_EFFECTS_FLANGER_H

#include "dsp/DelayLine.h"
#include "dsp/LFO.h"
#include "dsp/Smooth.h"

// Flanger: the input is added to a copy of itself with a short delay which is
// swept by `lfo`, between the delay which is set and the longest delay.
//
// The sum is made here, so process() returns the complete effect. Use it with
// the mix of the pedal at 1.0.
class Flanger
{

public:
    // Longest delay time in seconds
    Flanger(float max_time = 0.008f) :
        lfo(1.0f, LFO_SINE),
        _line((size_t) (max_time * DSP_SAMPLE_RATE) + 4),
        _delay(0.05f, 0.001f * DSP_SAMPLE_RATE)
    {
        _max_delay = max_time * DSP_SAMPLE_RATE;
    };

    // Shortest delay time of the sweep in seconds
    void setDelay(float value)
    {
        _delay.set(clampf(value * DSP_SAMPLE_RATE, 1.0f, _max_delay));
    };

    // Extent of the sweep from the shortest to the longest delay, 0.0 to 1.0
    void setDepth(float value)
    {
        _depth = clampf(value, 0.0f, 1.0f);
    };

    // Rate of the sweep in Hz
    void setRate(float value)
    {
        lfo.setRate(value);
    };

    // Share of the delayed signal which is fed back into the delay, from 0.0
    // to 1.0, for a more pronounced, ringing effect
    void setFeedback(float value)
    {
        _feedback = clampf(value, 0.0f, 1.0f);
    };

    // Subtract the delayed signal instead of adding it, which removes the
    // bass and gives a thinner sound
    void setInvert(bool value)
    {
        _sign = value ? -1.0f : 1.0f;
    };

    // False if there was not enough memory for the delay
    bool isValid()
    {
        return _line.isValid();
    };

    DSP_INLINE float process(float value)
    {
        float delay = _delay.process();
        delay += (_max_delay - delay) * _depth * (lfo.process() * 0.5f + 0.5f);
        float delayed = _line.readLinear(delay);
        // The clip keeps the level bounded with the feedback at its maximum
        _line.write(softClip(value + delayed * _feedback));
        return (value + delayed * _sign) * 0.5f;
    };

    LFO lfo;

private:
    DelayLine _line;
    Smooth _delay; // samples

    float _max_delay; // samples
    float _depth = 1.0f;
    float _feedback = 0.25f;
    float _sign = 1.0f;

};

#endif
