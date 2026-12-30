// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Echo, in the manner of a tape delay.
//
// Pot 1:        Mix
// Pot 2:        Decay
// Pot 3:        Delay time
// Left switch:  Low-pass filter, each echo is darker than the one before
// Right switch: Wobble of the tape speed
// Left button:  Tap the delay time (twice or more), hold to keep the echoes
//               going for as long as it is held
// Right button: Bypass
// LEDs:         Blink with the delay time
//
// The echo uses 211 kB of memory for one second of delay.

#include "uChameleon.h"
#include "dsp/TapTempo.h"
#include "effects/Echo.h"

#define MAX_DELAY   1.0f              // s
#define MIN_DELAY   (MAX_DELAY / 8.0f) // s

#define LFO_SPEED   0.5f  // hz
#define LFO_SCALE   0.05f // share of the delay time

#define FILTER_FREQ 2000.0f // hz

Echo effect(MAX_DELAY);
TapTempo tap(MAX_DELAY);
bool infinite = false;

uint32_t led_timestamp = 0;
bool led_state = true;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Echo");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(0.5);

  effect.lfo.setRate(LFO_SPEED);
}

void updateControl(size_t samples) {
  uint32_t now = millis();
  float pot = uchameleon.getPot(2);

  if (uchameleon.button0.isPressed()) {
    if (tap.tap(now, pot)) {
      effect.setTime(tap.getInterval());
    }
  } else if (uchameleon.button0.isLongPress()) {
    tap.reset();
    infinite = true;
  } else if (uchameleon.button0.isReleased()) {
    infinite = false;
  }

  if (uchameleon.button1.isReleased()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  uchameleon.setMix(uchameleon.getPot(0));
  effect.setFeedback(infinite ? 1.0f : uchameleon.getPot(1));

  // The tapped time is kept until the pot is turned
  if (!tap.isActive(pot)) {
    effect.setTime(lerpf(MIN_DELAY, MAX_DELAY, pot));
  }

  effect.setFilter(uchameleon.switch0.getValue() ? 0.0f : FILTER_FREQ);
  effect.setModulation(uchameleon.switch1.getValue() ? 0.0f : LFO_SCALE);

  if (now - led_timestamp >= (uint32_t) (effect.getTime() * 1000.0f)) {
    led_timestamp = now;
    led_state = !led_state;
  }
  uchameleon.setLeds(led_state && !uchameleon.isBypassed() ? 1.0f : 0.0f);
}

void updateAudio(float *l, float *r) {
  *l = effect.process(*l);
}
