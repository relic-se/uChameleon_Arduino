// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_OVERSAMPLER_H
#define _UCHAMELEON_DSP_OVERSAMPLER_H

#include "dsp/Util.h"

#define OVERSAMPLER_MAX_FACTOR 4

// The filters of the first doubling of the sample rate and of the second
// (which has far more room between the signal and its copies, and so can be
// shorter): the number of pairs of coefficients, and the beta of their Kaiser
// window. A higher beta removes more of what is above the signal, but needs
// more coefficients to leave the top of the signal as it is.
#ifndef OVERSAMPLER_FIRST_PAIRS
#define OVERSAMPLER_FIRST_PAIRS  8
#endif
#ifndef OVERSAMPLER_FIRST_BETA
#define OVERSAMPLER_FIRST_BETA   6.5
#endif
#ifndef OVERSAMPLER_SECOND_PAIRS
#define OVERSAMPLER_SECOND_PAIRS 3
#endif
#ifndef OVERSAMPLER_SECOND_BETA
#define OVERSAMPLER_SECOND_BETA  3.0
#endif

#if defined(__GNUC__) && !defined(__clang__)
#define _OVERSAMPLER_UNROLL _Pragma("GCC unroll 8")
#else
#define _OVERSAMPLER_UNROLL
#endif

// Doubles the sample rate and halves it again, with a "half-band" low-pass
// filter at a quarter of the doubled rate. Every other coefficient of such a
// filter is zero and the rest are the same on both sides of the centre, so
// that a filter of PAIRS * 4 - 1 samples takes PAIRS multiplications. With the
// lengths above that is 28 multiplications for a sample at 4x.
template <size_t PAIRS>
class OversamplerStage
{

public:
    OversamplerStage(double beta)
    {
        double coefficients[PAIRS];
        double sum = 0.0;
        for (size_t k = 0; k < PAIRS; k++) {
            double position = (double) (2 * k + 1);
            double sinc = ((k & 1) ? -1.0 : 1.0) / position;
            double ratio = position / (double) (PAIRS * 2 - 1);
            coefficients[k] = sinc * bessel(beta * sqrt(1.0 - ratio * ratio));
            sum += coefficients[k];
        }
        // The two sides add up to half and the centre is the other half
        for (size_t k = 0; k < PAIRS; k++) {
            _coefficients[k] = (float) (coefficients[k] * 0.5 / sum);
        }
    };

    // Two samples out for each sample in, the earlier one first
    DSP_INLINE void up(float value, float *output)
    {
        // Every sample is written twice, a buffer length apart, so that the
        // latest samples are always in one piece
        _up[_up_index] = _up[_up_index + LENGTH] = value;
        if (++_up_index >= LENGTH) _up_index = 0;
        const float *samples = &_up[_up_index]; // oldest first

        float sum = 0.0f;
        _OVERSAMPLER_UNROLL
        for (size_t k = 0; k < PAIRS; k++) {
            sum += _coefficients[k] * (samples[PAIRS - 1 - k] + samples[PAIRS + k]);
        }
        output[0] = sum;           // in between two samples
        output[1] = samples[PAIRS]; // a sample as it is
    };

    // One sample out for two samples in, the earlier one first
    DSP_INLINE float down(float first, float second)
    {
        _even[_down_index] = first;
        _odd[_down_index] = _odd[_down_index + LENGTH] = second;
        if (++_down_index >= LENGTH) _down_index = 0;
        const float *samples = &_odd[_down_index]; // oldest first

        // The centre of the filter
        size_t centre = _down_index + PAIRS;
        if (centre >= LENGTH) centre -= LENGTH;
        float sum = _even[centre];

        _OVERSAMPLER_UNROLL
        for (size_t k = 0; k < PAIRS; k++) {
            sum += _coefficients[k] * (samples[PAIRS - 1 - k] + samples[PAIRS + k]);
        }
        return sum * 0.5f;
    };

    // Delay of up() followed by down(), in samples at the lower rate
    static constexpr float DELAY = (float) (PAIRS * 2) - 1.5f;

private:
    static constexpr size_t LENGTH = PAIRS * 2;

    // Modified Bessel function of the first kind, for the Kaiser window
    static double bessel(double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 32; k++) {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    };

    float _coefficients[PAIRS];
    float _up[LENGTH * 2] = {};
    float _odd[LENGTH * 2] = {};
    float _even[LENGTH] = {};
    size_t _up_index = 0, _down_index = 0;

};

// Runs a part of the processing at two or four times the sample rate.
//
// Distortion adds harmonics to the signal. Those above half of the sample
// rate can not be represented and are "folded back" to lower frequencies
// (aliasing), where they are out of tune with the note and sound harsh. At a
// higher sample rate there is room for more of the harmonics, which are then
// filtered out before the signal is brought back to the original rate.
//
// Pass the processing to process() as a function, which is called two or four
// times for every sample:
//
//   Oversampler oversampler(4);
//
//   void updateAudio(float *l, float *r) {
//     *l = oversampler.process(*l, [](float sample) {
//       return clampf(sample * 20.0f, -1.0f, 1.0f);
//     });
//   }
//
// Filters and other processing with a memory inside of the function run at
// the higher rate, so their frequencies must be divided by the factor.
//
// The sample rate is doubled once or twice, with a filter for each step. The
// first one has to be sharp, to separate the signal from what is just above
// half of the sample rate. The second one runs twice as often, but it is
// short: there is an octave of room by then.
//
// The signal is delayed by getDelay() samples (0.3 ms to 0.4 ms at 48 kHz)
// and its peaks can overshoot what the function returns by about 10%. The
// frequency response is flat to 16 kHz at 48 kHz. Harmonics which fold back
// to above 18 kHz are not all removed.
class Oversampler
{

public:
    // Factor of 1 (none), 2 or 4
    Oversampler(size_t factor = 4) :
        _first(OVERSAMPLER_FIRST_BETA),
        _second(OVERSAMPLER_SECOND_BETA)
    {
        _factor = factor >= 4 ? 4 : (factor >= 2 ? 2 : 1);
    };

    size_t getFactor()
    {
        return _factor;
    };

    // Delay of the signal in samples, which is not a whole number at 4x
    float getDelay()
    {
        if (_factor == 1) return 0.0f;
        float delay = OversamplerStage<OVERSAMPLER_FIRST_PAIRS>::DELAY;
        if (_factor == 4) delay += OversamplerStage<OVERSAMPLER_SECOND_PAIRS>::DELAY * 0.5f;
        return delay;
    };

    template <typename Function>
    DSP_INLINE float process(float value, Function function)
    {
        if (_factor == 1) return function(value);

        float doubled[2];
        _first.up(value, doubled);

        if (_factor == 2) {
            doubled[0] = function(doubled[0]);
            doubled[1] = function(doubled[1]);
        } else {
            for (size_t i = 0; i < 2; i++) {
                float quadrupled[2];
                _second.up(doubled[i], quadrupled);
                quadrupled[0] = function(quadrupled[0]);
                quadrupled[1] = function(quadrupled[1]);
                doubled[i] = _second.down(quadrupled[0], quadrupled[1]);
            }
        }

        return _first.down(doubled[0], doubled[1]);
    };

private:
    size_t _factor;
    OversamplerStage<OVERSAMPLER_FIRST_PAIRS> _first;
    OversamplerStage<OVERSAMPLER_SECOND_PAIRS> _second;

};

#endif
