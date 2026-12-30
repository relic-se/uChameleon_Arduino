// SPDX-FileCopyrightText: Copyright (c) 2026 Cooper Dalrymple
//
// SPDX-License-Identifier: GPLv3

#ifndef _UCHAMELEON_CONFIG_H
#define _UCHAMELEON_CONFIG_H

// Audio Configuration
//
// These are compile-time options. They must be set as compiler flags (for
// example -DCHANNEL_COUNT=2) so that the library and the sketch are built with
// the same values.
//
// This header does not depend on Arduino, so that the audio processing in
// dsp/ and effects/ can also be built and tested on a computer.

#ifndef SAMPLE_RATE
#define SAMPLE_RATE 48000
#endif

#ifndef BIT_DEPTH
#define BIT_DEPTH 32
#endif

#ifndef CHANNEL_COUNT
#define CHANNEL_COUNT 1
#endif

#ifndef BUFFER_COUNT
#define BUFFER_COUNT 6
#endif

// Size of each I2S buffer in bytes. With 32-bit samples a frame is two words,
// so 128 bytes is 16 frames (0.33 ms at 48 kHz). The round trip from input to
// output takes about 2 ms with 128 bytes and 4.8 ms with 512 bytes.
//
// On a single core the control update runs between buffers and holds up the
// audio while it does, so the buffers are larger to cover it.
#ifndef BUFFER_SIZE
#ifdef SINGLE_CORE
#define BUFFER_SIZE 256
#else
#define BUFFER_SIZE 128
#endif
#endif

#ifndef CONTROL_RATE
#define CONTROL_RATE 32 // hz
#endif

// Analog gain of the input in dB, from 0.0 to 47.5 in steps of 0.5. An
// instrument is well below the level of the codec, and gain applied ahead of
// the ADC keeps it above the noise. setInputGain() adds to this.
#ifndef INPUT_GAIN
#define INPUT_GAIN 8.0
#endif

// Gain of the line output in dB, from -6 to 29. It makes up for the level
// which the output loses into an amplifier.
#ifndef OUTPUT_GAIN
#define OUTPUT_GAIN 3
#endif

#endif
