# μChameleon Pedal
Arduino guitar effects pedal based around the Raspberry Pi Pico 2 and the TLV320AIC3204

## Dependencies

- [arduino-pico](https://github.com/earlephilhower/arduino-pico) core, with the bidirectional slave mode of its I2S library ([earlephilhower/arduino-pico#3721](https://github.com/earlephilhower/arduino-pico/pull/3721))
- [TLV320AIC3204](https://github.com/relic-se/Arduino_TLV320AIC3204), with master mode ([relic-se/Arduino_TLV320AIC3204#5](https://github.com/relic-se/Arduino_TLV320AIC3204/pull/5))

## Clocking

The codec is the master of the I2S bus. It is given a main clock divided down from the system clock (15 MHz from 150 MHz) and generates the bit clock and word clock at exactly `SAMPLE_RATE` with its PLL. The system clock is left as selected in the **Tools** menu. `begin()` returns false if no division of the system clock suits the sample rate.

## Configuration

The audio settings (`SAMPLE_RATE`, `BIT_DEPTH`, `CHANNEL_COUNT`, `BUFFER_COUNT`, `BUFFER_SIZE`, `CONTROL_RATE`) and `SINGLE_CORE` are compile-time options. They must be set as compiler flags (for example `-DCHANNEL_COUNT=2`) so that the library and the sketch are built with the same values. A `#define` inside a sketch does not reach the library's own source files.

By default the buffers are 128 bytes (16 frames), or 256 bytes with `SINGLE_CORE`, and the control rate is 32 Hz. Larger buffers add latency and tolerate longer interruptions of the audio processing.
