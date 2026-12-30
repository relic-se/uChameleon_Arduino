# μChameleon Pedal
Arduino guitar effects pedal based around the Raspberry Pi Pico 2 and the TLV320AIC3204

## Dependencies

- [arduino-pico](https://github.com/earlephilhower/arduino-pico) core, with the bidirectional slave mode of its I2S library ([earlephilhower/arduino-pico#3721](https://github.com/earlephilhower/arduino-pico/pull/3721))
- [TLV320AIC3204](https://github.com/relic-se/Arduino_TLV320AIC3204), with master mode ([relic-se/Arduino_TLV320AIC3204#5](https://github.com/relic-se/Arduino_TLV320AIC3204/pull/5))

## Clocking

The codec is the master of the I2S bus. It is given a main clock divided down from the system clock (15 MHz from 150 MHz) and generates the bit clock and word clock at exactly `SAMPLE_RATE` with its PLL. The system clock is left as selected in the **Tools** menu. `begin()` returns false if no division of the system clock suits the sample rate.

## Configuration

The audio settings (`SAMPLE_RATE`, `BIT_DEPTH`, `CHANNEL_COUNT`, `BUFFER_COUNT`, `BUFFER_SIZE`, `CONTROL_RATE`) and `SINGLE_CORE` are compile-time options. They must be set as compiler flags (for example `-DCHANNEL_COUNT=2`) so that the library and the sketch are built with the same values. A `#define` inside a sketch does not reach the library's own source files.

`INPUT_GAIN` (8.0 dB) and `OUTPUT_GAIN` (3 dB) set the analog gain of the input and of the line output, as the settings of the same names do in the CircuitPython firmware. `setInputGain()` adds to `INPUT_GAIN`, and `setOutputGain()` replaces `OUTPUT_GAIN` while the sketch runs.

By default the buffers are 128 bytes (16 frames), or 256 bytes with `SINGLE_CORE`, and the control rate is 32 Hz. Larger buffers add latency and tolerate longer interruptions of the audio processing.

## Board

Select the board which is on the pedal in the **Tools** menu: **Raspberry Pi Pico 2** or **Raspberry Pi Pico 2W**.

The regulator of the Pico saves power at light loads by switching in bursts, at a rate which is heard as a whine of 5 kHz to 7 kHz, even in true bypass. `begin()` holds it in its PWM mode instead. On a Pico 2 W that is done through the wifi chip, which only a sketch built for the Pico 2 W can reach: a sketch built for the Pico 2 still runs on it, but the whine remains.

## Audio processing

`updateAudio(float *l, float *r)` is called for every sample, with the input in the range of -1.0 to 1.0, and the values it leaves behind are the output. `updateControl(size_t samples)` is called at `CONTROL_RATE` to read the controls. By default the audio is processed on the second core and the controls are read on the first.

The library comes with building blocks and effects to use in `updateAudio`. They work on single precision floats, which are calculated by the FPU of the Pico 2. Write constants with the `f` suffix (`0.5f`), a constant without it turns the calculation into double precision, which is much slower.

| Header | Class | |
| --- | --- | --- |
| `dsp/Util.h` | | `clampf`, `lerpf`, `dbToGain`, `semitonesToRatio`, `softClip`, `fastSin`, ... |
| `dsp/LFO.h` | `LFO` | Low frequency oscillator with five waveforms |
| `dsp/Filter.h` | `Filter`, `OnePole` | Low-pass, high-pass, band-pass and notch filters, and the peak and shelf bands of an equalizer |
| `dsp/DelayLine.h` | `DelayLine` | Delay with interpolation |
| `dsp/Oversampler.h` | `Oversampler` | Runs distortion at two or four times the sample rate, to keep it from aliasing |
| `dsp/Smooth.h` | `Smooth` | Glides a setting to its target, to keep the steps of the control rate out of the audio |
| `dsp/Envelope.h` | `Envelope` | Envelope follower |
| `dsp/TapTempo.h` | `TapTempo` | Tempo from presses of a button |
| `effects/BitCrusher.h` | `BitCrusher` | Reduction of resolution and sample rate |
| `effects/Chorus.h` | `Chorus` | Chorus of up to four voices |
| `effects/Distortion.h` | `Distortion` | Clip, overdrive, waveshape and lo-fi, oversampled |
| `effects/Echo.h` | `Echo` | Tape-style echo with filter and wobble |
| `effects/Flanger.h` | `Flanger` | Flanger |
| `effects/Gate.h` | `Gate` | Noise gate |
| `effects/MultiTapDelay.h` | `MultiTapDelay` | Echoes in a rhythm |
| `effects/Phaser.h` | `Phaser` | Phaser of up to 32 stages |
| `effects/PitchShift.h` | `PitchShift` | Pitch shifter |
| `effects/Reverb.h` | `Reverb` | Reverb (Freeverb) |

Each effect has a `process()` method which takes a sample and returns one:

```cpp
#include "uChameleon.h"
#include "effects/Echo.h"

Echo effect(1.0f); // up to one second

void updateControl(size_t samples) {
  uchameleon.setMix(uchameleon.getPot(0));
  effect.setFeedback(uchameleon.getPot(1));
  effect.setTime(uchameleon.getPot(2));
}

void updateAudio(float *l, float *r) {
  *l = effect.process(*l);
}
```

The dry signal is mixed in by the codec (`setMix`), without passing through the microcontroller. The effects which add to the dry signal (echo, chorus, reverb, ...) therefore return the effect alone. The flanger and the phaser depend on the sum with the input and make it themselves, they are used with a mix of 1.0.

The effects process one channel. With `CHANNEL_COUNT=2`, use a second object for the right channel.

### Keeping the audio steady

`updateAudio` and the loop which calls it run from RAM, and the classes above build the code which runs for every sample into it. Code which the audio core runs from flash is held up when the other core runs or reads a lot of flash (formatting a float for `Serial.printf` is enough), which is heard as a click and adds a buffer of latency. A function of your own which `updateAudio` calls for every sample stays out of that with `__not_in_flash_func`:

```cpp
float __not_in_flash_func(shape)(float sample) {
  return sample * sample * sample;
}
```

## Examples

The effects in `examples/` follow the programs of [uChameleon_CircuitPython](https://github.com/relic-se/uChameleon_CircuitPython) in their controls. The controls of each are listed at the top of its sketch. The pedal starts in bypass, the right button switches the effect in.

| Example | |
| --- | --- |
| `BitCrusher` | Reduction of resolution and sample rate |
| `Chorus` | Chorus of two or four voices |
| `Distortion` | Clip, overdrive, waveshape and lo-fi, with boost and noise gate |
| `Echo` | Tape-style echo with tap tempo and hold |
| `EQ` | Equalizer of three bands with low cut, high cut and boost |
| `Filter` | Resonant band-pass filter (wah), swept by hand or by an LFO |
| `Flanger` | Flanger |
| `Fuzz` | Fuzz with octave and gate, written out in the sketch as a start for an effect of your own |
| `MultiTapDelay` | Echoes in a rhythm, with tap tempo |
| `NoiseGate` | Noise gate |
| `Phaser` | Phaser of 8 to 32 stages with tap tempo |
| `PitchShift` | Pitch shifter of up to two octaves |
| `Reverb` | Reverb with shimmer |
| `Stutter` | Rhythmic cuts in a pattern of 16 steps |
| `Tremolo` | Tremolo with five waveforms |
| `Vibrato` | Vibrato with five waveforms |
| `Level`, `Loopback` | Tests of the hardware |

## Tests

- `extras/test/dsp` tests the audio processing on a computer, with test signals. The commands to build it are at the top of `test.cpp`.
- `extras/test/HIL` tests the library on the pedal, with its output patched to its input.
- `extras/test/HIL_Effects` tests the effects on the pedal in the same way: what each does to a tone, how long it takes to process a sample and whether the memory for the longest delays is there.
