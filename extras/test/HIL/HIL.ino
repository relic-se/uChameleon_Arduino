// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Hardware-in-the-loop test of the library on a μChameleon (https://github.com/relic-se/uChameleon_Hardware).
//
// Setup:
// 1. Patch the output jack of the pedal to its input jack with an instrument cable.
// 2. Upload this sketch and open the serial monitor. The test starts once the monitor is open (or
//    after 15 seconds) and runs once. Reset the device to run it again.
//
// A 1 kHz tone is played from `updateAudio` and the signal which comes back is measured:
// - Signal: noise floor, level, THD+N and symmetry of the recorded tone.
// - Timing: the sample rate, the round-trip latency and whether the latency recovers after the
//   audio core has been stalled.
// - Controls: the change in level from `setLevel`, the true bypass and the range of the pots.
//
// Each check prints a line starting with [PASS] or [FAIL] and the run ends with a line starting
// with HIL-END which reports the number of failed checks.
//
// The mix is kept fully wet. With the output patched to the input, the dry signal would be fed
// back into itself.
//
// To test other configurations, pass the settings as compiler flags, for example
// `-DCHANNEL_COUNT=2`, `-DSINGLE_CORE` or `-DBUFFER_SIZE=512`.

#include "uChameleon.h"

#include <math.h>
#include <stdarg.h>

// Measurements of a capture
struct Capture {
  float level; // dBFS
  float thdn;  // dB relative to the tone
  float minimum;
  float maximum;
  float mean;
};

// Signal
#define TONE_CYCLE     (SAMPLE_RATE / 1000) // samples, 1 kHz
#define TONE_AMPLITUDE 0.25f // of full scale
#define CAPTURE_LENGTH (TONE_CYCLE * 100)  // samples, a whole number of cycles

// Limits
#define NOISE_FLOOR_LIMIT    -70.0f // dBFS
#define TONE_LEVEL_MINIMUM   -40.0f // dBFS
#define THDN_LIMIT           -40.0f // dB
#define SYMMETRY_LIMIT       0.02f  // of the peak to peak level
#define SAMPLE_RATE_LIMIT    0.005f // of the sample rate
#define LATENCY_LIMIT        480    // frames
#define LEVEL_TOLERANCE      1.5f   // dB
#define MUTE_LIMIT           -60.0f // dB relative to the tone
#define DETECT_THRESHOLD     0.004f // of full scale
#define STALL_TIME           25     // ms

// Control updates to wait for a change to settle (half a second)
#define SETTLE (CONTROL_RATE / 2)

static float toneTable[TONE_CYCLE];
static float capture[CAPTURE_LENGTH];

// Shared between the control code and the audio code, which run on different cores
static volatile uint32_t captureIndex = CAPTURE_LENGTH; // CAPTURE_LENGTH when idle
static volatile bool toneEnabled = false;
static volatile uint32_t frameCount = 0;
static volatile bool burstRequested = false;
static volatile bool burstActive = false;
static volatile int32_t burstLatency = -1; // frames, -1 while waiting and -2 if nothing came back
static volatile bool stallRequested = false;

static uint32_t tonePhase = 0;
static uint32_t burstFrames = 0;

static bool running = false;
static int passed = 0;
static int failed = 0;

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

// Measures the capture: the tone is fitted and everything which remains counts as noise
static Capture analyze() {
  Capture result;

  double sum = 0.0;
  for (size_t i = 0; i < CAPTURE_LENGTH; i++) sum += capture[i];
  result.mean = sum / CAPTURE_LENGTH;

  double power = 0.0, sine = 0.0, cosine = 0.0;
  result.minimum = 1.0f;
  result.maximum = -1.0f;
  for (size_t i = 0; i < CAPTURE_LENGTH; i++) {
    double sample = capture[i] - result.mean;
    double angle = 2.0 * PI * (i % TONE_CYCLE) / TONE_CYCLE;
    power += sample * sample;
    sine += sample * sin(angle);
    cosine += sample * cos(angle);
    if (capture[i] < result.minimum) result.minimum = capture[i];
    if (capture[i] > result.maximum) result.maximum = capture[i];
  }
  power /= CAPTURE_LENGTH;

  double tonePower = (sine * sine + cosine * cosine) * 2.0 / ((double) CAPTURE_LENGTH * CAPTURE_LENGTH);
  double remainder = power - tonePower;
  if (remainder < 1e-20) remainder = 1e-20;

  result.level = 10.0 * log10(power + 1e-20);
  result.thdn = 10.0 * log10(remainder / (tonePower + 1e-20));
  return result;
}

void setup(void) {
  Serial.begin(115200);
  while (!Serial && millis() < 15000) delay(10);
  delay(300);
  Serial.println("HIL-BEGIN");

  for (size_t i = 0; i < TONE_CYCLE; i++) {
    toneTable[i] = TONE_AMPLITUDE * sinf(2.0f * PI * i / TONE_CYCLE);
  }

  // The output is patched to the input, so the loop is measured without gain
  uchameleon.setInputGain(-INPUT_GAIN);
  uchameleon.setOutputGain(0);
  running = uchameleon.begin();
  check("begin", running, "system clock %lu Hz, %d channel(s), %d byte buffers",
    (unsigned long) clock_get_hz(clk_sys), CHANNEL_COUNT, BUFFER_SIZE);
  if (!running) {
    finish();
    return;
  }

  uchameleon.setMix(1.0);
  uchameleon.setLevel(1.0);
  uchameleon.setBypass(false);
}

// The test is a sequence of steps. Each control update runs the next step once the settling time
// has passed and the capture which was started by the previous step is complete.
void updateControl(size_t samples) {
  static int step = 0;
  static int wait = SETTLE;
  static float reference = 0.0f; // dBFS
  static uint32_t startFrames, startTime;
  static int32_t latency[6];
  static int latencyCount = 0;

  (void) samples;
  if (!running) return;
  if (wait > 0) {
    wait--;
    return;
  }
  if (captureIndex < CAPTURE_LENGTH) return;

  Capture result;
  switch (step++) {

    // Signal

    case 0:
      captureIndex = 0;
      break;

    case 1:
      result = analyze();
      check("noise floor", result.level < NOISE_FLOOR_LIMIT, "%.1f dBFS, DC %.4f", result.level, result.mean);
      toneEnabled = true;
      wait = SETTLE;
      break;

    case 2:
      captureIndex = 0;
      break;

    case 3: {
      result = analyze();
      reference = result.level;
      float asymmetry = fabsf((result.maximum - result.mean) + (result.minimum - result.mean)) / (result.maximum - result.minimum + 1e-9f);
      check("tone level", result.level > TONE_LEVEL_MINIMUM, "%.1f dBFS", result.level);
      check("tone THD+N", result.thdn < THDN_LIMIT, "%.1f dB", result.thdn);
      check("tone symmetry", asymmetry < SYMMETRY_LIMIT, "%.4f to %.4f about %.4f", result.minimum, result.maximum, result.mean);

      // Timing

      startFrames = frameCount;
      startTime = micros();
      wait = CONTROL_RATE * 3;
      break;
    }

    case 4: {
      float rate = (float) (frameCount - startFrames) * 1e6f / (float) (micros() - startTime);
      check("sample rate", fabsf(rate / SAMPLE_RATE - 1.0f) < SAMPLE_RATE_LIMIT, "%.1f Hz", rate);
      toneEnabled = false;
      wait = SETTLE;
      break;
    }

    case 5:
      // Start the tone from silence and count the frames until it comes back
      burstActive = false;
      burstRequested = true;
      wait = SETTLE;
      break;

    case 6:
      latency[latencyCount++] = burstLatency;
      burstActive = false;
      wait = SETTLE;
      if (latencyCount == 3) {
        check("latency", latency[0] > 0 && latency[1] > 0 && latency[2] > 0 && latency[0] < LATENCY_LIMIT,
          "%ld, %ld and %ld frames, %.2f ms", (long) latency[0], (long) latency[1], (long) latency[2], latency[0] * 1000.0f / SAMPLE_RATE);

        // Hold up the audio code for longer than the buffers can cover
        stallRequested = true;
        wait = CONTROL_RATE;
        step = 5;
      } else if (latencyCount == 6) {
        int32_t limit = latency[0] + (int32_t) _BUFFER_FRAMES;
        check("latency after a stall", latency[3] > 0 && latency[4] > 0 && latency[5] > 0 && latency[3] <= limit && latency[4] <= limit && latency[5] <= limit,
          "%ld, %ld and %ld frames", (long) latency[3], (long) latency[4], (long) latency[5]);
      } else {
        step = 5;
      }
      break;

    // Controls

    case 7:
      toneEnabled = true;
      uchameleon.setLevel(0.5);
      wait = SETTLE;
      break;

    case 8:
      captureIndex = 0;
      break;

    case 9:
      // The level is a gain: half of it is 6 dB down
      result = analyze();
      check("level of 0.5", fabsf((result.level - reference) + 6.02f) < LEVEL_TOLERANCE, "%.1f dB, expected -6.02 dB", result.level - reference);
      uchameleon.setLevel(0.0);
      wait = SETTLE;
      break;

    case 10:
      captureIndex = 0;
      break;

    case 11:
      result = analyze();
      check("level of 0 mutes", result.level - reference < MUTE_LIMIT, "%.1f dB", result.level - reference);
      uchameleon.setLevel(1.0);
      wait = SETTLE;
      break;

    case 12:
      captureIndex = 0;
      break;

    case 13:
      result = analyze();
      check("level restored", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
      uchameleon.setBypass(true);
      wait = SETTLE;
      break;

    case 14:
      captureIndex = 0;
      break;

    case 15:
      // The relay takes the codec out of the path, so the tone no longer comes back
      result = analyze();
      check("bypass", result.level - reference < MUTE_LIMIT, "%.1f dB", result.level - reference);
      uchameleon.setBypass(false);
      wait = SETTLE;
      break;

    case 16:
      captureIndex = 0;
      break;

    case 17: {
      result = analyze();
      check("bypass released", fabsf(result.level - reference) < LEVEL_TOLERANCE, "%.1f dB", result.level - reference);
      toneEnabled = false;

      bool inRange = true;
      float total = 0.0f;
      char values[64];
      int length = 0;
      for (size_t i = 0; i < 6; i++) {
        float value = uchameleon.getPot(i);
        if (value < 0.0f || value > 1.0f) inRange = false;
        total += value;
        length += snprintf(values + length, sizeof(values) - length, i ? " %.3f" : "%.3f", value);
      }
      check("pots", inRange && total > 0.001f, "%s", values);

      Serial.printf("[INFO] buttons %d %d, switches %d %d\n",
        uchameleon.button0.getValue(), uchameleon.button1.getValue(),
        uchameleon.switch0.getValue(), uchameleon.switch1.getValue());
      finish();
      break;
    }
  }
}

void updateAudio(float *l, float *r) {
  float input = *l;
  frameCount = frameCount + 1;

  if (stallRequested) {
    stallRequested = false;
    delay(STALL_TIME);
  }

  uint32_t index = captureIndex;
  if (index < CAPTURE_LENGTH) {
    capture[index] = input;
    captureIndex = index + 1;
  }

  if (burstRequested) {
    burstRequested = false;
    burstActive = true;
    burstFrames = 0;
    burstLatency = -1;
    tonePhase = TONE_CYCLE / 4; // Start at the peak
  }

  float output = 0.0f;
  if (burstActive) {
    if (burstLatency == -1) {
      if (fabsf(input) > DETECT_THRESHOLD) burstLatency = burstFrames;
      else if (++burstFrames > SAMPLE_RATE / 2) burstLatency = -2;
    }
    output = toneTable[tonePhase];
    tonePhase = (tonePhase + 1) % TONE_CYCLE;
  } else if (toneEnabled) {
    output = toneTable[tonePhase];
    tonePhase = (tonePhase + 1) % TONE_CYCLE;
  }

  *l = output;
  *r = output;
}
