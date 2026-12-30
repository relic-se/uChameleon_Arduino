// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Noise gate: silences the hum and hiss between notes.
//
// Pot 1:        Threshold
// Pot 2:        Attack
// Pot 3:        Decay
// Right button: Bypass
// LEDs:         Bright while the gate is open, dim while it is closed

#include "uChameleon.h"
#include "effects/Gate.h"

#define MIN_THRESHOLD -80.0f // dB
#define MAX_THRESHOLD -20.0f // dB

#define MIN_ATTACK    0.002f // s
#define MAX_ATTACK    0.1f   // s

#define MIN_DECAY     0.05f // s
#define MAX_DECAY     0.5f  // s

Gate gate;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Noise Gate");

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

  gate.setThreshold(lerpf(MIN_THRESHOLD, MAX_THRESHOLD, uchameleon.getPot(0)));
  gate.setAttack(lerpf(MIN_ATTACK, MAX_ATTACK, uchameleon.getPot(1)));
  gate.setRelease(lerpf(MIN_DECAY, MAX_DECAY, uchameleon.getPot(2)));

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : 0.1f + 0.9f * gate.getGain());
}

void updateAudio(float *l, float *r) {
  *l = gate.process(*l);
}
