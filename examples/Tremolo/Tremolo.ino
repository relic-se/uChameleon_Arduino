// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Tremolo: the level is swept by an LFO.
//
// Pot 1:        Speed
// Pot 2:        Waveform (triangle, sine, ramp up, ramp down, square)
// Pot 3:        Depth
// Left switch:  \ Change of speed while the left button is held:
// Right switch: / double, half, four times or a quarter
// Left button:  Hold to change the speed
// Right button: Bypass
// LEDs:         Level

#include "uChameleon.h"
#include "dsp/LFO.h"
#include "dsp/Smooth.h"

#define MIN_SPEED 0.1f  // hz
#define MAX_SPEED 20.0f // hz

// Multiple of the speed which is added while the left button is held
const float SPEED_MOD[4] = { 1.0f, -0.5f, 3.0f, -0.75f };

LFO lfo(MIN_SPEED, LFO_TRIANGLE);
Smooth gain(0.002f, 1.0f); // rounds off the steps of the ramp and the square
float depth = 0.0f;
bool mod = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Tremolo");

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
  float speed = lerpf(MIN_SPEED, MAX_SPEED, uchameleon.getPot(0));
  lfo.setRate(speed * (1.0f + SPEED_MOD[mod_index] * mod));
  lfo.setWaveform((size_t) roundf(uchameleon.getPot(1) * (LFO_WAVEFORMS - 1)));
  depth = uchameleon.getPot(2);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : gain.get());
}

void updateAudio(float *l, float *r) {
  // The LFO takes the level from full down to 1.0 - depth
  gain.set(1.0f - depth * (0.5f - 0.5f * lfo.process()));
  *l *= gain.process();
}
