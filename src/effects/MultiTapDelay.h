// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_MULTITAPDELAY_H
#define _UCHAMELEON_EFFECTS_MULTITAPDELAY_H

#include "dsp/DelayLine.h"
#include "dsp/Smooth.h"

#define MULTITAP_MAX_TAPS 8

typedef struct {
    float position; // 0.0 to 1.0 of the delay time
    float level;    // 0.0 to 1.0
} Tap;

// Delay with a number of echoes at set positions within the delay time, to
// play a rhythm. The pattern repeats through the feedback, which is taken from
// the end of the delay time.
//
// process() returns the echoes alone, without the input.
class MultiTapDelay
{

public:
    // Longest delay time in seconds, which sets the memory that is used
    MultiTapDelay(float max_time = 1.0f) :
        _line((size_t) (max_time * DSP_SAMPLE_RATE) + 4),
        _time(0.1f, max_time * 0.5f * DSP_SAMPLE_RATE)
    {
        _max_time = max_time;
        _taps[0] = { 1.0f, 1.0f };
    };

    // Delay time in seconds, the length of the pattern
    void setTime(float value)
    {
        _time.set(clampf(value, 0.001f, _max_time) * DSP_SAMPLE_RATE);
    };

    float getTime()
    {
        return _time.getTarget() * DSP_SAMPLE_PERIOD;
    };

    // Level of each repeat of the pattern relative to the one before
    void setFeedback(float value)
    {
        _feedback = clampf(value, 0.0f, 1.0f);
    };

    void setTaps(size_t count, const Tap *taps)
    {
        if (count > MULTITAP_MAX_TAPS) count = MULTITAP_MAX_TAPS;
        // Silence the echoes while the taps are replaced, the audio may be
        // processed (on the other core) part of the way through
        _count = 0;
        for (size_t i = 0; i < count; i++) {
            _taps[i].position = clampf(taps[i].position, 0.0f, 1.0f);
            _taps[i].level = clampf(taps[i].level, 0.0f, 1.0f);
        }
        _count = count;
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
        float time = _time.process();
        float output = 0.0f;
        size_t count = _count;
        for (size_t i = 0; i < count; i++) {
            output += _line.readLinear(time * _taps[i].position) * _taps[i].level;
        }
        _line.write(softClip(value + _line.readLinear(time) * _feedback));
        // The echoes can add up to more than full scale
        return softClip(output);
    };

private:
    DelayLine _line;
    Smooth _time; // samples

    float _max_time;
    float _feedback = 0.0f;
    Tap _taps[MULTITAP_MAX_TAPS];
    volatile size_t _count = 1;

};

#endif
