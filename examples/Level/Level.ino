// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "uChameleon.h"

#define BUFFER_LENGTH (BUFFER_SIZE / sizeof(float))

float buffer[BUFFER_LENGTH];
size_t buffer_index = 0;

void setup(void) {
  Serial.begin(115200);
  size_t timeout = 0;
  while (!Serial && timeout++ < 500) delay(1);
  Serial.println("uChameleon - Level");

  if (!uchameleon.begin()) {
    Serial.println("Failed to initiate device");
    while (1);
  }

  uchameleon.setMix(1.0);
  uchameleon.setBypass(false);
}

void updateControl(size_t samples) {
  // Calculate mean (used to normalize/decouple data)
  float mean = 0.0;
  for (size_t i = 0; i < BUFFER_LENGTH; i++) {
    mean += buffer[i];
  }
  mean /= BUFFER_LENGTH;

  // Calculate amplitude (root mean square)
  float rms = 0.0;
  float sample;
  for (size_t i = 0; i < BUFFER_LENGTH; i++) {
    sample = buffer[i] - mean;
    rms += sample * sample;
  }
  rms /= BUFFER_LENGTH;
  rms = sqrt(rms);

  // Print over serial for use with serial plotter
  Serial.println(rms);
}

void updateAudio(float *l, float *r) {
  buffer[buffer_index] = *l;
  buffer_index = (buffer_index + 1) % BUFFER_LENGTH;
}
