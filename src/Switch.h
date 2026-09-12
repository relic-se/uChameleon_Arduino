// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _SWITCH_H
#define _SWITCH_H

#include "Arduino.h"

#define _DEBOUNCE_DELAY 50 // ms

class Switch
{

public:
    Switch(pin_size_t pin);
    void update();
    
    bool getValue();
    bool isPressed();
    bool isReleased();
    bool hasChanged();

private:
    pin_size_t _pin;

    bool _state;
    bool _lastState;
    size_t _timestamp;
    
    bool _pressed;
    bool _released;

};

#endif
