// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_DSP_TAPTEMPO_H
#define _UCHAMELEON_DSP_TAPTEMPO_H

#include "dsp/Util.h"

// Measures a tempo from presses of a button.
//
// The interval is the mean time between the taps of a run, so that it gets
// more accurate with more taps. A tap which comes later than the timeout
// after the one before starts a new run.
//
// A tempo normally shares its setting with a potentiometer. The position of
// the potentiometer is noted with a tap, and the tempo stays in force until
// the potentiometer has been turned away from it.
class TapTempo
{

public:
    // Timeout in seconds
    TapTempo(float timeout = 1.0f, float pot_distance = 0.05f)
    {
        _timeout = (uint32_t) (timeout * 1000.0f);
        _pot_distance = pot_distance;
    };

    // Register a tap at a time in milliseconds (`millis()`), with the current
    // position of the potentiometer. Returns true if there is a new interval.
    bool tap(uint32_t now, float pot = 0.0f)
    {
        if (!_running || now - _last > _timeout) {
            _running = true;
            _start = _last = now;
            _count = 0;
            return false;
        }

        _last = now;
        _count++;
        _interval = (float) (now - _start) / (1000.0f * (float) _count);
        _locked = true;
        _pot = pot;
        return true;
    };

    // Start a new run with the next tap
    void reset()
    {
        _running = false;
    };

    // Whether the tempo is still in force, given the current position of the
    // potentiometer
    bool isActive(float pot)
    {
        if (_locked && fabsf(pot - _pot) >= _pot_distance) _locked = false;
        return _locked;
    };

    // Time between the taps in seconds
    float getInterval()
    {
        return _interval;
    };

private:
    uint32_t _timeout;
    float _pot_distance;

    bool _running = false;
    uint32_t _start = 0, _last = 0;
    size_t _count = 0;
    float _interval = 0.0f;

    bool _locked = false;
    float _pot = 0.0f;

};

#endif
