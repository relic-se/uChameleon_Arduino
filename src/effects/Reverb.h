// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_REVERB_H
#define _UCHAMELEON_EFFECTS_REVERB_H

#include "dsp/Util.h"

#define REVERB_COMBS 8
#define REVERB_ALLPASSES 4

// Reverb after "Freeverb" by Jezar at Dreampoint (public domain): eight comb
// filters side by side, with a low-pass filter in the feedback of each for the
// damping, followed by four all-pass filters in a row.
//
// process() returns the reverberation alone, without the input. It uses about
// 50 kB of memory at 48 kHz.
class Reverb
{

public:
    Reverb(float room_size = 0.5f, float damping = 0.5f)
    {
        // Lengths in samples at 44.1 kHz, from the original
        static const uint16_t comb_lengths[REVERB_COMBS] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const uint16_t allpass_lengths[REVERB_ALLPASSES] = { 556, 441, 341, 225 };

        size_t total = 0;
        for (size_t i = 0; i < REVERB_COMBS; i++) {
            total += _combs[i].length = scale(comb_lengths[i]);
        }
        for (size_t i = 0; i < REVERB_ALLPASSES; i++) {
            total += _allpasses[i].length = scale(allpass_lengths[i]);
        }

        // One block of memory is shared out between the filters
        _memory = (float *) calloc(total, sizeof(float));
        float *buffer = _memory;
        for (size_t i = 0; i < REVERB_COMBS; i++) {
            _combs[i].buffer = buffer;
            buffer += _combs[i].length;
        }
        for (size_t i = 0; i < REVERB_ALLPASSES; i++) {
            _allpasses[i].buffer = buffer;
            buffer += _allpasses[i].length;
        }

        setRoomSize(room_size);
        setDamping(damping);
    };

    ~Reverb()
    {
        free(_memory);
    };

    Reverb(const Reverb &) = delete;
    Reverb &operator=(const Reverb &) = delete;

    // False if there was not enough memory, process() then returns silence
    bool isValid()
    {
        return _memory != nullptr;
    };

    // Length of the reverberation, from 0.0 to 1.0
    void setRoomSize(float value)
    {
        _feedback = clampf(value, 0.0f, 1.0f) * 0.28f + 0.7f;
    };

    // Loss of treble as the reverberation dies away, from 0.0 to 1.0
    void setDamping(float value)
    {
        _damping = clampf(value, 0.0f, 1.0f) * 0.4f;
    };

    DSP_INLINE float process(float value)
    {
        if (!_memory) return 0.0f;

        float input = value * _INPUT_GAIN;
        float output = 0.0f;

        float feedback = _feedback;
        float damping = _damping;
        for (size_t i = 0; i < REVERB_COMBS; i++) {
            Line &comb = _combs[i];
            float sample = comb.buffer[comb.index];
            comb.state = sample + (comb.state - sample) * damping;
            comb.buffer[comb.index] = input + comb.state * feedback;
            if (++comb.index >= comb.length) comb.index = 0;
            output += sample;
        }

        for (size_t i = 0; i < REVERB_ALLPASSES; i++) {
            Line &allpass = _allpasses[i];
            float sample = allpass.buffer[allpass.index];
            allpass.buffer[allpass.index] = output + sample * 0.5f;
            if (++allpass.index >= allpass.length) allpass.index = 0;
            output = sample - output;
        }

        return softClip(output * _OUTPUT_GAIN);
    };

private:
    static constexpr float _INPUT_GAIN = 0.015f;
    static constexpr float _OUTPUT_GAIN = 1.5f;

    typedef struct {
        float *buffer;
        size_t length;
        size_t index;
        float state;
    } Line;

    static size_t scale(size_t length)
    {
        return (size_t) ((float) length * DSP_SAMPLE_RATE / 44100.0f);
    };

    float *_memory;
    Line _combs[REVERB_COMBS] = {};
    Line _allpasses[REVERB_ALLPASSES] = {};

    float _feedback, _damping;

};

#endif
