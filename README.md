# μChameleon Pedal
Arduino guitar effects pedal based around the Raspberry Pi Pico 2 and the TLV320AIC3204

## Dependencies

- [arduino-pico](https://github.com/earlephilhower/arduino-pico) core
- [TLV320AIC3204 Arduino Library](https://github.com/relic-se/Arduino_TLV320AIC3204)

## Configuration

The audio settings (`SAMPLE_RATE`, `BIT_DEPTH`, `CHANNEL_COUNT`, `BUFFER_COUNT`, `BUFFER_SIZE`, `CONTROL_RATE`) and `SINGLE_CORE` are compile-time options. They must be set as compiler flags (for example `-DCHANNEL_COUNT=2`) so that the library and the sketch are built with the same values. A `#define` inside a sketch does not reach the library's own source files.
