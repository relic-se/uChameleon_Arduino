// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Fuzz: a great deal of gain into a hard clip, with an optional octave above.
//
// This example has its processing written out in updateAudio(), as a start
// for an effect of your own.
//
// Pot 1:        Tone
// Pot 2:        Level
// Pot 3:        Fuzz
// Left switch:  Octave up
// Right switch: Gated, quiet notes cut out and die away abruptly
// Right button: Bypass
// LEDs:         On while the effect is active

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "dsp/Oversampler.h"
#include "dsp/Smooth.h"

#define INPUT_FILTER 40.0f // hz

#define MIN_FILTER   800.0f  // hz
#define MAX_FILTER   8000.0f // hz

#define MIN_GAIN     20.0f // dB
#define MAX_GAIN     60.0f // dB

#define GATE_BIAS    0.4f // share of the clipping level
#define OUTPUT_LEVEL 0.5f

// The fuzz is run at four times the sample rate, to keep its harmonics from
// folding back into the audible range
#define OVERSAMPLING 4

Oversampler oversampler(OVERSAMPLING);

OnePole input_filter(INPUT_FILTER);
// This filter runs at the higher sample rate, where its frequency is higher
// by the same factor
OnePole octave_filter(INPUT_FILTER / OVERSAMPLING);
Filter tone_filter(FILTER_LOW_PASS, MAX_FILTER);

Smooth gain(0.02f, 1.0f);
Smooth octave(0.02f, 0.0f);
Smooth bias(0.02f, 0.0f);

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Fuzz");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
}

void updateControl(size_t samples) {
  if (uchameleon.button1.isPressed()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  tone_filter.setFrequency(lerpf(MIN_FILTER, MAX_FILTER, uchameleon.getPot(0)));
  uchameleon.setLevel(uchameleon.getPot(1));
  gain.set(dbToGain(lerpf(MIN_GAIN, MAX_GAIN, uchameleon.getPot(2))));

  octave.set(uchameleon.switch0.getValue() ? 0.0f : 1.0f);
  bias.set(uchameleon.switch1.getValue() ? 0.0f : GATE_BIAS);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : 1.0f);
}

void updateAudio(float *l, float *r) {
  // Remove the DC offset of the input, it would be amplified with the signal
  float input = input_filter.highPass(*l);

  float current_octave = octave.process();
  float current_gain = gain.process();
  float current_bias = bias.process();

  float output = oversampler.process(input, [=](float sample) DSP_LAMBDA {
    // Octave up: with its negative half folded over, the signal repeats twice
    // as often. This leaves it above zero, so it is centred again.
    float folded = octave_filter.highPass(fabsf(sample)) * 2.0f;
    sample += (folded - sample) * current_octave;

    sample *= current_gain;

    // Gate: a dead zone around zero, so that nothing is left of a signal
    // which is quieter than it
    if (sample > current_bias) {
      sample -= current_bias;
    } else if (sample < -current_bias) {
      sample += current_bias;
    } else {
      sample = 0.0f;
    }

    // Hard clip, a little lower on one side for a rougher sound
    return clampf(sample, -0.8f, 1.0f);
  });

  *l = tone_filter.process(output) * OUTPUT_LEVEL;
}
