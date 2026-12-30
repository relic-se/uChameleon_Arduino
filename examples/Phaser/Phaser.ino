// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Phaser of 8 to 32 stages.
//
// Pot 1:        Speed
// Pot 2:        Depth
// Pot 3:        Feedback
// Left switch:  \ Number of stages:
// Right switch: / 8, 16, 24 or 32
// Left button:  Tap the speed (twice or more), hold to start again
// Right button: Bypass
// LEDs:         Sweep

#include "uChameleon.h"
#include "dsp/TapTempo.h"
#include "effects/Phaser.h"

#define STAGES_INCREMENT 8

#define MIN_FREQUENCY    200.0f  // hz
#define MAX_FREQUENCY    2000.0f // hz

#define MIN_DEPTH        0.25f

#define MIN_RATE         0.05f // hz
#define MAX_RATE         4.0f  // hz

#define MIN_FEEDBACK     0.5f
#define MAX_FEEDBACK     1.0f

Phaser effect(STAGES_INCREMENT);
TapTempo tap(1.0f / MIN_RATE);

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Phaser");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);

  effect.setFrequency((MIN_FREQUENCY + MAX_FREQUENCY) * 0.5f);
}

void updateControl(size_t samples) {
  float pot = uchameleon.getPot(0);

  if (uchameleon.button0.isPressed()) {
    if (tap.tap(millis(), pot)) {
      effect.setRate(1.0f / tap.getInterval());
    }
  } else if (uchameleon.button0.isLongPress()) {
    tap.reset();
  }

  if (uchameleon.button1.isPressed()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  // The tapped speed is kept until the pot is turned
  if (!tap.isActive(pot)) {
    effect.setRate(lerpf(MIN_RATE, MAX_RATE, pot * pot));
  }

  effect.setDepth(lerpf(MIN_DEPTH, 1.0f, uchameleon.getPot(1)) * (MAX_FREQUENCY - MIN_FREQUENCY) * 0.5f);
  effect.setFeedback(lerpf(MIN_FEEDBACK, MAX_FEEDBACK, uchameleon.getPot(2)));

  // The left switch is the high bit
  size_t index = ((size_t) !uchameleon.switch0.getValue() << 1) | (size_t) !uchameleon.switch1.getValue();
  effect.setStages((index + 1) * STAGES_INCREMENT);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : effect.lfo.get() * 0.5f + 0.5f);
}

void updateAudio(float *l, float *r) {
  *l = effect.process(*l);
}
