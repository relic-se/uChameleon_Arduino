// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_EFFECTS_GATE_H
#define _UCHAMELEON_EFFECTS_GATE_H

#include "dsp/Envelope.h"
#include "dsp/Util.h"

// Noise gate: silences the signal while its level is below a threshold, to
// remove the hum and hiss between notes.
//
// The gate opens above the threshold and closes once the level has stayed
// below it by the hysteresis for the hold time. The difference between the
// two levels stops the gate from chattering on a note which is dying away.
class Gate
{

public:
    Gate(float threshold = -50.0f) :
        _envelope(0.0005f, 0.02f)
    {
        setThreshold(threshold);
        setAttack(0.002f);
        setRelease(0.1f);
        setHold(0.05f);
    };

    // Level in dB (relative to full scale) above which the gate opens
    void setThreshold(float value)
    {
        _threshold = value;
        update();
    };

    // Distance in dB below the threshold at which the gate closes
    void setHysteresis(float value)
    {
        _hysteresis = value < 0.0f ? 0.0f : value;
        update();
    };

    // Time in seconds for the gate to open
    void setAttack(float value)
    {
        _attack = timeToShare(value);
    };

    // Time in seconds for the gate to close
    void setRelease(float value)
    {
        _release = timeToShare(value);
    };

    // Time in seconds which the gate stays open for after the level has fallen
    void setHold(float value)
    {
        _hold = (size_t) (clampf(value, 0.0f, 10.0f) * DSP_SAMPLE_RATE);
    };

    // Keep the gate as it is for a time in seconds, whatever the level. Use it
    // when the gain ahead of the gate is changed: the signal which arrives
    // next was partly recorded at the previous gain, and would open or close
    // the gate on the noise.
    void ignore(float value)
    {
        _ignore = (size_t) (clampf(value, 0.0f, 10.0f) * DSP_SAMPLE_RATE);
    };

    bool isOpen()
    {
        return _is_open;
    };

    // Gain which is applied to the signal, from 0.0 (closed) to 1.0 (open)
    float getGain()
    {
        return _gain;
    };

    DSP_INLINE float process(float value)
    {
        float level = _envelope.process(value);
        if (_ignore > 0) {
            _ignore = _ignore - 1;
        } else if (level >= _open) {
            _is_open = true;
            _timer = _hold;
        } else if (level < _close && _is_open) {
            if (_timer > 0) _timer--;
            else _is_open = false;
        }

        float target = _is_open ? 1.0f : 0.0f;
        _gain += (_is_open ? _attack : _release) * (target - _gain);
        return value * _gain;
    };

private:
    void update()
    {
        _open = dbToGain(_threshold);
        _close = dbToGain(_threshold - _hysteresis);
    };

    Envelope _envelope;

    float _threshold;
    float _hysteresis = 6.0f;
    float _open, _close;
    float _attack, _release;
    size_t _hold;

    bool _is_open = false;
    size_t _timer = 0;
    volatile size_t _ignore = 0;
    float _gain = 0.0f;

};

#endif
