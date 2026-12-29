// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "uChameleon.h"

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Loopback");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
}

void updateControl(size_t samples) {
  // Control updates go here

  if (uchameleon.button0.isReleased()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  if (uchameleon.switch0.hasChanged()) {
    if (uchameleon.switch0.getValue()) {
      uchameleon.codec.disableADCLoopback();
    } else {
      uchameleon.codec.enableADCLoopback();
    }
  }
}

void updateAudio(float *l, float *r) {
  // Audio processing goes here
}
