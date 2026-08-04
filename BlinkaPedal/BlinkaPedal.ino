// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "Arduino.h"
#include <TLV320AIC3204.h>
#include <I2S.h>

#include "config.h"

void setup(void) {
  // Open Serial
  Serial.begin(9600);

  if (!TLV320AIC3204.begin()) {
    Serial.println("Failed to initialize");
    while (1) { };
  }
}

void loop(void) {
  
}
