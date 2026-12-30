// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Chorus of two or four voices.
//
// Pot 1:        Mix
// Pot 2:        Speed
// Pot 3:        Delay time, a longer time is also a deeper sweep
// Left switch:  Low-pass filter, for a darker sound
// Right switch: Four voices instead of two
// Left button:  Hold to double the speed
// Right button: Bypass
// LEDs:         Sweep

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "effects/Chorus.h"

#define MIN_DELAY   0.004f // s
#define MAX_DELAY   0.04f  // s
#define DEPTH       0.5f   // share of the delay time

#define MIN_SPEED   0.05f // hz
#define MAX_SPEED   4.0f  // hz

#define MIN_VOICES  2
#define MAX_VOICES  4

#define FILTER_FREQ 4000.0f // hz

Chorus effect(MAX_DELAY * (1.0f + DEPTH));
Filter filter(FILTER_LOW_PASS, FILTER_FREQ);
bool filtered = false;
bool mod = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Chorus");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(0.5);

  effect.setDepth(DEPTH);
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    mod = true;
  } else if (uchameleon.button0.isReleased()) {
    mod = false;
  }

  if (uchameleon.button1.isReleased()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  uchameleon.setMix(uchameleon.getPot(0));
  effect.setRate(lerpf(MIN_SPEED, MAX_SPEED, uchameleon.getPot(1)) * (mod ? 2.0f : 1.0f));
  effect.setTime(lerpf(MIN_DELAY, MAX_DELAY, uchameleon.getPot(2)));

  filtered = !uchameleon.switch0.getValue();
  effect.setVoices(uchameleon.switch1.getValue() ? MIN_VOICES : MAX_VOICES);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : (effect.lfo.get() * uchameleon.getPot(2) + 1.0f) * 0.5f);
}

void updateAudio(float *l, float *r) {
  float sample = effect.process(*l);
  // The filter is kept running while it is not in use, so that it does not
  // click when it is switched in
  float dark = filter.process(sample);
  *l = filtered ? dark : sample;
}
