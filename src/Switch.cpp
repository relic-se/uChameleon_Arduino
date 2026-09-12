// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#include "Switch.h"

Switch::Switch(pin_size_t pin) :
    _pin(pin)
{
    pinMode(_pin, INPUT_PULLUP);

    _state = _lastState = digitalRead(_pin);
    _timestamp = millis();
};

void Switch::update()
{
    _released = _pressed = false;

    bool state = digitalRead(_pin);
    if (state != _lastState) {
        _timestamp = millis();
    }

    if (state != _state && millis() - _timestamp > _DEBOUNCE_DELAY) {
        _state = state;
        if (state) {
            _released = true;
        } else {
            _pressed = true;
        }
    }

    _lastState = state;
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
