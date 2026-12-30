// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_SMOOTH_H
#define _UCHAMELEON_DSP_SMOOTH_H

#include "dsp/Util.h"

// Glides a value to its target.
//
// The controls are only read at the control rate (32 Hz by default). A value
// which is applied to the audio in such steps is heard as "zipper" noise. Set
// the target from updateControl() and call process() for every sample in
// updateAudio() to get a value which changes gradually instead.
class Smooth
{

public:
    // Time constant in seconds
    Smooth(float time = 0.02f, float value = 0.0f)
    {
        setTime(time);
        jump(value);
    };

    void setTime(float value)
    {
        _share = timeToShare(value);
    };

    // Target to glide to
    void set(float value)
    {
        _target = value;
    };

    // Go to a value at once
    void jump(float value)
    {
        _target = _value = value;
    };

    float getTarget()
    {
        return _target;
    };

    // Latest value
    float get()
    {
        return _value;
    };

    // Advances by one sample and returns the new value
    DSP_INLINE float process()
    {
        return _value += _share * (_target - _value);
    };

private:
    float _share;
    float _target;
    float _value;

};

#endif
