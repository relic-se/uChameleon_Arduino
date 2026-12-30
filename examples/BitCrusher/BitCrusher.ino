// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Bit crusher: reduces the resolution and the sample rate.
//
// Pot 1:        Mix
// Pot 2:        Resolution, from 16 bits down to 2
// Pot 3:        Sample rate, from 48 kHz down to 500 Hz
// Left switch:  Low-pass filter, to take the edge off
// Left button:  Hold to halve the sample rate
// Right button: Bypass
// LEDs:         On while the effect is active

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "effects/BitCrusher.h"

#define MAX_BITS    16.0f
#define MIN_BITS    2.0f

#define MAX_RATE    ((float) SAMPLE_RATE) // hz
#define MIN_RATE    500.0f                // hz

#define FILTER_FREQ 4000.0f // hz

BitCrusher effect(MAX_BITS, MAX_RATE);
Filter filter(FILTER_LOW_PASS, FILTER_FREQ);
bool filtered = false;
bool mod = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Bit Crusher");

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

  uchameleon.setMix(uchameleon.getPot(0));
  effect.setBits(lerpf(MAX_BITS, MIN_BITS, uchameleon.getPot(1)));

  // The rate falls by the same ratio over each part of the turn
  float rate = MAX_RATE * powf(MIN_RATE / MAX_RATE, uchameleon.getPot(2));
  effect.setRate(mod ? rate * 0.5f : rate);

  filtered = !uchameleon.switch0.getValue();

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : 1.0f);
}

void updateAudio(float *l, float *r) {
  float sample = effect.process(*l);
  float dark = filter.process(sample);
  *l = filtered ? dark : sample;
}
