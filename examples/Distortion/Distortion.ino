// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Distortion with four characters, a boost and a noise gate.
//
// Pot 1:        Tone
// Pot 2:        Level
// Pot 3:        Drive
// Left switch:  \ Character:
// Right switch: / clip, overdrive, waveshape or lo-fi
// Left button:  Boost
// Right button: Bypass
// LEDs:         Dim while the effect is active, bright with the boost

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "effects/Distortion.h"
#include "effects/Gate.h"

#define INPUT_FILTER 40.0f // hz

#define MIN_FILTER   600.0f   // hz
#define MAX_FILTER   12000.0f // hz

// The boost is applied to the analog gain of the input, ahead of the ADC,
// where it adds less noise than gain which is applied to the samples. The
// input clips 24 dB sooner while it is on.
#define BOOST_GAIN   24.0f // dB

// Noise gate: the noise of the input is amplified by the boost and by the
// distortion, so it is muted while there is no note. The threshold is the
// level of the input in dB relative to full scale. It is raised by the boost,
// which raises the level of the input as well.
#define GATE_THRESHOLD -60.0f // dB
#define GATE_SETTLE    0.05f  // s, the gate is held for after a change of the input gain

const DistortionMode MODES[4] = {
  DISTORTION_CLIP,
  DISTORTION_OVERDRIVE,
  DISTORTION_WAVESHAPE,
  DISTORTION_LOFI,
};

// Removes the DC offset of the input, which would otherwise be amplified by
// the boost and make the distortion clip unevenly
OnePole input_filter(INPUT_FILTER);

// After the input filter, as the level which the gate measures would
// otherwise include the DC offset
Gate gate(GATE_THRESHOLD);

Distortion effect;
Filter tone_filter(FILTER_LOW_PASS, MAX_FILTER);
bool boost = false;
bool boosted = false; // whether the boost is applied to the input gain

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Distortion");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    boost = !boost;
  }

  if (uchameleon.button1.isPressed()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  size_t mode_index = ((size_t) !uchameleon.switch0.getValue() << 1) | (size_t) !uchameleon.switch1.getValue();
  effect.setMode(MODES[mode_index]);

  // Not while bypassed, the input is then not heard through the distortion
  if ((boost && !uchameleon.isBypassed()) != boosted) {
    boosted = !boosted;
    // The level which the gate measures next was partly recorded at the
    // previous gain
    gate.ignore(GATE_SETTLE);
    uchameleon.setInputGain(boosted ? BOOST_GAIN : 0.0f);
    gate.setThreshold(GATE_THRESHOLD + uchameleon.getInputGain());
  }
  effect.setDrive(uchameleon.getPot(2));

  tone_filter.setFrequency(lerpf(MIN_FILTER, MAX_FILTER, uchameleon.getPot(0)));
  uchameleon.setLevel(uchameleon.getPot(1));

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : (boost ? 1.0f : 0.25f));
}

void updateAudio(float *l, float *r) {
  *l = tone_filter.process(effect.process(gate.process(input_filter.highPass(*l))));
}
