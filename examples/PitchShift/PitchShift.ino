// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Pitch shifter, of up to an octave (or two) up or down.
//
// Pot 1:        Mix
// Pot 2:        Level
// Pot 3:        Pitch, with no shift at the centre
// Left switch:  Whole semitones only
// Right switch: Double the range to two octaves
// Left button:  Hold for the effect
// Right button: Bypass
// LEDs:         On while the effect is active

#include "uChameleon.h"
#include "effects/PitchShift.h"

#define RANGE 12.0f // semitones to each side

PitchShift effect(2048);
bool toggle = false, momentary = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Pitch Shift");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(0.5);
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    momentary = true;
  } else if (uchameleon.button0.isReleased()) {
    momentary = false;
  }

  if (uchameleon.button1.isPressed()) {
    toggle = !toggle;
  }

  uchameleon.setBypass(!momentary && !toggle);
  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : 1.0f);

  uchameleon.setMix(uchameleon.getPot(0));
  uchameleon.setLevel(uchameleon.getPot(1));

  float semitones = (uchameleon.getPot(2) * 2.0f - 1.0f) * RANGE;
  if (!uchameleon.switch0.getValue()) {
    semitones = roundf(semitones);
  }
  if (!uchameleon.switch1.getValue()) {
    semitones *= 2.0f;
  }
  effect.setSemitones(semitones);
}

void updateAudio(float *l, float *r) {
  *l = effect.process(*l);
}
