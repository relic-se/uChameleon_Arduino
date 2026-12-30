// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Reverb, with an optional "shimmer" of an octave above.
//
// Pot 1:        Room size
// Pot 2:        Damping
// Pot 3:        Mix
// Left switch:  Low-pass filter, for a darker sound
// Right switch: Shimmer
// Left button:  Hold for the largest room
// Right button: Bypass
// LEDs:         On while the effect is active

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "dsp/Smooth.h"
#include "effects/PitchShift.h"
#include "effects/Reverb.h"

#define FILTER_FREQ 3000.0f // hz

#define PITCH_SEMITONES 12.0f
#define PITCH_MIX       0.5f

Reverb effect;
PitchShift pitch(2048);
Smooth pitch_level(0.05f, 0.0f);

// The reverb is kept clear of the lowest and the highest frequencies
Filter input_low_pass(FILTER_LOW_PASS, 16000.0f);
Filter input_high_pass(FILTER_HIGH_PASS, 200.0f);

Filter output_filter(FILTER_LOW_PASS, FILTER_FREQ);
bool filtered = false;
bool infinite = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Reverb");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(0.5);

  pitch.setSemitones(PITCH_SEMITONES);
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    infinite = true;
  } else if (uchameleon.button0.isReleased()) {
    infinite = false;
  }

  if (uchameleon.button1.isReleased()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  effect.setRoomSize(infinite ? 1.0f : uchameleon.getPot(0));
  effect.setDamping(uchameleon.getPot(1));
  uchameleon.setMix(uchameleon.getPot(2));

  filtered = !uchameleon.switch0.getValue();
  pitch_level.set(uchameleon.switch1.getValue() ? 0.0f : PITCH_MIX);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : 1.0f);
}

void updateAudio(float *l, float *r) {
  float sample = *l;

  // The shifted signal is added to the input of the reverb
  sample += pitch.process(sample) * pitch_level.process();

  sample = input_high_pass.process(input_low_pass.process(sample));
  sample = effect.process(sample);

  float dark = output_filter.process(sample);
  *l = filtered ? dark : sample;
}
