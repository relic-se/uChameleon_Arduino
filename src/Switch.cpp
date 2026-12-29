// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "Switch.h"

Switch::Switch(pin_size_t pin) :
    _pin(pin)
{
    pinMode(_pin, INPUT_PULLUP);

    _state = digitalRead(_pin);
    _timestamp = millis();
};

void Switch::update()
{
    _released = _pressed = false;

    // Accept a change as soon as it is seen, then ignore further changes
    // until the contacts have had time to settle. update() is only called at
    // the control rate, so waiting for a stable reading first would drop
    // short presses.
    bool state = digitalRead(_pin);
    uint32_t now = millis();
    if (state != _state && now - _timestamp >= _DEBOUNCE_DELAY) {
        _state = state;
        _timestamp = now;
        if (state) {
            _released = true;
        } else {
            _pressed = true;
        }
    }
};

bool Switch::getValue()
{
    return _state;
};

bool Switch::isPressed()
{
    return _pressed;
};

bool Switch::isReleased()
{
    return _released;
};

bool Switch::hasChanged()
{
    return _pressed || _released;
};
