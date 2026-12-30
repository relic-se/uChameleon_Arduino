// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Multi-tap delay: echoes in a rhythm.
//
// Pot 1:        Mix
// Pot 2:        Decay
// Pot 3:        Delay time, the length of the pattern
// Left switch:  \ Pattern:
// Right switch: / quarter notes, dotted, eighth notes or syncopated
// Left button:  Tap the delay time (twice or more)
// Right button: Bypass
// LEDs:         Blink with the delay time
//
// The delay uses 192 kB of memory for one second.

#include "uChameleon.h"
#include "dsp/TapTempo.h"
#include "effects/MultiTapDelay.h"

#define MIN_TIME 0.1f // s
#define MAX_TIME 1.0f // s

typedef struct {
  size_t count;
  Tap taps[MULTITAP_MAX_TAPS]; // position and level of each echo
} TapPattern;

#define PATTERN_COUNT 4
const TapPattern PATTERNS[PATTERN_COUNT] = {
  // Quarter notes
  { 4, { { 0.25f, 1.0f }, { 0.5f, 0.8f }, { 0.75f, 0.65f }, { 1.0f, 0.5f } } },
  // Dotted
  { 3, { { 0.375f, 1.0f }, { 0.75f, 0.8f }, { 1.0f, 0.6f } } },
  // Eighth notes
  { 8, {
    { 0.125f, 1.0f }, { 0.25f, 0.9f }, { 0.375f, 0.8f }, { 0.5f, 0.7f },
    { 0.625f, 0.6f }, { 0.75f, 0.5f }, { 0.875f, 0.4f }, { 1.0f, 0.3f },
  } },
  // Syncopated
  { 5, { { 0.25f, 1.0f }, { 0.375f, 0.7f }, { 0.625f, 0.9f }, { 0.75f, 0.6f }, { 1.0f, 0.8f } } },
};

MultiTapDelay effect(MAX_TIME);
TapTempo tap(MAX_TIME);
size_t pattern = PATTERN_COUNT; // none yet

uint32_t led_timestamp = 0;
bool led_state = true;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Multi-Tap Delay");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(0.5);
}

void updateControl(size_t samples) {
  uint32_t now = millis();
  float pot = uchameleon.getPot(2);

  if (uchameleon.button0.isPressed()) {
    if (tap.tap(now, pot)) {
      effect.setTime(tap.getInterval());
    }
  }

  if (uchameleon.button1.isReleased()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  uchameleon.setMix(uchameleon.getPot(0));
  effect.setFeedback(uchameleon.getPot(1));

  // The tapped time is kept until the pot is turned
  if (!tap.isActive(pot)) {
    effect.setTime(lerpf(MIN_TIME, MAX_TIME, pot));
  }

  size_t index = (size_t) !uchameleon.switch0.getValue() | ((size_t) !uchameleon.switch1.getValue() << 1);
  if (index != pattern) {
    pattern = index;
    effect.setTaps(PATTERNS[pattern].count, PATTERNS[pattern].taps);
  }

  if (now - led_timestamp >= (uint32_t) (effect.getTime() * 500.0f)) {
    led_timestamp = now;
    led_state = !led_state;
  }
  uchameleon.setLeds(led_state && !uchameleon.isBypassed() ? 1.0f : 0.0f);
}

void updateAudio(float *l, float *r) {
  *l = effect.process(*l);
}
