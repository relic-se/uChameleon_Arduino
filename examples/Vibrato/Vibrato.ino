// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Vibrato: the pitch is swept up and down by an LFO.
//
// Pot 1:        Speed
// Pot 2:        Waveform (triangle, sine, ramp up, ramp down, square)
// Pot 3:        Depth
// Left switch:  \\ Change of speed while the left button is held:
// Right switch: / double, half, four times or a quarter
// Left button:  Hold to change the speed
// Right button: Bypass
// LEDs:         Pitch

#include "uChameleon.h"
#include "dsp/LFO.h"
#include "effects/PitchShift.h"

#define MAX_DEPTH 1.0f // semitones to each side
#define MIN_RATE  0.1f // hz
#define MAX_RATE  8.0f // hz

// Multiple of the speed which is added while the left button is held
const float SPEED_MOD[4] = { 1.0f, -0.5f, 3.0f, -0.75f };

// A short window, for a short delay. The shift is too small to need more.
PitchShift effect(1024);
LFO lfo(MIN_RATE, LFO_TRIANGLE);
float depth = 0.0f; // semitones
bool mod = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Vibrato");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    mod = true;
  } else if (uchameleon.button0.isReleased()) {
    mod = false;
  }

  if (uchameleon.button1.isPressed()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  size_t mod_index = (size_t) !uchameleon.switch0.getValue() | ((size_t) !uchameleon.switch1.getValue() << 1);
  float pot = uchameleon.getPot(0);
  lfo.setRate(lerpf(MIN_RATE, MAX_RATE, pot * pot) * (1.0f + SPEED_MOD[mod_index] * mod));
  lfo.setWaveform((size_t) roundf(uchameleon.getPot(1) * (LFO_WAVEFORMS - 1)));
  depth = uchameleon.getPot(2) * MAX_DEPTH;

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : lfo.get() * 0.5f + 0.5f);
}

void updateAudio(float *l, float *r) {
  effect.setSemitones(lfo.process() * depth);
  *l = effect.process(*l);
}
