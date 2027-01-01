# Mini AQM V2 firmware

The STM32F411 firmware runs a bare-metal event loop. See the [product requirements](docs/finite_product_working_requirements) and [V2 schematic](hardware-schematics/Schematic_Mini-AQM-V2_2026-12-27.svg).

## Build and service

Put GNU Make and the Arm GNU toolchain on PATH, then run `make` from this directory. The STM32CubeIDE Windows installation includes both under its `plugins` directory. Program `build/mAQM_Firmware.hex` with ST-LINK and verify it after writing.

Connect to USART6 on PC6 TX and PC7 RX at **115200 baud, 8N1**. Run `./ai_scripts/sync_rtc.ps1 -Port COM4` from the project root to set and verify the RTC from the host PC. The console accepts `TIME YYYY-MM-DD HH:MM:SS` to set the clock and `TIME?` to read it back. The display shows the configured local time. Calendar retention depends on VBAT. The firmware uses LSE when available and can fall back to LSI on an unconfigured backup domain. The fallback needs calibration if wall-clock accuracy matters.

The console emits one CO₂, PM and HDC report per burst and diagnostic events between bursts. `T,1` records have report tick, status, sample tick, CO₂ ppm, HDC temperature in millidegrees Celsius and HDC humidity in thousandths of a percent. `H,1` records have report tick, status, HDC temperature and HDC humidity, independently of CO₂ validity. The SCD41 temperature and humidity fields are never used. `P,1` records have the same header as `T,1` and PM1.0, PM2.5, PM4.0 and PM10.0 in tenths of a microgram per cubic meter. A failed burst retains the previous CO₂ or PM value with its original timestamp and a stale status.

## Sampling and power

- PB4 enables the shared 5 V boost supply and PD2 enables the downstream CO₂ regulator. The SCD41 uses standard five-second periodic mode. The SEN55 starts on the same power-up. After 60 seconds of warm-up, the firmware schedules 12 synchronized sample slots, five seconds apart. Each sensor needs eight valid readings for its mean. HDC302x uses trigger-on-demand mode and returns to idle between reads.
- Burst starts are at least four minutes apart. The maximum quiet interval is 20 minutes and falls as the measured values change. Presence can bring a burst forward to ten minutes when the configured interval is longer. The internal five-second samples produce one published CO₂ value per burst.
- The display supply is switched off after sleep or recovery. SPI flash enters deep power-down between accesses. The LoRa-E5 receives a UART sleep command and firmware reports when it did not confirm sleep.
- The Cortex-M uses Sleep with SysTick suspended when timing allows. The RTC wakes the application at one-second resolution. After 15 minutes without motion or button activity, TIM2 triggers PA7 conversions and the ADC analog watchdog can wake the CPU on motion. The V2 PIR signal is analog and requires the ADC clock to stay available for interrupt wake. The PC13 user button uses EXTI and NFC is disabled.
- Settings use alternating records in the last two sectors of the W25Q16, with checksum validation and read-back. The stored adaptive interval is written at most hourly through the background policy. Inversion and radio identity are saved after changes.

## User controls

- **Short press** cycles CO₂/temperature, CO₂/PM, temperature/humidity with measured battery voltage and estimated percentage, and temperature/date/time. It closes the radio screen when that screen is open.
- **Double press** opens the LoRaWAN screen. A second double press on that screen requests an OTAA join using the E5's provisioned region and credentials. The firmware caches the public identity fields and refreshes the cache after 30 days when the RTC calendar is valid.
- **Long press** cycles normal, permanently inverted, and automatic inversion. Automatic inversion uses TSL2572 readings, separate light/dark thresholds, and a 15-second confirmation period.
- The panel gets one full refresh at startup or after a panel fault, then alternates five partial refreshes with one full refresh. It refreshes at least every 30 minutes when the panel is operating, and on new readings during the 15-minute activity window.
- Green and red use a common 15-second blink cadence. Each selected color pulses for 0.5 seconds at 30% PWM. Green indicates all tracked readings are within the configured thresholds. Red indicates at least one valid CO₂ or PM reading is above its threshold. Unknown readings suppress green.

The LED thresholds are provisional indoor product indicators: 1,000 ppm CO₂, 25 µg/m³ PM2.5 and 45 µg/m³ PM10. The EU PM figures are ambient-air averaging limits and the instantaneous burst comparison cannot establish legal compliance. Confirm the desired indoor alarm policy before release. [Directive (EU) 2024/2881](https://eur-lex.europa.eu/legal-content/EN/TXT/?uri=CELEX%3A32024L2881)

## Bench acceptance

A first burst takes about two minutes. Look for V2 boot, sensor rails on, warm-up, sensor rails off, then the CO₂/PM/HDC valid counts. Verify the three sensor addresses, rail voltage and off-state leakage on the assembled board. Check the measured battery voltage against a meter. Exercise each gesture, the five-partial/one-full cycle, dark/light transitions, the RTC and PIR wakes, and the 30-minute unattended refresh. Confirm both LEDs with valid threshold-crossing readings and verify LoRa sleep and a provisioned network join.
