// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

// Equalizer of three bands, with a low cut, a high cut and a clean boost.
//
// Pot 1:        Bass, flat at the centre
// Pot 2:        Mid, flat at the centre
// Pot 3:        Treble, flat at the centre
// Left switch:  Low cut
// Right switch: High cut
// Left button:  Boost
// Right button: Bypass
// LEDs:         Dim while the effect is active, bright with the boost

#include "uChameleon.h"
#include "dsp/Filter.h"
#include "dsp/Smooth.h"

#define MAX_GAIN    12.0f // dB of cut or boost of each band

#define BASS_FREQ   120.0f  // hz, corner of the low shelf
#define MID_FREQ    800.0f  // hz, centre of the peak
#define MID_Q       0.9f
#define TREBLE_FREQ 3200.0f // hz, corner of the high shelf

#define LOW_CUT     100.0f  // hz
#define HIGH_CUT    5000.0f // hz

#define BOOST_GAIN  6.0f // dB

Filter bass(FILTER_LOW_SHELF, BASS_FREQ);
Filter mid(FILTER_PEAK, MID_FREQ, MID_Q);
Filter treble(FILTER_HIGH_SHELF, TREBLE_FREQ);

Filter low_cut(FILTER_HIGH_PASS, LOW_CUT);
Filter high_cut(FILTER_LOW_PASS, HIGH_CUT);
bool low_cut_enabled = false, high_cut_enabled = false;

Smooth gain(0.02f, 1.0f);
bool boost = false;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - EQ");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
}

// The centre of a pot is flat, the ends cut or boost by MAX_GAIN
float potToGain(float value) {
  return (value * 2.0f - 1.0f) * MAX_GAIN;
}

void updateControl(size_t samples) {
  if (uchameleon.button0.isPressed()) {
    boost = !boost;
  }

  if (uchameleon.button1.isPressed()) {
    uchameleon.setBypass(!uchameleon.isBypassed());
  }

  bass.setGain(potToGain(uchameleon.getPot(0)));
  mid.setGain(potToGain(uchameleon.getPot(1)));
  treble.setGain(potToGain(uchameleon.getPot(2)));

  low_cut_enabled = !uchameleon.switch0.getValue();
  high_cut_enabled = !uchameleon.switch1.getValue();

  gain.set(boost ? dbToGain(BOOST_GAIN) : 1.0f);

  uchameleon.setLeds(uchameleon.isBypassed() ? 0.0f : (boost ? 1.0f : 0.25f));
}

void updateAudio(float *l, float *r) {
  float sample = treble.process(mid.process(bass.process(*l)));

  // The cut filters are kept running while they are not in use, so that they
  // do not click when they are switched in
  float cut = low_cut.process(sample);
  if (low_cut_enabled) sample = cut;
  cut = high_cut.process(sample);
  if (high_cut_enabled) sample = cut;

  // The boost only limits peaks which would go above full scale
  *l = softClip(sample * gain.process());
}
