# Mini AQM firmware

The firmware targets the prototype's STM32F411RET6. SCD4x and SEN55 share I²C2 at 100 kHz (PB10 SCL and PB9 SDA). PD2 enables the CO₂ rail, PB4 enables the PM rail, and USART6 (PC6 TX and PC7 RX) carries the console. The clock and pin mapping come from the sibling prototype.

The [display and battery sampling design](docs/display-and-power.md) includes an interactive 400 × 300 display preview. The firmware uses full refreshes initiated by recent PIR activity. It selects the MCP3221 if it responds and otherwise reads the board's PA7 PIR input. Bench defaults read CO₂ approximately every 30 seconds and collect PM in 75-second bursts. Low-battery policy depends on the battery manager.

## Build

Put GNU Make and the Arm GNU toolchain on PATH, then run `make` from this directory. The STM32CubeIDE Windows installation includes both under its `plugins` directory. The build produces ELF, HEX, and BIN files in `build/`. Use the ELF or HEX for programming with ST-LINK.

## Serial reporting

Use the existing USART6 console at **115200 baud, 8N1**. Both modules submit complete CRLF-terminated ASCII records to the same serial writer.

```text
D,0,INFO,station,boot
T,1,0,unavailable,,,,
D,5000,INFO,sen55,PM burst requested
D,36544,INFO,scd4x,first measurement
T,1,37005,valid,36544,650,24998,47999
D,80200,INFO,sen55,first measurement
P,1,81005,valid,80200,22,25,26,26
```

- `T` identifies telemetry. The remaining fields are schema version, report tick in milliseconds, status, sample tick in milliseconds, CO₂ in ppm, temperature in millidegrees Celsius, and relative humidity in thousandths of a percent. Telemetry runs once per second and repeats the latest sample between sensor updates. Ticks are elapsed boot time modulo 2³².
- `P` identifies particulate telemetry. The remaining fields are schema version, report tick, status, sample tick, and PM1.0, PM2.5, PM4.0, and PM10.0 mass concentrations in tenths of a microgram per cubic meter. It uses the same one-second cadence. Unavailable records have five empty sample fields.
- `unavailable` means there is no accepted sample yet. The sample fields are empty. `stale` carries the last accepted sample and its original tick after a fault or after 90 seconds for CO₂ and 60 minutes for PM. `valid` means the sample is fresh.
- `D` identifies debug output. The remaining fields are tick in milliseconds, severity, module, and message. Debug reports boot, the first measurement, fault changes, and recovery.

During bring-up the board enables the PM rail as the prototype did. The SCD4x startup sequence wakes the sensor, stops any measurement left running, reinitializes the sensor, and starts low-power periodic measurements. The SEN55 collects a burst at startup, then every 30 minutes while quiet or as early as five minutes after the previous request during recent motion. The PM rail stays enabled across both sensors' retries.

Both sensors wait for readiness and validate each response word's CRC. On failure the SCD4x cycles its rail. A SEN55 fault ends the batch and the driver stops measurement or resets the device if stopping fails. Each stream retains its own last accepted sample. Debug distinguishes a NACK from a transfer failure with SDA or SCL still low.
