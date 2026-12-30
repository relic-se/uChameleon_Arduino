// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Flanger
//
// Pot 1:        Delay time
// Pot 2:        Depth
// Pot 3:        Speed
// Left switch:  More feedback
// Right switch: Invert, for a thinner sound
// Left button:  Hold for full feedback
// Right button: Bypass
// LEDs:         Sweep

#include "uChameleon.h"
#include "effects/Flanger.h"

#define MIN_DELAY    0.0005f // s
#define MAX_DELAY    0.004f  // s
#define SWEEP        0.004f  // s, furthest sweep above the delay time

#define MIN_RATE     0.5f // hz
#define MAX_RATE     4.0f // hz

#define MIN_FEEDBACK 0.25f
#define MAX_FEEDBACK 0.75f

Flanger effect(MAX_DELAY + SWEEP);
bool infinite = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Flanger");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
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

  float depth = uchameleon.getPot(1);
  effect.setDelay(lerpf(MIN_DELAY, MAX_DELAY, uchameleon.getPot(0)));
  effect.setDepth(depth);
  effect.setRate(lerpf(MIN_RATE, MAX_RATE, uchameleon.getPot(2)));

  effect.setFeedback(infinite ? 1.0f : (uchameleon.switch0.getValue() ? MIN_FEEDBACK : MAX_FEEDBACK));
  effect.setInvert(!uchameleon.switch1.getValue());

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : (effect.lfo.get() * 0.5f + 0.5f) * depth);
}

void updateAudio(float *l, float *r) {
  *l = effect.process(*l);
}
