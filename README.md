# Mini AQM firmware

The first milestone targets the prototype's STM32F411RET6. The board layer uses I²C2 at 100 kHz (PB10 SCL and PB9 SDA), PD2 for the CO₂ rail, and USART6 (PC6 TX and PC7 RX). The clock and pin mapping come from the sibling prototype. This build initializes the peripherals needed for the SCD4x milestone.

## Build

Put GNU Make and the Arm GNU toolchain on PATH, then run `make` from this directory. The STM32CubeIDE Windows installation includes both under its `plugins` directory. The build produces ELF, HEX, and BIN files in `build/`. Use the ELF or HEX for programming with ST-LINK.

## Serial reporting

Use the existing USART6 console at **115200 baud, 8N1**. Both modules submit complete CRLF-terminated ASCII records to the same serial writer.

```text
D,0,INFO,station,boot
T,1,0,unavailable,,,,
D,11546,INFO,scd4x,first measurement
T,1,12000,valid,11546,650,24998,47999
```

- `T` identifies telemetry. The remaining fields are schema version, report tick in milliseconds, status, sample tick in milliseconds, CO₂ in ppm, temperature in millidegrees Celsius, and relative humidity in thousandths of a percent. Telemetry runs once per second and repeats the latest sample between sensor updates. Ticks are elapsed boot time modulo 2³².
- `unavailable` means there is no accepted sample yet. The four sample fields are empty. `stale` carries the last accepted sample and its original tick after a fault or when its age reaches eight seconds. `valid` means the sample is fresh.
- `D` identifies debug output. The remaining fields are tick in milliseconds, severity, module, and message. Debug reports boot, the first measurement, fault changes, and recovery.

During bring-up the board enables the PM rail as the prototype did. The SCD4x startup sequence wakes the sensor, stops any measurement left running, reinitializes the sensor, and starts periodic measurements. The PM rail stays enabled across CO₂ retries. The PM sensor is left idle.

The sensor waits for a successful readiness check before reading a measurement and validates each response word's CRC. On failure it cycles the CO₂ rail and retries while the station continues reporting. Debug distinguishes a NACK from a transfer failure with SDA or SCL still low.
