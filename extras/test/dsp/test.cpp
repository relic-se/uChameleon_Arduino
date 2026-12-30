// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Test of the audio processing in src/dsp and src/effects on a computer.
//
// The processing does not depend on Arduino, so it is built here with a
// desktop compiler and fed with test signals. Build and run from the root of
// the repository with one of:
//
//   g++ -std=c++17 -O2 -Isrc extras/test/dsp/test.cpp -o dsp_test && ./dsp_test
//   cl /std:c++17 /O2 /EHsc /Isrc extras\test\dsp\test.cpp /Fe:dsp_test.exe && dsp_test.exe
//
// Each check prints a line starting with [PASS] or [FAIL]. The exit code is
// the number of failed checks. Add -DSAMPLE_RATE=44100 (or /DSAMPLE_RATE=44100)
// to test another sample rate.

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <vector>

#include "dsp/DelayLine.h"
#include "dsp/Envelope.h"
#include "dsp/Filter.h"
#include "dsp/LFO.h"
#include "dsp/Oversampler.h"
#include "dsp/Smooth.h"
#include "dsp/TapTempo.h"
#include "dsp/Util.h"
#include "effects/BitCrusher.h"
#include "effects/Chorus.h"
#include "effects/Distortion.h"
#include "effects/Echo.h"
#include "effects/Flanger.h"
#include "effects/Gate.h"
#include "effects/MultiTapDelay.h"
#include "effects/Phaser.h"
#include "effects/PitchShift.h"
#include "effects/Reverb.h"

static const float FS = DSP_SAMPLE_RATE;
static const size_t SECOND = (size_t) SAMPLE_RATE;

static int failures = 0;

static void check(bool ok, const char *format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    printf("[%s] %s\n", ok ? "PASS" : "FAIL", text);
    if (!ok) failures++;
};

static bool within(float value, float minimum, float maximum)
{
    return value >= minimum && value <= maximum; // false for NaN
};

// Test signals

static float sine(size_t index, float frequency, float amplitude = 1.0f)
{
    return amplitude * (float) sin(2.0 * 3.14159265358979 * (double) frequency * (double) index / (double) FS);
};

static uint32_t noise_state = 12345;
static float noise(float amplitude = 1.0f)
{
    noise_state = noise_state * 1664525u + 1013904223u;
    return amplitude * ((float) (noise_state >> 8) / 8388608.0f - 1.0f);
};

// Short, smooth pulse with a peak of 1.0 at its centre. A single sample would
// be spread over two by the interpolation of a delay.
#define PULSE_LENGTH 64
static float pulse(size_t index)
{
    if (index >= PULSE_LENGTH) return 0.0f;
    return 0.5f - 0.5f * (float) cos(2.0 * 3.14159265358979 * (double) index / (double) PULSE_LENGTH);
};

// Measurements

static float rms(const std::vector<float> &buffer, size_t start = 0)
{
    double sum = 0.0;
    for (size_t i = start; i < buffer.size(); i++) sum += (double) buffer[i] * buffer[i];
    return (float) sqrt(sum / (double) (buffer.size() - start));
};

static float peak(const std::vector<float> &buffer, size_t start = 0)
{
    float value = 0.0f;
    for (size_t i = start; i < buffer.size(); i++) {
        if (!(fabsf(buffer[i]) <= value)) value = fabsf(buffer[i]); // NaN is kept
    }
    return value;
};

static float db(float ratio)
{
    return 20.0f * log10f(ratio > 1e-9f ? ratio : 1e-9f);
};

// Amplitude of the part of a signal at a frequency, as the mean over short
// windows so that jumps of the phase do not cancel it out
static float tone(const std::vector<float> &buffer, float frequency, size_t start = 0, size_t window = 1024)
{
    double total = 0.0;
    size_t count = 0;
    for (size_t offset = start; offset + window <= buffer.size(); offset += window) {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < window; i++) {
            double angle = 2.0 * 3.14159265358979 * (double) frequency * (double) i / (double) FS;
            re += buffer[offset + i] * cos(angle);
            im += buffer[offset + i] * sin(angle);
        }
        total += 2.0 * sqrt(re * re + im * im) / (double) window;
        count++;
    }
    return count ? (float) (total / (double) count) : 0.0f;
};

// Level in dB (relative to full scale) of the part of a signal at a frequency,
// with a window which keeps a loud tone elsewhere from leaking into it
static float toneLevel(const std::vector<float> &buffer, float frequency, size_t start = 0)
{
    size_t length = buffer.size() - start;
    double re = 0.0, im = 0.0, total = 0.0;
    for (size_t i = 0; i < length; i++) {
        double window = 0.5 - 0.5 * cos(2.0 * 3.14159265358979 * (double) i / (double) length);
        double angle = 2.0 * 3.14159265358979 * (double) frequency * (double) i / (double) FS;
        re += buffer[start + i] * window * cos(angle);
        im += buffer[start + i] * window * sin(angle);
        total += window;
    }
    return db((float) (2.0 * sqrt(re * re + im * im) / total));
};

// Gain in dB of a process for a sine of a frequency, once it has settled
template <typename Process>
static float gainAt(Process process, float frequency, float amplitude = 0.25f)
{
    std::vector<float> input(SECOND), output(SECOND);
    for (size_t i = 0; i < SECOND; i++) {
        input[i] = sine(i, frequency, amplitude);
        output[i] = process(input[i]);
    }
    return db(rms(output, SECOND / 2) / rms(input, SECOND / 2));
};

// Index of the largest sample
static size_t peakIndex(const std::vector<float> &buffer, size_t start, size_t end)
{
    size_t index = start;
    for (size_t i = start; i < end && i < buffer.size(); i++) {
        if (fabsf(buffer[i]) > fabsf(buffer[index])) index = i;
    }
    return index;
};

// Tests

static void testUtil()
{
    float error = 0.0f;
    for (int i = 0; i < 1000; i++) {
        float phase = (float) i / 1000.0f;
        error = fmaxf(error, fabsf(fastSin(phase) - sinf(2.0f * DSP_PI * phase)));
    }
    check(error < 0.002f, "fastSin: largest error %.5f", error);

    error = 0.0f;
    for (int i = 1; i <= 1000; i++) {
        float x = 1.41f * (float) i / 1000.0f;
        error = fmaxf(error, fabsf(fastTan(x) / tanf(x) - 1.0f));
    }
    check(error < 0.04f, "fastTan: largest error %.2f%%", error * 100.0f);

    bool ok = true;
    float last = -2.0f;
    for (int i = -400; i <= 400; i++) {
        float value = softClip((float) i / 100.0f);
        ok &= within(value, -1.0f, 1.0f) && value >= last;
        last = value;
    }
    check(ok, "softClip: within -1.0 to 1.0 and never falls");
    check(within(softClip(0.1f), 0.0995f, 0.1f), "softClip: quiet samples are unchanged (0.1 gives %.4f)", softClip(0.1f));

    check(within(semitonesToRatio(12.0f), 1.999f, 2.001f) && within(semitonesToRatio(-12.0f), 0.4995f, 0.5005f), "semitonesToRatio: an octave is a ratio of 2");
    check(within(dbToGain(-6.0f), 0.50f, 0.503f) && within(gainToDb(0.5f), -6.03f, -6.01f), "dbToGain and gainToDb: -6 dB is a gain of 0.5");
};

static void testLFO()
{
    static const char *names[LFO_WAVEFORMS] = { "triangle", "sine", "ramp up", "ramp down", "square" };
    for (size_t w = 0; w < LFO_WAVEFORMS; w++) {
        LFO lfo(2.0f, (LFOWaveform) w);
        float minimum = 0.0f, maximum = 0.0f, last = 0.0f;
        double sum = 0.0;
        int cycles = 0;
        for (size_t i = 0; i < SECOND * 10; i++) {
            float value = lfo.process();
            minimum = fminf(minimum, value);
            maximum = fmaxf(maximum, value);
            sum += value;
            if (last < 0.0f && value >= 0.0f) cycles++;
            last = value;
        }
        float mean = (float) (sum / (double) (SECOND * 10));
        check(within(minimum, -1.001f, -0.99f) && within(maximum, 0.99f, 1.001f) && fabsf(mean) < 0.01f && within((float) cycles, 19.0f, 21.0f),
            "LFO %s: range %.3f to %.3f, mean %.4f, %d cycles in 10 s at 2 Hz", names[w], minimum, maximum, mean, cycles);
    }

    LFO lfo(1.0f, LFO_SINE);
    for (size_t i = 0; i < 1000; i++) lfo.process();
    check(fabsf(lfo.get(0.5f) + lfo.get()) < 0.001f && fabsf(lfo.get(0.0f) - lfo.get()) < 0.001f, "LFO: an offset of half a cycle is the opposite value");
};

static void testDelayLine()
{
    DelayLine line(100);
    bool ok = line.isValid() && line.size() == 100;
    line.write(1.0f);
    for (size_t delay = 1; delay <= 100; delay++) {
        for (size_t d = 1; d <= 100; d++) {
            ok &= line.read(d) == (d == delay ? 1.0f : 0.0f);
        }
        line.write(0.0f);
    }
    ok &= line.read(100) == 0.0f; // the impulse has left the buffer
    check(ok, "DelayLine: a sample is read back at each delay from 1 to the length");

    DelayLine ramp(64);
    for (size_t i = 0; i < 200; i++) ramp.write((float) i);
    // The last sample written was 199, at a delay of 1
    check(fabsf(ramp.readLinear(10.25f) - 189.75f) < 0.001f, "DelayLine: linear interpolation (%.3f, expected 189.75)", ramp.readLinear(10.25f));
    check(fabsf(ramp.readCubic(10.25f) - 189.75f) < 0.001f, "DelayLine: cubic interpolation (%.3f, expected 189.75)", ramp.readCubic(10.25f));
    check(within(ramp.readLinear(1000.0f), 136.0f, 199.0f) && within(ramp.readCubic(0.0f), 136.0f, 199.0f) && within(ramp.read(0), 136.0f, 199.0f), "DelayLine: delays out of range stay within the buffer");
};

static void testFilter()
{
    Filter low(FILTER_LOW_PASS, 1000.0f);
    float pass = gainAt([&](float x) { return low.process(x); }, 100.0f);
    float corner = gainAt([&](float x) { return low.process(x); }, 1000.0f);
    float stop = gainAt([&](float x) { return low.process(x); }, 8000.0f);
    check(fabsf(pass) < 0.5f && within(corner, -4.0f, -2.0f) && stop < -30.0f, "Filter low-pass at 1 kHz: %.1f dB at 100 Hz, %.1f dB at 1 kHz, %.1f dB at 8 kHz", pass, corner, stop);

    Filter high(FILTER_HIGH_PASS, 1000.0f);
    stop = gainAt([&](float x) { return high.process(x); }, 100.0f);
    corner = gainAt([&](float x) { return high.process(x); }, 1000.0f);
    pass = gainAt([&](float x) { return high.process(x); }, 8000.0f);
    check(fabsf(pass) < 0.5f && within(corner, -4.0f, -2.0f) && stop < -30.0f, "Filter high-pass at 1 kHz: %.1f dB at 100 Hz, %.1f dB at 1 kHz, %.1f dB at 8 kHz", stop, corner, pass);

    Filter band(FILTER_BAND_PASS, 1000.0f, 4.0f);
    float below = gainAt([&](float x) { return band.process(x); }, 250.0f);
    float centre = gainAt([&](float x) { return band.process(x); }, 1000.0f);
    float above = gainAt([&](float x) { return band.process(x); }, 4000.0f);
    check(fabsf(centre) < 0.5f && below < -20.0f && above < -20.0f, "Filter band-pass at 1 kHz, Q of 4: %.1f dB at 250 Hz, %.1f dB at 1 kHz, %.1f dB at 4 kHz", below, centre, above);

    Filter notch(FILTER_NOTCH, 1000.0f, 4.0f);
    below = gainAt([&](float x) { return notch.process(x); }, 250.0f);
    centre = gainAt([&](float x) { return notch.process(x); }, 1000.0f);
    check(centre < -30.0f && fabsf(below) < 0.5f, "Filter notch at 1 kHz: %.1f dB at 250 Hz, %.1f dB at 1 kHz", below, centre);

    // The bands of an equalizer
    for (float gain = -12.0f; gain <= 12.0f; gain += 12.0f) {
        Filter peak(FILTER_PEAK, 800.0f, 0.9f), lowShelf(FILTER_LOW_SHELF, 120.0f), highShelf(FILTER_HIGH_SHELF, 3200.0f);
        peak.setGain(gain);
        lowShelf.setGain(gain);
        highShelf.setGain(gain);
        float peakCentre = gainAt([&](float x) { return peak.process(x); }, 800.0f);
        float peakAway = gainAt([&](float x) { return peak.process(x); }, 12000.0f);
        float lowBelow = gainAt([&](float x) { return lowShelf.process(x); }, 30.0f);
        float lowAbove = gainAt([&](float x) { return lowShelf.process(x); }, 2000.0f);
        float highBelow = gainAt([&](float x) { return highShelf.process(x); }, 200.0f);
        float highAbove = gainAt([&](float x) { return highShelf.process(x); }, 16000.0f);
        check(fabsf(peakCentre - gain) < 0.5f && fabsf(peakAway) < 0.5f, "Filter peak of %+.0f dB at 800 Hz: %.1f dB at 800 Hz, %.1f dB at 12 kHz", gain, peakCentre, peakAway);
        check(fabsf(lowBelow - gain) < 0.7f && fabsf(lowAbove) < 0.5f, "Filter low shelf of %+.0f dB at 120 Hz: %.1f dB at 30 Hz, %.1f dB at 2 kHz", gain, lowBelow, lowAbove);
        check(fabsf(highAbove - gain) < 0.7f && fabsf(highBelow) < 0.5f, "Filter high shelf of %+.0f dB at 3.2 kHz: %.1f dB at 200 Hz, %.1f dB at 16 kHz", gain, highBelow, highAbove);
    }

    // Sweep the frequency of a resonant filter on every sample
    Filter swept(FILTER_BAND_PASS, 1000.0f, 8.0f);
    LFO lfo(7.0f, LFO_SQUARE);
    std::vector<float> output(SECOND * 2);
    for (size_t i = 0; i < output.size(); i++) {
        swept.set(2000.0f + lfo.process() * 1900.0f, 8.0f);
        output[i] = swept.process(noise(0.5f));
    }
    check(within(peak(output), 0.001f, 2.0f), "Filter: stays stable while its frequency jumps (peak of %.2f)", peak(output));

    OnePole one(1000.0f);
    corner = gainAt([&](float x) { return one.lowPass(x); }, 1000.0f);
    check(within(corner, -3.6f, -2.4f), "OnePole low-pass at 1 kHz: %.1f dB at 1 kHz", corner);

    OnePole dc(40.0f);
    float value = 0.0f;
    for (size_t i = 0; i < SECOND; i++) value = dc.highPass(0.5f);
    pass = gainAt([&](float x) { return dc.highPass(x); }, 1000.0f);
    check(fabsf(value) < 0.001f && fabsf(pass) < 0.1f, "OnePole high-pass at 40 Hz: removes an offset (%.5f left), %.2f dB at 1 kHz", value, pass);
};

static void testSmoothAndEnvelope()
{
    Smooth smooth(0.1f, 0.0f);
    smooth.set(1.0f);
    float value = 0.0f;
    for (size_t i = 0; i < SECOND / 10; i++) value = smooth.process();
    float later = value;
    for (size_t i = 0; i < SECOND; i++) later = smooth.process();
    check(within(value, 0.62f, 0.64f) && later > 0.999f, "Smooth: 63%% of the way after its time (%.3f), then arrives (%.4f)", value, later);

    Envelope envelope(0.002f, 0.1f);
    float level = 0.0f;
    for (size_t i = 0; i < SECOND / 2; i++) level = envelope.process(sine(i, 1000.0f, 0.5f));
    float fallen = level;
    for (size_t i = 0; i < SECOND; i++) fallen = envelope.process(0.0f);
    check(within(level, 0.3f, 0.5f) && fallen < 0.001f, "Envelope: follows a tone of 0.5 (%.3f) and falls back (%.5f)", level, fallen);
};

static void testTapTempo()
{
    TapTempo tap(1.0f);
    bool ok = !tap.tap(1000, 0.3f);
    ok &= !tap.isActive(0.3f);
    ok &= tap.tap(1500, 0.3f) && fabsf(tap.getInterval() - 0.5f) < 0.001f;
    ok &= tap.tap(1980, 0.3f) && fabsf(tap.getInterval() - 0.49f) < 0.001f; // mean of the two
    check(ok, "TapTempo: interval is the mean time between taps (%.3f s)", tap.getInterval());

    ok = tap.isActive(0.32f) && !tap.isActive(0.4f) && !tap.isActive(0.3f);
    check(ok, "TapTempo: in force until the pot is turned");

    ok = !tap.tap(5000, 0.4f); // after the timeout: a new run
    ok &= tap.tap(5250, 0.4f) && fabsf(tap.getInterval() - 0.25f) < 0.001f;
    tap.reset();
    ok &= !tap.tap(5500, 0.4f);
    check(ok, "TapTempo: starts again after the timeout and after a reset");

    TapTempo wrap(1.0f);
    wrap.tap(0xFFFFFF00u);
    check(wrap.tap(0x00000100u) && fabsf(wrap.getInterval() - 0.512f) < 0.001f, "TapTempo: copes with the millisecond counter wrapping around");
};

static void testEcho()
{
    Echo echo(1.0f);
    echo.setTime(0.25f);
    echo.setFeedback(0.5f);
    for (size_t i = 0; i < SECOND * 2; i++) echo.process(0.0f); // let the time settle

    std::vector<float> output(SECOND);
    for (size_t i = 0; i < output.size(); i++) output[i] = echo.process(pulse(i) * 0.1f);
    // The delay time glides to its setting in single precision, which leaves
    // it within about 0.02% (a few samples)
    size_t delay = SECOND / 4 + PULSE_LENGTH / 2;
    size_t first = peakIndex(output, 0, delay + delay / 2);
    size_t second = peakIndex(output, delay + delay / 2, delay * 2 + delay / 2);
    float ratio = fabsf(output[second]) / fabsf(output[first]);
    check(within((float) first, (float) delay - 6.0f, (float) delay + 6.0f) && within((float) (second - first), (float) (SECOND / 4) - 6.0f, (float) (SECOND / 4) + 6.0f)
        && within(output[first], 0.09f, 0.101f) && within(ratio, 0.45f, 0.55f),
        "Echo: echoes of 0.25 s at %.4f s and %.4f s, the second at %.2f of the first", (float) first / FS, (float) second / FS, ratio);

    // Hold the echoes for ever while more is played
    Echo held(0.5f);
    held.setTime(0.2f);
    held.setFeedback(1.0f);
    held.setModulation(0.05f);
    held.setFilter(2000.0f);
    std::vector<float> loud(SECOND * 20);
    for (size_t i = 0; i < loud.size(); i++) loud[i] = held.process(sine(i, 220.0f, 0.9f));
    check(within(peak(loud), 0.1f, 1.0f), "Echo: bounded with full feedback, filter and wobble (peak of %.3f after 20 s)", peak(loud));

    Echo quiet(0.5f);
    quiet.setTime(0.2f);
    quiet.setFeedback(0.5f);
    for (size_t i = 0; i < SECOND; i++) quiet.process(noise(0.5f));
    float tail = 1.0f;
    for (size_t i = 0; i < SECOND * 10; i++) tail = quiet.process(0.0f);
    check(fabsf(tail) < 1e-6f, "Echo: dies away to silence");
};

static void testMultiTapDelay()
{
    MultiTapDelay delay(1.0f);
    const Tap taps[3] = { { 0.25f, 1.0f }, { 0.5f, 0.5f }, { 1.0f, 0.25f } };
    delay.setTaps(3, taps);
    delay.setTime(0.4f);
    delay.setFeedback(0.0f);
    for (size_t i = 0; i < SECOND * 2; i++) delay.process(0.0f);

    std::vector<float> output(SECOND);
    for (size_t i = 0; i < output.size(); i++) output[i] = delay.process(pulse(i) * 0.1f);
    size_t time = (size_t) (0.4f * FS);
    bool ok = true;
    float levels[3];
    for (size_t t = 0; t < 3; t++) {
        size_t expected = (size_t) ((float) time * taps[t].position) + PULSE_LENGTH / 2;
        size_t index = peakIndex(output, expected - 20, expected + 20);
        levels[t] = output[index] / 0.1f;
        ok &= within((float) index, (float) expected - 6.0f, (float) expected + 6.0f) && within(levels[t], taps[t].level * 0.9f, taps[t].level * 1.01f);
    }
    check(ok, "MultiTapDelay: three echoes at their positions, with levels of %.2f, %.2f and %.2f", levels[0], levels[1], levels[2]);

    delay.setFeedback(1.0f);
    std::vector<float> loud(SECOND * 20);
    for (size_t i = 0; i < loud.size(); i++) loud[i] = delay.process(sine(i, 220.0f, 0.9f));
    check(within(peak(loud), 0.1f, 1.0f), "MultiTapDelay: bounded with full feedback (peak of %.3f after 20 s)", peak(loud));
};

static void testChorus()
{
    // A single voice without a sweep is a plain delay
    Chorus plain(0.06f);
    plain.setVoices(1);
    plain.setDepth(0.0f);
    plain.setTime(0.01f);
    for (size_t i = 0; i < SECOND; i++) plain.process(0.0f);
    std::vector<float> output(SECOND / 10);
    for (size_t i = 0; i < output.size(); i++) output[i] = plain.process(i == 0 ? 1.0f : 0.0f);
    size_t index = peakIndex(output, 0, output.size());
    check(within((float) index, 0.01f * FS - 2.0f, 0.01f * FS + 2.0f) && within(output[index], 0.9f, 1.01f), "Chorus: one voice without a sweep is a delay of 10 ms (%.2f ms)", 1000.0f * (float) index / FS);

    for (size_t voices = 1; voices <= CHORUS_MAX_VOICES; voices++) {
        Chorus chorus(0.06f);
        chorus.setVoices(voices);
        chorus.setTime(0.02f);
        chorus.setDepth(0.5f);
        chorus.setRate(2.0f);
        std::vector<float> input(SECOND * 2), sound(SECOND * 2);
        for (size_t i = 0; i < sound.size(); i++) {
            input[i] = sine(i, 440.0f, 0.5f);
            sound[i] = chorus.process(input[i]);
        }
        float level = db(rms(sound, SECOND) / rms(input, SECOND));
        // The sweep moves the pitch of each voice away from the input
        float spread = tone(sound, 440.0f, SECOND, 4096) / 0.5f;
        check(within(peak(sound), 0.1f, 0.75f) && within(level, -12.0f, 0.5f) && (voices > 1 || spread < 0.9f),
            "Chorus of %d: peak of %.2f for an input of 0.5, level of %.1f dB", (int) voices, peak(sound), level);
    }
};

static void testFlanger()
{
    // Without a sweep the flanger is a comb filter. A delay of 1 ms is half a
    // cycle at 500 Hz, which is cancelled, and a whole cycle at 1 kHz.
    Flanger flanger(0.008f);
    flanger.setDepth(0.0f);
    flanger.setFeedback(0.0f);
    flanger.setDelay(0.001f);
    for (size_t i = 0; i < SECOND; i++) flanger.process(0.0f);
    float cancelled = gainAt([&](float x) { return flanger.process(x); }, 500.0f);
    float doubled = gainAt([&](float x) { return flanger.process(x); }, 1000.0f);
    flanger.setInvert(true);
    float inverted = gainAt([&](float x) { return flanger.process(x); }, 500.0f);
    check(cancelled < -30.0f && fabsf(doubled) < 0.5f && fabsf(inverted) < 0.5f,
        "Flanger with a delay of 1 ms: %.1f dB at 500 Hz, %.1f dB at 1 kHz, %.1f dB at 500 Hz when inverted", cancelled, doubled, inverted);

    Flanger loud(0.008f);
    loud.setDelay(0.0005f);
    loud.setDepth(1.0f);
    loud.setRate(4.0f);
    loud.setFeedback(1.0f);
    std::vector<float> output(SECOND * 10);
    for (size_t i = 0; i < output.size(); i++) output[i] = loud.process(noise(0.9f));
    check(within(peak(output), 0.1f, 1.0f), "Flanger: bounded with full feedback (peak of %.3f)", peak(output));
};

static void testPhaser()
{
    // Two stages turn the phase by half a cycle at their frequency, which is
    // cancelled when it is added to the input
    Phaser phaser(2);
    phaser.setFrequency(1000.0f);
    phaser.setDepth(0.0f);
    phaser.setFeedback(0.0f);
    float notch = gainAt([&](float x) { return phaser.process(x); }, 1000.0f);
    float below = gainAt([&](float x) { return phaser.process(x); }, 50.0f);
    phaser.setMix(1.0f);
    float all = gainAt([&](float x) { return phaser.process(x); }, 1000.0f);
    check(notch < -30.0f && fabsf(below) < 0.5f && fabsf(all) < 0.1f,
        "Phaser of 2 stages at 1 kHz: %.1f dB at 1 kHz, %.1f dB at 50 Hz, %.2f dB from the filters alone", notch, below, all);

    for (size_t stages = 8; stages <= PHASER_MAX_STAGES; stages += 8) {
        Phaser swept(stages);
        swept.setFrequency(1100.0f);
        swept.setDepth(900.0f);
        swept.setRate(4.0f);
        swept.setFeedback(1.0f);
        std::vector<float> output(SECOND * 10);
        for (size_t i = 0; i < output.size(); i++) output[i] = swept.process(noise(0.9f));
        check(within(peak(output), 0.1f, 2.0f), "Phaser of %d stages: bounded with full feedback (peak of %.3f)", (int) stages, peak(output));
    }
};

static void testPitchShift()
{
    struct { float semitones, expected; } cases[] = {
        { 0.0f, 440.0f }, { 12.0f, 880.0f }, { -12.0f, 220.0f }, { 7.0f, 659.26f }, { 24.0f, 1760.0f },
    };
    for (auto &c : cases) {
        PitchShift shift(2048);
        shift.setSemitones(c.semitones);
        std::vector<float> output(SECOND * 2);
        for (size_t i = 0; i < output.size(); i++) output[i] = shift.process(sine(i, 440.0f, 0.5f));
        float wanted = tone(output, c.expected, SECOND, 512);
        float original = c.semitones == 0.0f ? 0.0f : tone(output, 440.0f, SECOND, 512);
        float level = db(rms(output, SECOND) / (0.5f * 0.7071f));
        check(wanted > 0.15f && original < wanted * 0.25f && within(level, -3.0f, 1.0f) && peak(output) < 0.75f,
            "PitchShift by %+.0f semitones: %.2f at %.0f Hz and %.2f at 440 Hz for an input of 0.5, level of %.1f dB", c.semitones, wanted, c.expected, original, level);
    }

    PitchShift mixed(1024);
    mixed.setSemitones(12.0f);
    mixed.setMix(0.0f);
    bool ok = true;
    for (size_t i = 0; i < 4096; i++) {
        float input = sine(i, 440.0f, 0.5f);
        ok &= mixed.process(input) == input;
    }
    check(ok, "PitchShift: a mix of 0.0 is the input alone");
};

static float reverbTail(float room, float from, float to)
{
    Reverb reverb(room, 0.5f);
    std::vector<float> output((size_t) (to * FS));
    for (size_t i = 0; i < output.size(); i++) output[i] = reverb.process(i < SECOND / 10 ? noise(0.5f) : 0.0f);
    return db(rms(output, (size_t) (from * FS)));
};

static void testReverb()
{
    float small = reverbTail(0.0f, 1.0f, 1.5f);
    float medium = reverbTail(0.5f, 1.0f, 1.5f);
    float large = reverbTail(1.0f, 1.0f, 1.5f);
    check(small < medium - 10.0f && medium < large - 10.0f && large > -60.0f,
        "Reverb: level 1 s after a burst of %.0f dB (small room), %.0f dB (medium) and %.0f dB (large)", small, medium, large);

    Reverb reverb(0.5f, 0.5f);
    std::vector<float> input(SECOND * 3), output(SECOND * 3);
    for (size_t i = 0; i < output.size(); i++) {
        input[i] = noise(0.25f);
        output[i] = reverb.process(input[i]);
    }
    float level = db(rms(output, SECOND) / rms(input, SECOND));
    check(reverb.isValid() && within(level, -15.0f, 0.0f), "Reverb: level of %.1f dB for steady noise in a medium room", level);

    float tail = 1.0f;
    for (size_t i = 0; i < SECOND * 20; i++) tail = reverb.process(0.0f);
    check(fabsf(tail) < 1e-6f, "Reverb: dies away to silence");

    // The largest room, with the loudest input at a frequency it resonates at
    Reverb loud(1.0f, 0.0f);
    std::vector<float> sound(SECOND * 20);
    for (size_t i = 0; i < sound.size(); i++) sound[i] = loud.process(i % 200 < 100 ? 1.0f : -1.0f);
    check(within(peak(sound), 0.1f, 1.0f), "Reverb: bounded in the largest room with a full scale input (peak of %.3f)", peak(sound));
};

static void testDistortion()
{
    static const char *names[DISTORTION_MODES] = { "clip", "overdrive", "waveshape", "lo-fi" };
    for (size_t mode = 0; mode < DISTORTION_MODES; mode++) {
        float harmonics[2];
        float peaks = 0.0f;
        for (size_t d = 0; d < 2; d++) {
            Distortion distortion((DistortionMode) mode);
            distortion.setDrive(d ? 1.0f : 0.0f);
            distortion.setGain(d ? 24.0f : 0.0f);
            std::vector<float> output(SECOND);
            for (size_t i = 0; i < output.size(); i++) output[i] = distortion.process(sine(i, 375.0f, 0.25f));
            // Everything which is left once the tone itself is taken out
            float total = rms(output, SECOND / 2);
            float fundamental = tone(output, 375.0f, SECOND / 2, 1024) * 0.7071f;
            harmonics[d] = sqrtf(fmaxf(total * total - fundamental * fundamental, 0.0f)) / total;
            peaks = fmaxf(peaks, peak(output));
        }
        check(peaks <= 1.0f && harmonics[0] < 0.05f && harmonics[1] > 0.2f,
            "Distortion %s: harmonics of %.1f%% without drive and %.0f%% with full drive and boost, peak of %.2f", names[mode], harmonics[0] * 100.0f, harmonics[1] * 100.0f, peaks);
    }

    Distortion clean(DISTORTION_OVERDRIVE);
    float gain = gainAt([&](float x) { return clean.process(x); }, 375.0f, 0.01f);
    check(fabsf(gain) < 0.1f, "Distortion: a quiet signal passes the overdrive at %.2f dB without drive", gain);
};

// Level in dB of the harmonics of a clipped tone which fold back, as the mean
// of those which land in the audible range
template <typename Process>
static float aliasing(Process process, float frequency = 4321.0f)
{
    std::vector<float> output(SECOND);
    for (size_t i = 0; i < output.size(); i++) output[i] = process(sine(i, frequency, 0.5f));

    double sum = 0.0;
    int count = 0;
    for (int harmonic = 7; harmonic <= 41; harmonic += 2) {
        float actual = frequency * (float) harmonic;
        if (actual < FS * 0.6f) continue; // too close to the limit to be removed
        float folded = fmodf(actual, FS);
        if (folded > FS * 0.5f) folded = FS - folded;
        if (folded > 12000.0f) continue;
        sum += toneLevel(output, folded, SECOND / 2);
        count++;
    }
    return (float) (sum / count);
};

static void testOversampler()
{
    for (size_t factor = 2; factor <= OVERSAMPLER_MAX_FACTOR; factor *= 2) {
        Oversampler clean(factor);
        float low = gainAt([&](float x) { return clean.process(x, [](float sample) { return sample; }); }, 1000.0f);
        float high = gainAt([&](float x) { return clean.process(x, [](float sample) { return sample; }); }, 15000.0f);
        float top = gainAt([&](float x) { return clean.process(x, [](float sample) { return sample; }); }, 18000.0f);
        check(fabsf(low) < 0.05f && fabsf(high) < 0.1f && fabsf(top) < 0.5f, "Oversampler of %d: %.2f dB at 1 kHz, %.2f dB at 15 kHz and %.2f dB at 18 kHz without processing", (int) factor, low, high, top);

        // The signal comes out after a fixed delay
        Oversampler delayed(factor);
        std::vector<float> output(1024);
        for (size_t i = 0; i < output.size(); i++) output[i] = delayed.process(pulse(i), [](float sample) { return sample; });
        size_t index = peakIndex(output, 0, output.size());
        float delay = (float) index - (float) (PULSE_LENGTH / 2);
        check(fabsf(delay - delayed.getDelay()) <= 0.6f, "Oversampler of %d: delay of %.0f samples (%.1f expected)", (int) factor, delay, delayed.getDelay());
    }

    auto clip = [](float sample) { return clampf(sample * 20.0f, -1.0f, 1.0f); };
    float plain = aliasing(clip);
    Oversampler two(2), four(4);
    float twice = aliasing([&](float x) { return two.process(x, clip); });
    float fourfold = aliasing([&](float x) { return four.process(x, clip); });
    check(twice < plain - 30.0f && fourfold < plain - 50.0f,
        "Oversampler: folded harmonics of a hard clip at %.0f dB, %.0f dB at 2x and %.0f dB at 4x", plain, twice, fourfold);

    for (size_t mode = 0; mode < DISTORTION_LOFI; mode++) {
        Distortion without((DistortionMode) mode, 1), with((DistortionMode) mode, 4);
        without.setDrive(1.0f);
        with.setDrive(1.0f);
        without.setGain(24.0f);
        with.setGain(24.0f);
        float before = aliasing([&](float x) { return without.process(x); });
        float after = aliasing([&](float x) { return with.process(x); });
        check(after < before - 10.0f, "Distortion mode %d: folded harmonics at %.0f dB without oversampling and %.0f dB with", (int) mode, before, after);
    }
};

static void testBitCrusher()
{
    BitCrusher crusher(2.0f, FS);
    std::vector<float> levels;
    for (size_t i = 0; i < SECOND; i++) {
        float value = crusher.process(sine(i, 100.0f, 0.99f));
        bool found = false;
        for (float level : levels) found |= level == value;
        if (!found) levels.push_back(value);
    }
    check(levels.size() == 5, "BitCrusher: 2 bits leave %d levels (2 to each side of zero)", (int) levels.size());

    BitCrusher slow(24.0f, 1000.0f);
    size_t changes = 0;
    float last = 0.0f;
    for (size_t i = 0; i < SECOND; i++) {
        float value = slow.process(noise(0.5f));
        if (value != last) changes++;
        last = value;
    }
    check(within((float) changes, 990.0f, 1001.0f), "BitCrusher: %d new samples in a second at a rate of 1 kHz", (int) changes);

    BitCrusher clean(24.0f, FS);
    float gain = gainAt([&](float x) { return clean.process(x); }, 1000.0f);
    check(fabsf(gain) < 0.01f, "BitCrusher: 24 bits at the full rate leave the signal as it is (%.3f dB)", gain);
};

static void testGate()
{
    Gate gate(-50.0f);
    std::vector<float> output(SECOND);
    for (size_t i = 0; i < SECOND; i++) output[i] = gate.process(noise(dbToGain(-65.0f)));
    float hiss = db(rms(output, SECOND / 2));
    bool closed = !gate.isOpen();

    for (size_t i = 0; i < SECOND; i++) output[i] = gate.process(sine(i, 220.0f, 0.1f) + noise(dbToGain(-65.0f)));
    float note = db(rms(output, SECOND / 2) / (0.1f * 0.7071f));
    bool open = gate.isOpen();
    // Time for the gate to let the note through
    size_t attack = 0;
    while (attack < SECOND && fabsf(output[attack]) < 0.05f) attack++;

    for (size_t i = 0; i < SECOND; i++) output[i] = gate.process(noise(dbToGain(-65.0f)));
    float after = db(rms(output, SECOND / 2));

    check(closed && hiss < -120.0f, "Gate at -50 dB: hiss of -65 dB is silenced (%.0f dB)", hiss);
    check(open && fabsf(note) < 0.1f && attack < SECOND / 50, "Gate: a note of -20 dB opens it within %.1f ms and passes at %.2f dB", 1000.0f * (float) attack / FS, note);
    check(!gate.isOpen() && after < -100.0f, "Gate: closes again after the note (%.0f dB)", after);

    // A loud signal is ignored for the given time
    gate.ignore(0.1f);
    size_t opened = 0;
    while (opened < SECOND && !gate.isOpen()) gate.process(sine(opened++, 220.0f, 0.1f));
    check(within((float) opened, 0.1f * FS, 0.11f * FS), "Gate: stays as it is for 100 ms when told to ignore the level (%.0f ms)", 1000.0f * (float) opened / FS);
};

int main()
{
    printf("Sample rate of %d Hz\n", (int) SAMPLE_RATE);

    testUtil();
    testLFO();
    testDelayLine();
    testFilter();
    testSmoothAndEnvelope();
    testTapTempo();
    testEcho();
    testMultiTapDelay();
    testChorus();
    testFlanger();
    testPhaser();
    testPitchShift();
    testReverb();
    testDistortion();
    testOversampler();
    testBitCrusher();
    testGate();

    printf("DSP-END %d failed\n", failures);
    return failures;
};
