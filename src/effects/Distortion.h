// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_DISTORTION_H
#define _UCHAMELEON_EFFECTS_DISTORTION_H

#include "dsp/Oversampler.h"
#include "dsp/Smooth.h"
#include "dsp/Util.h"

typedef enum {
    DISTORTION_CLIP = 0,  // hard clipping at a level which falls with the drive
    DISTORTION_OVERDRIVE, // soft clipping, the drive adds up to 24 dB of gain
    DISTORTION_WAVESHAPE, // curve which bends further with the drive
    DISTORTION_LOFI,      // fewer bits with the drive
    DISTORTION_MODES      // number of modes
} DistortionMode;

// Distortion with four characters.
//
// The input should be free of DC offset (see `OnePole::highPass`), an offset
// is amplified with the signal and makes the clipping uneven. A low-pass
// filter after the distortion takes the edge off.
//
// The distortion runs at four times the sample rate by default, to keep its
// harmonics from folding back into the audible range (see Oversampler). This
// takes most of the processing time of the effect, a factor of 2 or 1 is
// lighter. The lo-fi mode is always run at the sample rate, the roughness is
// its character.
class Distortion
{

public:
    // Oversampling factor of 1 (none), 2 or 4
    Distortion(DistortionMode mode = DISTORTION_OVERDRIVE, size_t oversampling = 4) :
        _oversampler(oversampling),
        _gain(0.02f, 1.0f),
        _drive(0.02f, 0.0f)
    {
        setMode(mode);
    };

    void setMode(DistortionMode value)
    {
        _mode = value;
    };

    void setMode(size_t index)
    {
        _mode = (DistortionMode) (index % DISTORTION_MODES);
    };

    // Gain ahead of the distortion in dB
    void setGain(float value)
    {
        _gain.set(dbToGain(value));
    };

    // Amount of distortion from 0.0 to 1.0
    void setDrive(float value)
    {
        _drive.set(clampf(value, 0.0f, 1.0f));
    };

    // Round off the peaks of the output instead of clipping them hard
    void setSoftClip(bool value)
    {
        _soft_clip = value;
    };

    inline float process(float value)
    {
        float drive = _drive.process();
        value *= _gain.process();

        // The settings of the curve are worked out once for the sample, the
        // curve itself is applied at the higher sample rate
        bool soft_clip = _soft_clip;
        switch (_mode) {
            case DISTORTION_CLIP: {
                float level = 1.0f - drive * 0.98f;
                float scale = 1.0f / level;
                value = _oversampler.process(value, [=](float sample) {
                    return limit(clampf(sample, -level, level) * scale, soft_clip);
                });
                break;
            }
            case DISTORTION_OVERDRIVE: {
                // 24 dB at full drive (2^4), then a cubic curve
                float gain = exp2f(drive * 4.0f) * (2.0f / 3.0f);
                value = _oversampler.process(value, [=](float sample) {
                    sample = clampf(sample * gain, -1.0f, 1.0f);
                    return limit(1.5f * sample - 0.5f * sample * sample * sample, soft_clip);
                });
                break;
            }
            case DISTORTION_WAVESHAPE: {
                float amount = drive < 0.99f ? drive : 0.99f;
                float k = 2.0f * amount / (1.0f - amount);
                value = _oversampler.process(value, [=](float sample) {
                    sample = clampf(sample, -1.0f, 1.0f);
                    return limit((1.0f + k) * sample / (1.0f + k * fabsf(sample)), soft_clip);
                });
                break;
            }
            case DISTORTION_LOFI: {
                // From 16 bits down to 2
                float steps = exp2f(15.0f - drive * 14.0f);
                value = limit(floorf(value * steps + 0.5f) / steps, soft_clip);
                break;
            }
            default:
                break;
        }

        // The filter of the oversampling overshoots at the edges of a clip
        return clampf(value, -1.0f, 1.0f);
    };

private:
    static inline float limit(float value, bool soft_clip)
    {
        return soft_clip ? softClip(value) : clampf(value, -1.0f, 1.0f);
    };

    Oversampler _oversampler;
    DistortionMode _mode;
    Smooth _gain, _drive;
    bool _soft_clip = true;

};

#endif
