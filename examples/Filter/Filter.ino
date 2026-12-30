// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Resonant band-pass filter: a wah which is set by hand or swept by an LFO.
//
// Pot 1:        Frequency
// Pot 2:        Resonance
// Pot 3:        Speed of the sweep
// Left switch:  Two filters in a row, for a sharper sound
// Right switch: Sweep
// Left button:  Hold for the sweep (at double speed with two filters)
// Right button: Bypass
// LEDs:         Sweep

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "dsp/LFO.h"
#include "dsp/Smooth.h"

#define MIN_Q      0.7f
#define MAX_Q      8.0f

#define MIN_FILTER 120.0f  // hz
#define MAX_FILTER 4000.0f // hz

#define MIN_SPEED  0.2f // hz
#define MAX_SPEED  8.0f // hz

#define MAX_DEPTH  ((MAX_FILTER - MIN_FILTER) / 4.0f) // hz

#define MIN_GAIN   10.0f // dB
#define MAX_GAIN   20.0f // dB

#define POLES      2

Filter filters[POLES] = {
  Filter(FILTER_BAND_PASS, MIN_FILTER, MIN_Q),
  Filter(FILTER_BAND_PASS, MIN_FILTER, MIN_Q),
};
LFO lfo(MIN_SPEED, LFO_SINE);

// The settings are swept every sample, so they are made to glide
Smooth frequency(0.02f, MIN_FILTER);
Smooth q(0.02f, MIN_Q);
Smooth depth(0.02f, 0.0f);

// A narrow band of the signal is quiet, so it is amplified
Smooth gain(0.02f, 1.0f);

size_t poles = 1;
bool hold = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Filter");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    hold = true;
  } else if (uchameleon.button0.isReleased()) {
    hold = false;
  }

  if (uchameleon.button1.isReleased()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  bool two_poles = !uchameleon.switch0.getValue();
  bool sweep = !uchameleon.switch1.getValue() || hold;

  float resonance = uchameleon.getPot(1);
  float speed = uchameleon.getPot(2);

  frequency.set(lerpf(MIN_FILTER, MAX_FILTER, uchameleon.getPot(0)));
  q.set(lerpf(MIN_Q, MAX_Q, resonance * resonance));
  gain.set(dbToGain(lerpf(MIN_GAIN, MAX_GAIN, resonance)));
  lfo.setRate(lerpf(MIN_SPEED, MAX_SPEED, speed * speed) * (two_poles && hold ? 2.0f : 1.0f));
  depth.set(sweep ? MAX_DEPTH : 0.0f);
  poles = two_poles ? POLES : 1;

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : lfo.get() * 0.5f + 0.5f);
}

void updateAudio(float *l, float *r) {
  float current_frequency = frequency.process() + lfo.process() * depth.process();
  float current_q = q.process();

  // Both filters are kept running, so that the second does not click when it
  // is switched in
  filters[0].set(current_frequency, current_q);
  filters[1].set(current_frequency, current_q);
  float one = filters[0].process(*l);
  float two = filters[1].process(one);

  *l = softClip((poles > 1 ? two : one) * gain.process());
}
