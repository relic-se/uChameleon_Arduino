// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_FILTER_H
#define _UCHAMELEON_DSP_FILTER_H

#include "dsp/Util.h"

typedef enum {
    FILTER_LOW_PASS = 0,
    FILTER_HIGH_PASS,
    FILTER_BAND_PASS, // peak of 0 dB at the frequency
    FILTER_NOTCH,
    FILTER_PEAK,       // boost or cut around the frequency, by the gain
    FILTER_LOW_SHELF,  // boost or cut below the frequency, by the gain
    FILTER_HIGH_SHELF, // boost or cut above the frequency, by the gain
} FilterMode;

// Second order (12 dB per octave) filter.
//
// This is a state variable filter, which stays stable while its frequency is
// changed quickly. set() is cheap enough to call for every sample, to sweep
// the filter with an LFO or an envelope.
//
// The peak and shelf modes are the bands of an equalizer, they leave the rest
// of the signal as it is. Their gain is set with setGain().
class Filter
{

public:
    Filter(FilterMode mode = FILTER_LOW_PASS, float frequency = 1000.0f, float q = 0.7071f)
    {
        _mode = mode;
        set(frequency, q);
    };

    void setMode(FilterMode value)
    {
        _mode = value;
        set(_frequency, _q);
    };

    // Frequency in Hz
    void setFrequency(float value)
    {
        set(value, _q);
    };

    float getFrequency()
    {
        return _frequency;
    };

    // Resonance, from 0.5 upward. 0.7071 has no peak at the frequency. In the
    // peak mode a higher value is a narrower band.
    void setQ(float value)
    {
        set(_frequency, value);
    };

    // Boost (or cut, if negative) of the peak and shelf modes in dB
    void setGain(float value)
    {
        _amount = powf(10.0f, value * 0.025f);
        _amount_root = sqrtf(_amount);
        set(_frequency, _q);
    };

    DSP_INLINE void set(float frequency, float q)
    {
        _frequency = frequency = clampf(frequency, 10.0f, DSP_SAMPLE_RATE * 0.45f);
        _q = q = q < 0.1f ? 0.1f : q;
        float g = fastTan(DSP_PI * DSP_SAMPLE_PERIOD * frequency);
        float k = 1.0f / q;

        // The output is a mix of the input and the band-pass and low-pass
        // outputs of the filter
        float m0, m1, m2;
        float amount = _amount;
        switch (_mode) {
            case FILTER_HIGH_PASS:
                m0 = 1.0f; m1 = -k; m2 = -1.0f;
                break;
            case FILTER_BAND_PASS:
                m0 = 0.0f; m1 = k; m2 = 0.0f;
                break;
            case FILTER_NOTCH:
                m0 = 1.0f; m1 = -k; m2 = 0.0f;
                break;
            case FILTER_PEAK:
                k /= amount;
                m0 = 1.0f; m1 = k * (amount * amount - 1.0f); m2 = 0.0f;
                break;
            case FILTER_LOW_SHELF:
                g /= _amount_root;
                m0 = 1.0f; m1 = k * (amount - 1.0f); m2 = amount * amount - 1.0f;
                break;
            case FILTER_HIGH_SHELF:
                g *= _amount_root;
                m0 = amount * amount; m1 = k * (1.0f - amount) * amount; m2 = 1.0f - amount * amount;
                break;
            default:
                m0 = 0.0f; m1 = 0.0f; m2 = 1.0f;
                break;
        }

        float a1 = 1.0f / (1.0f + g * (g + k));
        float a2 = g * a1;
        _a1 = a1;
        _a2 = a2;
        _a3 = g * a2;
        _m0 = m0;
        _m1 = m1;
        _m2 = m2;
    };

    void reset()
    {
        _ic1 = _ic2 = 0.0f;
    };

    DSP_INLINE float process(float value)
    {
        float v3 = value - _ic2;
        float v1 = _a1 * _ic1 + _a2 * v3;
        float v2 = _ic2 + _a2 * _ic1 + _a3 * v3;
        _ic1 = 2.0f * v1 - _ic1;
        _ic2 = 2.0f * v2 - _ic2;
        return _m0 * value + _m1 * v1 + _m2 * v2;
    };

private:
    FilterMode _mode;
    float _frequency, _q;
    float _amount = 1.0f, _amount_root = 1.0f; // from the gain
    float _a1, _a2, _a3;
    float _m0, _m1, _m2;
    float _ic1 = 0.0f, _ic2 = 0.0f;

};

// First order (6 dB per octave) filter
class OnePole
{

public:
    OnePole(float frequency = 1000.0f)
    {
        setFrequency(frequency);
    };

    // Frequency in Hz
    void setFrequency(float value)
    {
        value = clampf(value, 0.0f, DSP_SAMPLE_RATE * 0.45f);
        _share = 1.0f - expf(-2.0f * DSP_PI * DSP_SAMPLE_PERIOD * value);
    };

    void reset()
    {
        _state = 0.0f;
    };

    DSP_INLINE float lowPass(float value)
    {
        return _state += _share * (value - _state);
    };

    // Use with a low frequency (20 to 40 Hz) to remove a DC offset
    DSP_INLINE float highPass(float value)
    {
        return value - lowPass(value);
    };

private:
    float _share;
    float _state = 0.0f;

};

#endif
