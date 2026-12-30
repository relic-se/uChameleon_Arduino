// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_CHORUS_H
#define _UCHAMELEON_EFFECTS_CHORUS_H

#include "dsp/DelayLine.h"
#include "dsp/LFO.h"
#include "dsp/Smooth.h"

#define CHORUS_MAX_VOICES 4

// Chorus of up to four voices.
//
// Each voice is a copy of the input with a delay time which is swept by `lfo`,
// and so drifts in and out of tune. The voices are spread evenly over the
// cycle of the LFO.
//
// process() returns the voices alone, without the input.
class Chorus
{

public:
    // Longest delay time in seconds, which sets the memory that is used
    Chorus(float max_time = 0.06f) :
        lfo(0.5f, LFO_SINE),
        _line((size_t) (max_time * DSP_SAMPLE_RATE) + 4),
        _time(0.05f, max_time * 0.5f * DSP_SAMPLE_RATE)
    {
        _max_time = max_time;
        setVoices(2);
    };

    void setVoices(size_t value)
    {
        if (value < 1) value = 1;
        else if (value > CHORUS_MAX_VOICES) value = CHORUS_MAX_VOICES;
        _level = 1.0f / (float) value;
        _spread = 1.0f / (float) value;
        _voices = value;
    };

    // Delay time in seconds which the voices are swept around
    void setTime(float value)
    {
        _time.set(clampf(value, 0.0f, _max_time) * DSP_SAMPLE_RATE);
    };

    // Sweep to each side of the delay time as a share of it, from 0.0 to 1.0
    void setDepth(float value)
    {
        _depth = clampf(value, 0.0f, 1.0f);
    };

    // Rate of the sweep in Hz
    void setRate(float value)
    {
        lfo.setRate(value);
    };

    // False if there was not enough memory for the delay
    bool isValid()
    {
        return _line.isValid();
    };

    DSP_INLINE float process(float value)
    {
        _line.write(value);
        lfo.process();
        float time = _time.process();
        float sweep = time * _depth;
        float output = 0.0f;
        size_t voices = _voices;
        for (size_t i = 0; i < voices; i++) {
            output += _line.readCubic(time + sweep * lfo.get(_spread * (float) i));
        }
        return output * _level;
    };

    LFO lfo;

private:
    DelayLine _line;
    Smooth _time; // samples

    float _max_time;
    float _depth = 0.5f;
    size_t _voices;
    float _level, _spread;

};

#endif
