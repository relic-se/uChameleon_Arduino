// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_PHASER_H
#define _UCHAMELEON_EFFECTS_PHASER_H

#include "dsp/LFO.h"
#include "dsp/Util.h"

#define PHASER_MAX_STAGES 32

// Phaser: the input is added to a copy of itself which has passed through a
// chain of all-pass filters, which cancels it at a number of frequencies (one
// notch for every two stages). The frequency of the filters is swept by `lfo`.
//
// The sum is made here, so process() returns the complete effect. Use it with
// the mix of the pedal at 1.0.
class Phaser
{

public:
    Phaser(size_t stages = 8) :
        lfo(0.5f, LFO_SINE)
    {
        setStages(stages);
    };

    void setStages(size_t value)
    {
        if (value < 1) value = 1;
        else if (value > PHASER_MAX_STAGES) value = PHASER_MAX_STAGES;
        _stages = value;
    };

    // Frequency in Hz which the filters are swept around
    void setFrequency(float value)
    {
        _frequency = value;
    };

    // Sweep to each side of the frequency in Hz
    void setDepth(float value)
    {
        _depth = value;
    };

    // Rate of the sweep in Hz
    void setRate(float value)
    {
        lfo.setRate(value);
    };

    // Share of the filtered signal which is fed back into the filters, from
    // 0.0 to 1.0, for sharper peaks between the notches
    void setFeedback(float value)
    {
        _feedback = clampf(value, 0.0f, 0.98f);
    };

    // Balance of the input (0.0) and the filtered signal (1.0). The notches
    // are deepest at 0.5.
    void setMix(float value)
    {
        _mix = clampf(value, 0.0f, 1.0f);
    };

    DSP_INLINE float process(float value)
    {
        float frequency = clampf(_frequency + lfo.process() * _depth, 20.0f, DSP_SAMPLE_RATE * 0.45f);
        float tangent = fastTan(DSP_PI * DSP_SAMPLE_PERIOD * frequency);
        float a = (tangent - 1.0f) / (tangent + 1.0f);

        float sample = softClip(value + _last * _feedback);
        size_t stages = _stages;
        for (size_t i = 0; i < stages; i++) {
            float output = a * sample + _state[i];
            _state[i] = sample - a * output;
            sample = output;
        }
        _last = sample;

        return value + (sample - value) * _mix;
    };

    LFO lfo;

private:
    size_t _stages;
    float _frequency = 1000.0f;
    float _depth = 500.0f;
    float _feedback = 0.5f;
    float _mix = 0.5f;

    float _state[PHASER_MAX_STAGES] = {};
    float _last = 0.0f;

};

#endif
