// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_DELAYLINE_H
#define _UCHAMELEON_DSP_DELAYLINE_H

#include "dsp/Util.h"

// Circular buffer of samples.
//
// A delay of 1 is the sample which was last written and a delay of size() is
// the oldest sample. The memory is taken from the heap when the object is
// created (48000 samples, one second at 48 kHz, take 192 kB).
class DelayLine
{

public:
    // Length in samples
    DelayLine(size_t length)
    {
        if (length < 4) length = 4;
        _buffer = (float *) calloc(length, sizeof(float));
        if (_buffer) {
            _length = length;
        } else {
            // Out of memory: fall back to a buffer which is safe to use
            _buffer = _fallback;
            _length = 4;
        }
    };

    ~DelayLine()
    {
        if (_buffer != _fallback) free(_buffer);
    };

    DelayLine(const DelayLine &) = delete;
    DelayLine &operator=(const DelayLine &) = delete;

    // False if there was not enough memory for the requested length
    bool isValid()
    {
        return _buffer != _fallback;
    };

    size_t size()
    {
        return _length;
    };

    void clear()
    {
        for (size_t i = 0; i < _length; i++) _buffer[i] = 0.0f;
    };

    DSP_INLINE void write(float value)
    {
        _buffer[_index] = value;
        if (++_index >= _length) _index = 0;
    };

    // Sample from a whole number of samples ago, from 1 to size()
    DSP_INLINE float read(size_t delay)
    {
        if (delay < 1) delay = 1;
        else if (delay > _length) delay = _length;
        return at(delay);
    };

    // Sample from a fractional number of samples ago, by linear interpolation
    DSP_INLINE float readLinear(float delay)
    {
        delay = clampf(delay, 1.0f, (float) (_length - 1));
        size_t whole = (size_t) delay;
        float fraction = delay - (float) whole;
        float a = at(whole);
        return a + (at(whole + 1) - a) * fraction;
    };

    // Sample from a fractional number of samples ago, by cubic (Hermite)
    // interpolation. This keeps more of the treble than readLinear() when the
    // delay is modulated.
    DSP_INLINE float readCubic(float delay)
    {
        delay = clampf(delay, 2.0f, (float) (_length - 2));
        size_t whole = (size_t) delay;
        float fraction = delay - (float) whole;
        float y0 = at(whole - 1);
        float y1 = at(whole);
        float y2 = at(whole + 1);
        float y3 = at(whole + 2);
        float c1 = 0.5f * (y2 - y0);
        float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * fraction + c2) * fraction + c1) * fraction + y1;
    };

private:
    DSP_INLINE float at(size_t delay)
    {
        size_t index = _index >= delay ? _index - delay : _index + _length - delay;
        return _buffer[index];
    };

    float *_buffer;
    size_t _length;
    size_t _index = 0;
    float _fallback[4] = {};

};

#endif
