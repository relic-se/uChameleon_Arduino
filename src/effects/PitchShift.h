// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_PITCHSHIFT_H
#define _UCHAMELEON_EFFECTS_PITCHSHIFT_H

#include "dsp/DelayLine.h"
#include "dsp/Util.h"

// Pitch shifter.
//
// The input is read back from a short delay at a different speed by two
// playback heads, half a window apart. Each head is faded out as it reaches
// the end of the window and jumps back, while the other is at full level.
//
// A longer window is smoother on low notes and chords but adds delay (half of
// the window on average) and smears the attack of notes. 2048 samples (43 ms
// at 48 kHz) suits most shifts, a vibrato of a semitone or two is better with
// 1024 or less.
class PitchShift
{

public:
    // Window in samples
    PitchShift(size_t window = 2048) :
        _line((window < 16 ? 16 : window) + 4)
    {
        _window = (float) (_line.size() - 4);
    };

    // Shift in semitones, 12 is one octave up and -12 is one octave down
    void setSemitones(float value)
    {
        setRatio(semitonesToRatio(value));
    };

    // Shift as a ratio of the frequency, 2.0 is one octave up and 0.5 is one
    // octave down. This is cheap enough to call for every sample.
    DSP_INLINE void setRatio(float value)
    {
        _increment = (1.0f - clampf(value, 0.125f, 8.0f)) / _window;
    };

    // Balance of the input (0.0) and the shifted signal (1.0)
    void setMix(float value)
    {
        _mix = clampf(value, 0.0f, 1.0f);
    };

    // False if there was not enough memory for the delay
    bool isValid()
    {
        return _line.isValid();
    };

    DSP_INLINE float process(float value)
    {
        _line.write(value);

        // Position of the first head within the window. The delay falls as
        // the pitch is raised: the head catches up on the input.
        float phase = _phase + _increment;
        if (phase >= 1.0f) phase -= 1.0f;
        else if (phase < 0.0f) phase += 1.0f;
        _phase = phase;

        float phase2 = phase < 0.5f ? phase + 0.5f : phase - 0.5f;

        // Raised cosine fade, which is zero where the first head jumps
        float level = fastSin(phase * 0.5f);
        level *= level;

        float a = _line.readLinear(1.0f + phase * _window);
        float b = _line.readLinear(1.0f + phase2 * _window);
        float shifted = b + (a - b) * level;

        return value + (shifted - value) * _mix;
    };

private:
    DelayLine _line;
    float _window;
    float _increment = 0.0f;
    float _phase = 0.0f;
    float _mix = 1.0f;

};

#endif
