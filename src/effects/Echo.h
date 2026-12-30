// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_ECHO_H
#define _UCHAMELEON_EFFECTS_ECHO_H

#include "dsp/DelayLine.h"
#include "dsp/Filter.h"
#include "dsp/LFO.h"
#include "dsp/Smooth.h"

// Echo with feedback, in the manner of a tape delay.
//
// The delay time glides to a new setting, which bends the pitch of the echoes
// like a change of tape speed. The echoes can be darkened by a low-pass filter
// and their time can be wobbled by `lfo`.
//
// process() returns the echoes alone, without the input.
class Echo
{

public:
    // Longest delay time in seconds, which sets the memory that is used
    Echo(float max_time = 1.0f) :
        lfo(0.5f, LFO_SINE),
        _line((size_t) (max_time * _HEADROOM * DSP_SAMPLE_RATE) + 4),
        _time(0.1f, max_time * 0.5f * DSP_SAMPLE_RATE)
    {
        _max_time = max_time;
    };

    // Delay time in seconds
    void setTime(float value)
    {
        _time.set(clampf(value, 0.001f, _max_time) * DSP_SAMPLE_RATE);
    };

    float getTime()
    {
        return _time.getTarget() * DSP_SAMPLE_PERIOD;
    };

    // Level of each echo relative to the one before, from 0.0 to 1.0. At 1.0
    // the echoes are held for ever.
    void setFeedback(float value)
    {
        _feedback = clampf(value, 0.0f, 1.0f);
    };

    // Frequency in Hz of the low-pass filter on the echoes, 0 for none
    void setFilter(float frequency)
    {
        if (frequency > 0.0f) _filter.setFrequency(frequency);
        _filtered = frequency > 0.0f;
    };

    // Wobble of the delay time by `lfo`, as a share of the time (0.05 is 5%)
    void setModulation(float value)
    {
        _modulation = clampf(value, 0.0f, _HEADROOM - 1.0f);
    };

    void clear()
    {
        _line.clear();
    };

    // False if there was not enough memory for the delay
    bool isValid()
    {
        return _line.isValid();
    };

    DSP_INLINE float process(float value)
    {
        float time = _time.process() * (1.0f + lfo.process() * _modulation);
        float echo = _line.readLinear(time);
        if (_filtered) echo = _filter.lowPass(echo);
        // The clip keeps the level bounded with the feedback at its maximum
        _line.write(softClip(value + echo * _feedback));
        return echo;
    };

    LFO lfo;

private:
    // Room in the buffer for the modulation to lengthen the longest time
    static constexpr float _HEADROOM = 1.1f;

    DelayLine _line;
    Smooth _time; // samples
    OnePole _filter;

    float _max_time;
    float _feedback = 0.5f;
    float _modulation = 0.0f;
    bool _filtered = false;

};

#endif
