// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_LFO_H
#define _UCHAMELEON_DSP_LFO_H

#include "dsp/Util.h"

typedef enum {
    LFO_TRIANGLE = 0,
    LFO_SINE,
    LFO_RAMP_UP,
    LFO_RAMP_DOWN,
    LFO_SQUARE,
    LFO_WAVEFORMS // number of waveforms
} LFOWaveform;

// Low frequency oscillator with an output of -1.0 to 1.0.
//
// Call process() once for every sample in updateAudio(). The latest value can
// be read with get() from anywhere, such as from updateControl() for an LED.
class LFO
{

public:
    LFO(float rate = 1.0f, LFOWaveform waveform = LFO_SINE)
    {
        setRate(rate);
        setWaveform(waveform);
    };

    // Rate in Hz
    void setRate(float value)
    {
        _increment = clampf(value, 0.0f, DSP_SAMPLE_RATE * 0.5f) * DSP_SAMPLE_PERIOD;
    };

    float getRate()
    {
        return _increment * DSP_SAMPLE_RATE;
    };

    void setWaveform(LFOWaveform value)
    {
        _waveform = value;
    };

    void setWaveform(size_t index)
    {
        _waveform = (LFOWaveform) (index % LFO_WAVEFORMS);
    };

    // Position within the cycle from 0.0 to 1.0
    void setPhase(float value)
    {
        _phase = value - floorf(value);
    };

    float getPhase()
    {
        return _phase;
    };

    // Advances by one sample and returns the new value
    DSP_INLINE float process()
    {
        float phase = _phase + _increment;
        if (phase >= 1.0f) phase -= 1.0f;
        _phase = phase;
        return _value = shape(phase);
    };

    // Latest value
    float get()
    {
        return _value;
    };

    // Value at an offset (0.0 to 1.0 of a cycle) ahead of the current phase,
    // to get a number of out of phase outputs from the same oscillator
    DSP_INLINE float get(float offset)
    {
        float phase = _phase + offset;
        if (phase >= 1.0f) phase -= 1.0f;
        return shape(phase);
    };

private:
    DSP_INLINE float shape(float phase)
    {
        switch (_waveform) {
            case LFO_TRIANGLE:
                return phase < 0.5f ? 4.0f * phase - 1.0f : 3.0f - 4.0f * phase;
            case LFO_RAMP_UP:
                return 2.0f * phase - 1.0f;
            case LFO_RAMP_DOWN:
                return 1.0f - 2.0f * phase;
            case LFO_SQUARE:
                return phase < 0.5f ? 1.0f : -1.0f;
            default:
                return fastSin(phase);
        }
    };

    LFOWaveform _waveform = LFO_SINE;
    float _increment = 0.0f;
    float _phase = 0.0f;
    float _value = 0.0f;

};

#endif
