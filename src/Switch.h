// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _SWITCH_H
#define _SWITCH_H

#include "Arduino.h"

#define _DEBOUNCE_DELAY 50 // ms
#define _LONG_PRESS_DELAY 500 // ms

class Switch
{

public:
    Switch(pin_size_t pin);
    void update();
    
    bool getValue();
    bool isPressed();
    bool isReleased();
    bool isLongPress();
    bool hasChanged();

private:
    pin_size_t _pin;

    bool _state;
    uint32_t _timestamp;

    bool _pressed = false;
    bool _released = false;
    bool _long_press = false;
    bool _long_press_done = false;

};

#endif
