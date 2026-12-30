// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_OVERSAMPLER_H
#define _UCHAMELEON_DSP_OVERSAMPLER_H

#include "dsp/Util.h"

#define OVERSAMPLER_MAX_FACTOR 4

// Length of the filter in samples at the original sample rate
#define OVERSAMPLER_TAPS 16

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
// The signal is delayed by OVERSAMPLER_TAPS - 1 samples (0.3 ms at 48 kHz)
// and its peaks can overshoot what the function returns by about 10%. The
// frequency response is flat to 16 kHz at 48 kHz.
class Oversampler
{

public:
    // Factor of 1 (none), 2 or 4
    Oversampler(size_t factor = 4)
    {
        _factor = factor >= 4 ? 4 : (factor >= 2 ? 2 : 1);
        _length = OVERSAMPLER_TAPS * _factor;

        // Low-pass filter at half of the original sample rate: a sinc with a
        // Kaiser window, with the stop band about 65 dB down
        const double beta = 6.5;
        double sum = 0.0;
        for (size_t i = 0; i < _length; i++) {
            double position = (double) i - (double) (_length - 1) * 0.5;
            double x = position / (double) _factor;
            double sinc = x == 0.0 ? 1.0 : sin(3.14159265358979 * x) / (3.14159265358979 * x);
            double ratio = 2.0 * (double) i / (double) (_length - 1) - 1.0;
            double value = sinc * bessel(beta * sqrt(1.0 - ratio * ratio));
            _down[i] = (float) value;
            sum += value;
        }
        for (size_t i = 0; i < _length; i++) {
            _down[i] = (float) ((double) _down[i] / sum);
        }

        // The same filter fills in the samples in between on the way up. It
        // is split into the part which is used for each of them, in the order
        // of the input buffer (oldest first).
        for (size_t phase = 0; phase < _factor; phase++) {
            for (size_t k = 0; k < OVERSAMPLER_TAPS; k++) {
                _up[phase][OVERSAMPLER_TAPS - 1 - k] = _down[phase + _factor * k] * (float) _factor;
            }
        }
    };

    size_t getFactor()
    {
        return _factor;
    };

    template <typename Function>
    inline float process(float value, Function function)
    {
        if (_factor == 1) return function(value);

        // Every sample is written twice, a buffer length apart, so that the
        // latest samples are always in one piece
        _input[_input_index] = _input[_input_index + OVERSAMPLER_TAPS] = value;
        if (++_input_index >= OVERSAMPLER_TAPS) _input_index = 0;
        const float *input = &_input[_input_index];

        size_t factor = _factor;
        size_t length = _length;
        for (size_t phase = 0; phase < factor; phase++) {
            const float *coefficients = _up[phase];
            float sample = 0.0f;
            for (size_t i = 0; i < OVERSAMPLER_TAPS; i++) {
                sample += input[i] * coefficients[i];
            }

            sample = function(sample);

            _output[_output_index] = _output[_output_index + length] = sample;
            if (++_output_index >= length) _output_index = 0;
        }

        const float *output = &_output[_output_index];
        float result = 0.0f;
        for (size_t i = 0; i < length; i++) {
            result += output[i] * _down[i];
        }
        return result;
    };

private:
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

    size_t _factor, _length;

    float _down[OVERSAMPLER_TAPS * OVERSAMPLER_MAX_FACTOR];
    float _up[OVERSAMPLER_MAX_FACTOR][OVERSAMPLER_TAPS];

    float _input[OVERSAMPLER_TAPS * 2] = {};
    float _output[OVERSAMPLER_TAPS * OVERSAMPLER_MAX_FACTOR * 2] = {};
    size_t _input_index = 0, _output_index = 0;

};

#endif
