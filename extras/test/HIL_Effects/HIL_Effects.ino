// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Hardware-in-the-loop test of the effects on a μChameleon (https://github.com/relic-se/uChameleon_Hardware).
//
// Setup:
// 1. Patch the output jack of the pedal to its input jack with an instrument cable.
// 2. Upload this sketch and open the serial monitor. The test starts once the monitor is open (or
//    after 15 seconds) and runs once, for about half a minute. Reset the device to run it again.
//
// A tone is played from `updateAudio`. The signal which comes back through the cable is processed
// by one effect after another, and the output of the effect is measured:
// - Signal: what the effect did to the tone (its level, harmonics, delay, pitch, ...), as a check
//   that it behaves on the device as it does in the test on a computer (extras/test/dsp).
// - Time: how long the effect takes to process a sample, as a share of the time there is for one
//   (20.8 us at 48 kHz), and whether the audio keeps up with the sample rate while it runs.
// - Memory: whether the delays of the longest effects fit.
//
// Each check prints a line starting with [PASS] or [FAIL] and the run ends with a line starting
// with HIL-END which reports the number of failed checks. Run extras/test/HIL first: this test
// relies on the signal path which that one checks.
//
// To test other configurations, pass the settings as compiler flags, for example `-DSINGLE_CORE`
// or `-DBUFFER_SIZE=512`.

#include "uChameleon.h"

#include <math.h>
#include <stdarg.h>

#include "dsp/Filter.h"
#include "dsp/LFO.h"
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

// Signal
#define TONE_AMPLITUDE 0.25f // of full scale
#define CAPTURE_LENGTH (SAMPLE_RATE / 5) // samples
// The capture is measured in parts of 20 ms, which hold a whole number of cycles of the tones
// that are used (multiples of 50 Hz)
#define SEGMENT_LENGTH (SAMPLE_RATE / 50)

// Limits
#define TONE_LEVEL_MINIMUM -40.0f // dBFS
#define LEVEL_TOLERANCE    1.5f   // dB
#define LATENCY_LIMIT      480    // frames
#define DELAY_TOLERANCE    8      // frames
#define TIME_LIMIT         0.6f   // of the time for one sample
#define RATE_LIMIT         0.01f  // of the sample rate
#define DETECT_THRESHOLD   0.004f // of full scale

// Control updates to wait for a change to settle
#define SETTLE      (CONTROL_RATE / 2)
#define SETTLE_LONG (CONTROL_RATE)     // for a delay time to glide to its setting
#define TAIL_WAIT   2                  // from the end of a tone to the capture of what is left

// Measurements of a capture
struct Result {
  float level;    // dBFS
  float peak;     // of full scale
  float probe[2]; // dBFS, level of the part at each of the frequencies of the case
  float residue;  // dB, everything apart from the first frequency relative to it
  int32_t latency; // frames from the start of a tone until the output, -2 if there was none
  float time;     // us to process a sample, mean
  float timeMax;  // us
  float rate;     // Hz, frames which were processed per second
};

enum Measure {
  STEADY, // capture while the tone plays
  BURST,  // start the tone from silence and count the frames until there is output
  TAIL,   // capture after the tone has stopped
};

struct Case {
  const char *name;
  void (*setup)();
  float (*process)(float);
  Measure measure;
  float frequency; // Hz, of the tone
  float amplitude;
  float probe[2];  // Hz
  bool timed;      // check the processing time
  void (*verify)(const Result &result);
};

// The effects are called from updateAudio(), which the library runs from RAM. Their functions are
// placed there as well: in flash they are held up whenever core0 pushes them out of the cache of
// the flash, which printing a result does.
#define AUDIO_FUNC __attribute__((section(".time_critical.effects")))

// Effects
//
// The delays are shorter than in the examples, so that all of the effects fit in the memory at
// once. The full lengths are tried on their own at the end.

static OnePole inputFilter(20.0f); // removes the DC offset of the input

static Distortion distortion(DISTORTION_OVERDRIVE);
static BitCrusher bitCrusher;
static Filter filter(FILTER_LOW_PASS, 500.0f);
static Filter eqBass(FILTER_LOW_SHELF, 120.0f);
static Filter eqMid(FILTER_PEAK, 800.0f, 0.9f);
static Filter eqTreble(FILTER_HIGH_SHELF, 3200.0f);
static Echo echo(0.25f);
static MultiTapDelay multiTap(0.25f);
static Chorus chorus(0.06f);
static Flanger flanger(0.008f);
static Phaser phaser(8);
static PitchShift pitchShift(2048);
static PitchShift vibrato(1024);
static LFO vibratoLFO(4.0f, LFO_SINE);
static Reverb reverb;
static PitchShift shimmer(2048);
static Filter reverbLowPass(FILTER_LOW_PASS, 16000.0f);
static Filter reverbHighPass(FILTER_HIGH_PASS, 200.0f);
static Filter reverbTone(FILTER_LOW_PASS, 3000.0f);
static Gate gate;

AUDIO_FUNC static float processDistortion(float sample) { return distortion.process(sample); }

// The oversampling on its own, around a function which costs next to nothing
static Oversampler oversampler2(2), oversampler4(4);
AUDIO_FUNC static float processOversampler2(float sample) {
  return oversampler2.process(sample, [](float value) { return clampf(value, -1.0f, 1.0f); });
}
AUDIO_FUNC static float processOversampler4(float sample) {
  return oversampler4.process(sample, [](float value) { return clampf(value, -1.0f, 1.0f); });
}
AUDIO_FUNC static float processBitCrusher(float sample) { return bitCrusher.process(sample); }
AUDIO_FUNC static float processFilter(float sample) { return filter.process(sample); }
AUDIO_FUNC static float processEQ(float sample) { return eqTreble.process(eqMid.process(eqBass.process(sample))); }
AUDIO_FUNC static float processEcho(float sample) { return echo.process(sample); }
AUDIO_FUNC static float processMultiTap(float sample) { return multiTap.process(sample); }
AUDIO_FUNC static float processChorus(float sample) { return chorus.process(sample); }
AUDIO_FUNC static float processFlanger(float sample) { return flanger.process(sample); }
AUDIO_FUNC static float processPhaser(float sample) { return phaser.process(sample); }
AUDIO_FUNC static float processPitchShift(float sample) { return pitchShift.process(sample); }
AUDIO_FUNC static float processGate(float sample) { return gate.process(sample); }

// As in the Vibrato example: the pitch is set for every sample
AUDIO_FUNC static float processVibrato(float sample) {
  vibrato.setSemitones(vibratoLFO.process());
  return vibrato.process(sample);
}

// As in the Reverb example, with the shimmer and the filter switched on
AUDIO_FUNC static float processReverb(float sample) {
  sample += shimmer.process(sample) * 0.5f;
  sample = reverbHighPass.process(reverbLowPass.process(sample));
  return reverbTone.process(reverb.process(sample));
}

// Shared between the control code and the audio code, which run on different cores
static float capture[CAPTURE_LENGTH];
static volatile uint32_t captureIndex = CAPTURE_LENGTH; // CAPTURE_LENGTH when idle
static volatile uint32_t captureStart = 0, captureEnd = 0; // us
static volatile uint32_t timeSum = 0, timeMax = 0; // us

static float (*volatile processor)(float) = nullptr;
static volatile bool toneEnabled = false;
static volatile float toneIncrement = 0.0f;
static volatile float toneAmplitude = 0.0f;
static float tonePhase = 0.0f;

static volatile bool burstRequested = false;
static volatile bool burstActive = false;
static volatile int32_t burstLatency = -1; // frames, -1 while waiting and -2 if nothing came back
static uint32_t burstFrames = 0;

static bool running = false;
static int passed = 0;
static int failed = 0;

// Results which later cases are compared with
static float reference = 0.0f;       // dBFS, level of the tone without an effect
static int32_t loopLatency = 0;      // frames, without an effect
static float flangerLevel = 0.0f;    // dBFS
static float reverbLevel = 0.0f;     // dBFS

static void check(const char *name, bool result, const char *format, ...) {
  char detail[160];
  va_list args;
  va_start(args, format);
  vsnprintf(detail, sizeof(detail), format, args);
  va_end(args);

  Serial.printf("[%s] %s (%s)\n", result ? "PASS" : "FAIL", name, detail);
  if (result) passed++;
  else failed++;
}

static void finish() {
  Serial.printf("HIL-END passed=%d failed=%d\n", passed, failed);
  running = false;
}

static float decibels(float power) {
  return 10.0f * log10f(power + 1e-20f);
}

// Mean power of the part of the capture at a frequency
static float probePower(float frequency, float mean) {
  float total = 0.0f;
  size_t segments = CAPTURE_LENGTH / SEGMENT_LENGTH;
  for (size_t segment = 0; segment < segments; segment++) {
    const float *samples = &capture[segment * SEGMENT_LENGTH];
    float sine = 0.0f, cosine = 0.0f;
    for (size_t i = 0; i < SEGMENT_LENGTH; i++) {
      float angle = 2.0f * PI * frequency * (float) i / (float) SAMPLE_RATE;
      sine += (samples[i] - mean) * sinf(angle);
      cosine += (samples[i] - mean) * cosf(angle);
    }
    total += (sine * sine + cosine * cosine) * 2.0f / ((float) SEGMENT_LENGTH * SEGMENT_LENGTH);
  }
  return total / (float) segments;
}

static void analyze(const Case &test, Result &result) {
  float sum = 0.0f;
  for (size_t i = 0; i < CAPTURE_LENGTH; i++) sum += capture[i];
  float mean = sum / CAPTURE_LENGTH;

  float power = 0.0f;
  result.peak = 0.0f;
  for (size_t i = 0; i < CAPTURE_LENGTH; i++) {
    float sample = capture[i] - mean;
    power += sample * sample;
    if (fabsf(capture[i]) > result.peak) result.peak = fabsf(capture[i]);
  }
  power /= CAPTURE_LENGTH;
  result.level = decibels(power);

  float first = probePower(test.probe[0], mean);
  result.probe[0] = decibels(first);
  result.probe[1] = decibels(probePower(test.probe[1], mean));
  float remainder = power - first;
  if (remainder < 1e-20f) remainder = 1e-20f;
  result.residue = 10.0f * log10f(remainder / (first + 1e-20f));

  result.time = (float) timeSum / CAPTURE_LENGTH;
  result.timeMax = (float) timeMax;
  result.rate = (float) (CAPTURE_LENGTH - 1) * 1e6f / (float) (captureEnd - captureStart);
}

// Cases

static void verifyLoopback(const Result &result) {
  reference = result.level;
  check("loopback: tone level", result.level > TONE_LEVEL_MINIMUM, "%.1f dBFS", result.level);
  Serial.printf("[INFO] time to measure a sample without an effect: %.2f us\n", result.time);
}

static void verifyLoopbackLatency(const Result &result) {
  loopLatency = result.latency;
  check("loopback: latency", result.latency > 0 && result.latency < LATENCY_LIMIT, "%ld frames, %.2f ms", (long) result.latency, result.latency * 1000.0f / SAMPLE_RATE);
}

static void setupDistortionClean() {
  distortion.setMode(DISTORTION_OVERDRIVE);
  distortion.setGain(0.0f);
  distortion.setDrive(0.0f);
}

static void verifyDistortionClean(const Result &result) {
  check("distortion without drive: level", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
  check("distortion without drive: harmonics", result.residue < -30.0f, "%.1f dB", result.residue);
}

static void verifyOversampler2(const Result &result) {
  check("oversampling of 2: level", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void verifyOversampler4(const Result &result) {
  check("oversampling of 4: level", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void setupDistortionDriven() {
  distortion.setGain(24.0f);
  distortion.setDrive(1.0f);
}

static void verifyDistortionDriven(const Result &result) {
  check("distortion with drive: third harmonic", result.probe[1] > result.probe[0] - 25.0f, "%.1f dB", result.probe[1] - result.probe[0]);
  check("distortion with drive: level", result.peak <= 1.0f && result.level > reference, "%.1f dB, peak of %.3f", result.level - reference, result.peak);
}

static void setupBitCrusher() {
  bitCrusher.setBits(8.0f);
  bitCrusher.setRate(6000.0f);
}

static void verifyBitCrusher(const Result &result) {
  check("bit crusher: level", fabsf(result.probe[0] - reference) < 3.0f, "%.1f dB", result.probe[0] - reference);
  check("bit crusher: noise", result.residue > -30.0f, "%.1f dB", result.residue);
}

static void verifyFilterPass(const Result &result) {
  check("filter at 500 Hz: tone of 250 Hz", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void verifyFilterStop(const Result &result) {
  check("filter at 500 Hz: tone of 4 kHz", result.probe[0] < reference - 25.0f, "%.1f dB", result.probe[0] - reference);
}

static void setupEQ() {
  // As in the EQ example, with the mid cut by as much as it goes
  eqBass.setGain(0.0f);
  eqMid.setGain(-12.0f);
  eqTreble.setGain(0.0f);
}

static void verifyEQCut(const Result &result) {
  check("equalizer with the mid cut by 12 dB: tone of 800 Hz", fabsf(result.level - reference + 12.0f) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void verifyEQFlat(const Result &result) {
  check("equalizer with the mid cut by 12 dB: tone of 8 kHz", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void setupEchoDelay() {
  echo.setTime(0.1f);
  echo.setFeedback(0.0f);
  echo.setFilter(0.0f);
  echo.setModulation(0.0f);
}

// The latency of the loop is not constant: it grows by a buffer when core0 serves an interrupt of
// the I2S late (the USB serial port can hold it up for long enough) and shrinks again when the
// audio core falls behind. So it is measured just before and just after the delay of an effect,
// which has to match one of the two.
static int32_t loopBefore = 0, loopAfter = 0;

static void verifyDelay(const char *name, const Result &result, int32_t expected) {
  int32_t before = result.latency - loopBefore;
  int32_t after = result.latency - loopAfter;
  int32_t delay = abs(after - expected) < abs(before - expected) ? after : before;
  check(name, result.latency > 0 && loopBefore > 0 && loopAfter > 0 && abs(delay - expected) <= DELAY_TOLERANCE,
    "%ld frames, expected %ld, with the loop at %ld frames before and %ld after", (long) delay, (long) expected, (long) loopBefore, (long) loopAfter);
}

static void verifyEchoDelay(const Result &result) {
  verifyDelay("echo: delay of 100 ms", result, SAMPLE_RATE / 10);
}

static void setupEchoFull() {
  echo.setTime(0.2f);
  echo.setFeedback(0.7f);
  echo.setFilter(2000.0f);
  echo.setModulation(0.05f);
}

static void verifyEchoFull(const Result &result) {
  check("echo with feedback, filter and wobble: level", result.peak <= 1.0f && result.level > reference - 12.0f, "%.1f dB, peak of %.3f", result.level - reference, result.peak);
}

static const Tap TAPS_TWO[2] = { { 0.5f, 1.0f }, { 1.0f, 1.0f } };
static const Tap TAPS_EIGHT[8] = {
  { 0.125f, 0.3f }, { 0.25f, 0.3f }, { 0.375f, 0.3f }, { 0.5f, 0.3f },
  { 0.625f, 0.3f }, { 0.75f, 0.3f }, { 0.875f, 0.3f }, { 1.0f, 0.3f },
};

static void setupMultiTapDelay() {
  multiTap.setTime(0.2f);
  multiTap.setFeedback(0.0f);
  multiTap.setTaps(2, TAPS_TWO);
}

static void verifyMultiTapDelay(const Result &result) {
  verifyDelay("multi-tap delay: first echo at 100 ms", result, SAMPLE_RATE / 10);
}

static void setupMultiTapFull() {
  multiTap.setFeedback(0.5f);
  multiTap.setTaps(8, TAPS_EIGHT);
}

static void verifyMultiTapFull(const Result &result) {
  check("multi-tap delay of 8 echoes: level", result.peak <= 1.0f && result.level > reference - 20.0f, "%.1f dB, peak of %.3f", result.level - reference, result.peak);
}

static void setupChorusDelay() {
  chorus.setVoices(1);
  chorus.setDepth(0.0f);
  chorus.setTime(0.01f);
}

static void verifyChorusDelay(const Result &result) {
  verifyDelay("chorus: one voice without a sweep is a delay of 10 ms", result, SAMPLE_RATE / 100);
}

static void setupChorusFull() {
  chorus.setVoices(CHORUS_MAX_VOICES);
  chorus.setDepth(0.5f);
  chorus.setTime(0.02f);
  chorus.setRate(2.0f);
}

static void verifyChorusFull(const Result &result) {
  check("chorus of 4 voices: level", result.level < reference + 1.0f && result.level > reference - 14.0f, "%.1f dB", result.level - reference);
}

static void setupFlangerComb() {
  // Without a sweep the flanger is a comb filter. A delay of 1 ms is a whole cycle at 1 kHz and
  // half a cycle at 500 Hz, which is cancelled.
  flanger.setDepth(0.0f);
  flanger.setFeedback(0.0f);
  flanger.setInvert(false);
  flanger.setDelay(0.001f);
}

static void verifyFlangerPass(const Result &result) {
  flangerLevel = result.level;
  check("flanger with a delay of 1 ms: tone of 1 kHz", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void verifyFlangerStop(const Result &result) {
  check("flanger with a delay of 1 ms: tone of 500 Hz", result.probe[0] < flangerLevel - 20.0f, "%.1f dB", result.probe[0] - flangerLevel);
}

static void setupFlangerFull() {
  flanger.setDepth(1.0f);
  flanger.setFeedback(0.75f);
  flanger.setRate(4.0f);
}

static void verifyFlangerFull(const Result &result) {
  check("flanger with a sweep and feedback: level", result.peak < 1.0f && result.level > reference - 20.0f, "%.1f dB, peak of %.3f", result.level - reference, result.peak);
}

static void setupPhaserNotch() {
  // Two stages turn the phase by half a cycle at their frequency, which is cancelled
  phaser.setStages(2);
  phaser.setFrequency(1000.0f);
  phaser.setDepth(0.0f);
  phaser.setFeedback(0.0f);
}

static void verifyPhaserNotch(const Result &result) {
  check("phaser of 2 stages at 1 kHz: tone of 1 kHz", result.probe[0] < reference - 20.0f, "%.1f dB", result.probe[0] - reference);
}

static void setupPhaserFull() {
  phaser.setStages(PHASER_MAX_STAGES);
  phaser.setFrequency(1100.0f);
  phaser.setDepth(900.0f);
  phaser.setRate(4.0f);
  phaser.setFeedback(0.9f);
}

static void verifyPhaserFull(const Result &result) {
  check("phaser of 32 stages with a sweep and feedback: level", result.peak < 2.0f && result.level > reference - 20.0f, "%.1f dB, peak of %.3f", result.level - reference, result.peak);
}

static void setupPitchShift() {
  pitchShift.setSemitones(12.0f);
}

static void verifyPitchShift(const Result &result) {
  check("pitch shift of an octave: tone of 500 Hz comes out at 1 kHz", result.probe[0] > reference - 9.0f && result.probe[0] > result.probe[1] + 10.0f,
    "%.1f dB at 1 kHz, %.1f dB at 500 Hz", result.probe[0] - reference, result.probe[1] - reference);
}

static void verifyVibrato(const Result &result) {
  check("vibrato: level", result.level < reference + 1.0f && result.level > reference - 4.0f, "%.1f dB", result.level - reference);
}

static void setupReverb() {
  reverb.setRoomSize(0.9f);
  reverb.setDamping(0.5f);
  shimmer.setSemitones(12.0f);
}

static void verifyReverb(const Result &result) {
  reverbLevel = result.level;
  check("reverb: memory", reverb.isValid(), "%s", reverb.isValid() ? "allocated" : "none");
  check("reverb with shimmer and filter: level", result.peak <= 1.0f && result.level > reference - 30.0f, "%.1f dB, peak of %.3f", result.level - reference, result.peak);
}

static void verifyReverbTail(const Result &result) {
  check("reverb: carries on after the tone", result.level > reverbLevel - 12.0f, "%.1f dB, %d ms after the tone", result.level - reverbLevel, TAIL_WAIT * 1000 / CONTROL_RATE);
}

static void verifyLoopbackTail(const Result &result) {
  check("loopback: silent after the tone", result.level < reference - 40.0f, "%.1f dB, %d ms after the tone", result.level - reference, TAIL_WAIT * 1000 / CONTROL_RATE);
}

static void setupGate() {
  // 20 dB below the peaks of the tone
  gate.setThreshold(reference + 3.0f - 20.0f);
}

static void verifyGateOpen(const Result &result) {
  check("gate: open for the tone", gate.isOpen() && fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
}

static void verifyGateClosed(const Result &result) {
  check("gate: closed for a tone 40 dB quieter", !gate.isOpen() && result.level < reference - 60.0f, "%.1f dB", result.level - reference);
}

static const Case CASES[] = {
  // name, setup, process, measure, frequency, amplitude, probes, timed, verify
  { "loopback", nullptr, nullptr, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyLoopback },
  { "loopback", nullptr, nullptr, BURST, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyLoopbackLatency },
  { "loopback", nullptr, nullptr, TAIL, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyLoopbackTail },

  { "distortion without drive", setupDistortionClean, processDistortion, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyDistortionClean },
  { "oversampling of 2", nullptr, processOversampler2, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyOversampler2 },
  { "oversampling of 4", nullptr, processOversampler4, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyOversampler4 },
  { "distortion with drive", setupDistortionDriven, processDistortion, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyDistortionDriven },
  { "bit crusher", setupBitCrusher, processBitCrusher, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyBitCrusher },

  { "filter", nullptr, processFilter, STEADY, 250.0f, TONE_AMPLITUDE, { 250.0f, 750.0f }, true, verifyFilterPass },
  { "filter", nullptr, processFilter, STEADY, 4000.0f, TONE_AMPLITUDE, { 4000.0f, 12000.0f }, false, verifyFilterStop },
  { "equalizer", setupEQ, processEQ, STEADY, 800.0f, TONE_AMPLITUDE, { 800.0f, 2400.0f }, true, verifyEQCut },
  { "equalizer", nullptr, processEQ, STEADY, 8000.0f, TONE_AMPLITUDE, { 8000.0f, 16000.0f }, false, verifyEQFlat },

  { "echo", setupEchoDelay, processEcho, BURST, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyEchoDelay },
  { "echo", setupEchoFull, processEcho, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyEchoFull },
  { "multi-tap delay", setupMultiTapDelay, processMultiTap, BURST, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyMultiTapDelay },
  { "multi-tap delay", setupMultiTapFull, processMultiTap, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyMultiTapFull },

  { "chorus", setupChorusDelay, processChorus, BURST, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyChorusDelay },
  { "chorus", setupChorusFull, processChorus, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyChorusFull },
  { "flanger", setupFlangerComb, processFlanger, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyFlangerPass },
  { "flanger", nullptr, processFlanger, STEADY, 500.0f, TONE_AMPLITUDE, { 500.0f, 1500.0f }, false, verifyFlangerStop },
  { "flanger", setupFlangerFull, processFlanger, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyFlangerFull },
  { "phaser", setupPhaserNotch, processPhaser, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyPhaserNotch },
  { "phaser", setupPhaserFull, processPhaser, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyPhaserFull },

  { "pitch shift", setupPitchShift, processPitchShift, STEADY, 500.0f, TONE_AMPLITUDE, { 1000.0f, 500.0f }, true, verifyPitchShift },
  { "vibrato", nullptr, processVibrato, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyVibrato },

  { "reverb", setupReverb, processReverb, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyReverb },
  { "reverb", nullptr, processReverb, TAIL, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, false, verifyReverbTail },

  { "gate", setupGate, processGate, STEADY, 1000.0f, TONE_AMPLITUDE, { 1000.0f, 3000.0f }, true, verifyGateOpen },
  { "gate", nullptr, processGate, STEADY, 1000.0f, TONE_AMPLITUDE * 0.01f, { 1000.0f, 3000.0f }, false, verifyGateClosed },
};
#define CASE_COUNT (sizeof(CASES) / sizeof(CASES[0]))

// The delays of the Echo and MultiTapDelay examples, which are too long to keep with the others
static void checkMemory() {
  check("memory: delays of the other effects", echo.isValid() && multiTap.isValid() && chorus.isValid() && flanger.isValid()
    && pitchShift.isValid() && vibrato.isValid() && shimmer.isValid(), "%d bytes of heap free", rp2040.getFreeHeap());

  Echo *longEcho = new Echo(1.0f);
  bool valid = longEcho && longEcho->isValid();
  int free = rp2040.getFreeHeap();
  delete longEcho;
  check("memory: echo of 1 s", valid, "%d bytes of heap free with it", free);

  MultiTapDelay *longMultiTap = new MultiTapDelay(1.0f);
  valid = longMultiTap && longMultiTap->isValid();
  free = rp2040.getFreeHeap();
  delete longMultiTap;
  check("memory: multi-tap delay of 1 s", valid, "%d bytes of heap free with it", free);
}

void setup(void) {
  Serial.begin(115200);
  while (!Serial && millis() < 15000) delay(10);
  delay(300);
  Serial.println("HIL-BEGIN");

  // The output is patched to the input, so the loop is measured without gain
  uchameleon.setInputGain(-INPUT_GAIN);
  uchameleon.setOutputGain(0);
  running = uchameleon.begin();
  check("begin", running, "%d Hz, %d channel(s), %d byte buffers", SAMPLE_RATE, CHANNEL_COUNT, BUFFER_SIZE);
  if (!running) {
    finish();
    return;
  }

  uchameleon.setMix(1.0);
  uchameleon.setLevel(1.0);
  uchameleon.setBypass(false);
}

// Each case is a sequence of steps. A control update runs the next step once the settling time
// has passed and the measurement which was started by the previous step is complete.
void updateControl(size_t samples) {
  static size_t index = 0;
  static int step = 0;
  static int32_t effectLatency = 0;
  static int wait = SETTLE;

  (void) samples;
  if (!running) return;
  if (wait > 0) {
    wait--;
    return;
  }
  if (captureIndex < CAPTURE_LENGTH) return;

  if (index >= CASE_COUNT) {
    toneEnabled = false;
    processor = nullptr;
    checkMemory();
    finish();
    return;
  }

  const Case &test = CASES[index];
  Result result = {};

  switch (step++) {
    case 0:
      // Prepare the effect and the tone
      toneEnabled = false;
      if (test.setup) test.setup();
      processor = test.process;
      toneIncrement = test.frequency / SAMPLE_RATE;
      toneAmplitude = test.amplitude;
      if (test.measure == BURST) {
        burstActive = false;
        wait = SETTLE_LONG;
      } else {
        toneEnabled = true;
        wait = SETTLE;
      }
      break;

    case 1:
      // Start the measurement
      if (test.measure == BURST && test.process) {
        // The latency of the loop first, without the effect
        processor = nullptr;
        wait = TAIL_WAIT;
        step = 10;
      } else if (test.measure == BURST) {
        burstRequested = true;
        wait = SETTLE;
      } else if (test.measure == TAIL) {
        toneEnabled = false;
        wait = TAIL_WAIT;
        step = 3;
      } else {
        captureIndex = 0;
      }
      break;

    case 2:
      // Report
      if (test.measure == BURST) {
        result.latency = burstLatency;
        burstActive = false;
        toneEnabled = false;
      } else {
        analyze(test, result);
      }
      test.verify(result);

      if (test.timed) {
        char name[64];
        snprintf(name, sizeof(name), "%s: processing time", test.name);
        float period = 1e6f / SAMPLE_RATE;
        check(name, result.time < period * TIME_LIMIT, "%.2f us, %.0f%% of a sample, longest %.0f us", result.time, 100.0f * result.time / period, result.timeMax);
        snprintf(name, sizeof(name), "%s: keeps up", test.name);
        check(name, fabsf(result.rate / SAMPLE_RATE - 1.0f) < RATE_LIMIT, "%.0f samples a second", result.rate);
      }

      index++;
      step = 0;
      break;

    // The delay of an effect: a burst through the loop alone, one through the effect and one
    // through the loop alone again

    case 10:
    case 12:
    case 14:
      burstRequested = true;
      wait = SETTLE;
      break;

    case 11:
      loopBefore = burstLatency;
      burstActive = false;
      toneEnabled = false;
      processor = test.process;
      wait = SETTLE;
      break;

    case 13:
      effectLatency = burstLatency;
      burstActive = false;
      toneEnabled = false;
      processor = nullptr;
      wait = SETTLE;
      break;

    case 15:
      loopAfter = burstLatency;
      burstLatency = effectLatency;
      step = 2;
      break;

    case 3:
      // A tail: capture what is left after the tone, then report
      captureIndex = 0;
      step = 2;
      break;
  }
}

void updateAudio(float *l, float *r) {
  float input = inputFilter.highPass(*l);

  // The signal which comes back is processed by the effect of the case
  float (*process)(float) = processor;
  uint32_t start = time_us_32();
  float output = process ? process(input) : input;
  uint32_t elapsed = time_us_32() - start;

  uint32_t index = captureIndex;
  if (index < CAPTURE_LENGTH) {
    if (index == 0) {
      captureStart = start;
      timeSum = 0;
      timeMax = 0;
    }
    capture[index] = output;
    timeSum = timeSum + elapsed;
    if (elapsed > timeMax) timeMax = elapsed;
    if (index + 1 == CAPTURE_LENGTH) captureEnd = start;
    captureIndex = index + 1;
  }

  if (burstRequested) {
    burstRequested = false;
    burstActive = true;
    burstFrames = 0;
    burstLatency = -1;
    tonePhase = 0.25f; // Start at the peak
    toneEnabled = true;
  }

  if (burstActive && burstLatency == -1) {
    if (fabsf(output) > DETECT_THRESHOLD) burstLatency = burstFrames;
    else if (++burstFrames > SAMPLE_RATE) burstLatency = -2;
  }

  // The tone is played to the output
  float sample = 0.0f;
  if (toneEnabled) {
    tonePhase += toneIncrement;
    if (tonePhase >= 1.0f) tonePhase -= 1.0f;
    sample = toneAmplitude * fastSin(tonePhase);
  }

  *l = sample;
  *r = sample;
}
