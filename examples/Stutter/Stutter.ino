// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Stutter: the signal is cut in and out in a rhythmic pattern of 16 steps.
//
// Pot 1:        Speed (patterns per second)
// Pot 2:        Pattern
// Pot 3:        Depth
// Left switch:  \ Change of speed while the left button is held:
// Right switch: / double, half, four times or a quarter
// Left button:  Hold to change the speed
// Right button: Bypass
// LEDs:         Level

#include "uChameleon.h"
#include "dsp/LFO.h"
#include "dsp/Smooth.h"

#define MIN_SPEED 0.5f // hz
#define MAX_SPEED 8.0f // hz

// Multiple of the speed which is added while the left button is held
const float SPEED_MOD[4] = { 1.0f, -0.5f, 3.0f, -0.75f };

// Each bit is a step, from the highest bit to the lowest
#define PATTERN_LENGTH 16
#define PATTERN_COUNT  8
const uint16_t PATTERNS[PATTERN_COUNT] = {
  0b1100110011001100,
  0b1010101010101010,
  0b1010001010100000,
  0b1001010110010010,
  0b1110111011101110,
  0b1000001010000010,
  0b1000010010000100,
  0b1111111011101110,
};

LFO lfo(MIN_SPEED, LFO_RAMP_UP); // only its phase is used, as the position in the pattern
Smooth gain(0.002f, 1.0f); // takes the click out of the steps
uint16_t pattern = PATTERNS[0];
float depth = 0.0f;
bool mod = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Stutter");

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
  pattern = PATTERNS[(size_t) roundf(uchameleon.getPot(1) * (PATTERN_COUNT - 1))];
  depth = uchameleon.getPot(2);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : gain.get());
}

void updateAudio(float *l, float *r) {
  lfo.process();
  size_t step = (size_t) (lfo.getPhase() * PATTERN_LENGTH);
  bool state = pattern & (1 << (PATTERN_LENGTH - 1 - step));

  gain.set(state ? 1.0f : 1.0f - depth);
  *l *= gain.process();
}
