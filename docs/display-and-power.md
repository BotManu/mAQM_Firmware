# E-paper display and sampling design

The [interactive preview](display-preview.html) shows the 400 × 300 monochrome layout and a simulated motion-triggered refresh. Open it in a browser and select **Detect motion**, then advance time. Buttons and simulation status sit outside the panel. Panel timing, PIR thresholds, and current draw are initial targets for bench validation.

## Screen

Use black text on white, two-pixel horizontal rules, and one straight divider between the columns. Put CO₂ and PM2.5 in the largest type, then temperature and relative humidity in a smaller row. Keep units on screen and leave room for four-digit CO₂. Show the frame timestamp in the header and separate CO₂ and PM sample timestamps at the bottom. Use the same time basis for all three timestamps. Use elapsed time since boot until wall-clock time is valid and make the time basis visible in the production renderer. Display a dash for a missing reading. A cached reading may remain visible with its sample time. If its data source has faulted or the reading passed the display freshness limit when rendering, mark the value as last known.

Use a 1-bit, 15,000-byte framebuffer. Reserve stable, byte-aligned update regions for values and clocks and use tabular digits where the chosen bitmap font supports them. Add a battery indicator when battery state is available from the battery module.

## PIR-driven refresh

1. Poll the selected PIR input every 100 ms. Probe the prototype's MCP3221 on I²C1 at boot and use the PA7 `AN_PIR` input if it is absent. Start with two consecutive successful readings at or above 1700 counts. Re-arm below 1500 counts after two successful readings. Tune both thresholds and the poll interval from a trace of the actual sensor. Use an interrupt wake only if the board can provide a suitable digital motion signal.
2. A confirmed motion event opens or extends a 120-second interaction window. At the start of the window, render immediately from the latest cached snapshot. Sampling or sensor warm-up can continue independently. Outside that window, leave the current image in place while the background sampling policy continues.
3. During the window, coalesce changes and allow at most one update per 30 seconds. Refresh for a new PM batch, a change in validity, or a displayed change of at least 50 ppm CO₂, 0.3 °C, or 2 percentage points RH. When the first PM batch is pending, reserve the follow-up for it for up to 90 seconds. Build the next frame from the latest available snapshot after the panel is idle. A footer timestamp alone does not trigger a write.
4. Identify the fitted panel and confirm its waveform, BUSY polarity, and behavior after sleep. Default to full refresh on startup or panel reset. Until partial refresh across sleep is verified, use full updates at the start of an interaction and at most one follow-up during it. Once partial updates are validated, start with a full refresh after at most five partial updates, folded into the next eligible motion-driven update. Confirm whether the exact panel requires a scheduled maintenance refresh even without motion. Use a bounded BUSY wait and sleep the panel after completing a refresh. [Waveshare 4.2-inch e-paper module guide](https://www.waveshare.com/wiki/4.2inch_e-Paper_Module_Manual)

The PIR driver publishes activity. The coordinator decides when to submit a screen snapshot. The display owns its framebuffer, BUSY deadline, and full/partial refresh state. A panel timeout must leave sensor sampling and serial reporting operational.

## Battery sampling policy

| Input | Quiet | Recent motion | Low battery |
|---|---|---|---|
| SCD4x CO₂, temperature, RH | Low-power periodic mode, about one reading every 30 s. | Same mode. Show the newest available reading immediately. | Keep the 30 s mode initially. Evaluate a slower single-shot mode only if the installed variant supports it and its calibration requirements are met. |
| SEN55 PM | One 75 s measurement burst every 30 min. | Start an early burst if at least 5 min have passed since the previous burst began. Apply the same 5 min minimum if activity continues. | One scheduled burst every 60 min. Motion uses the cached PM result. |
| Display | Hold the current frame. | Start-of-visit refresh and eligible follow-ups. | One refresh per visit. |

For each PM burst, discard the first 60 seconds and use the median of valid readings collected in the final 15 seconds. Publish the result only if a majority of that window's expected samples are valid, then stop measurement. Keep the PM rail enabled initially. Before switching it off between bursts, verify that I²C2 still has pull-ups and that the unpowered SEN55 neither clamps the bus nor draws current through it. The startup fix deliberately matches the prototype's powered rail configuration, so verify CO₂ sampling and recovery in both rail states before making that change. Burst sampling cannot capture all short-lived PM events. [Sensirion SEN5x reduced-power application note](https://sensirion.com/media/documents/1B417576/62F0B936/Reduced_Power_Operation_SEN5x.pdf)

Use 90 seconds as the initial display freshness limit for CO₂ and two scheduled quiet PM intervals for PM. The displayed timestamps always identify the actual samples, including when a new frame contains cached data. Drive low-battery mode from battery-manager status with hysteresis. Keep the fast console cadence available in bench builds. For battery builds, report on accepted measurements and fault changes so the console is independent of panel operation.

### Measuring runtime

At 3.3 V, the SCD4x datasheet lists typical current of 15 mA for 5-second periodic sampling and 3.2 mA for 30-second low-power periodic sampling. The SEN55 datasheet lists 70 mA for the first 60 seconds of full measurement, 63 mA after that, and 2.6 mA in settled idle. A 75-second burst every 30 minutes is roughly 5.4 mA on the SEN55's 5 V rail if it idles between bursts. These are sensor-rail figures. [SCD4x datasheet](https://sensirion.com/media/documents/48C4B7FB/64C134E7/Sensirion_SCD4x_Datasheet.pdf#page=4) · [SEN5x datasheet](https://sensirion.com/media/documents/6791EFA0/62A1F68F/Sensirion_Datasheet_Environmental_Node_SEN5x.pdf#page=11)

Measure energy at the battery input with USB disconnected, including the MCU, regulators, PIR, sensor startup peaks, panel refresh, and radio if fitted. Record a quiet cycle, a PM burst, full and partial panel refreshes, and a representative day of motion. Estimate runtime as usable battery watt-hours divided by average measured system watts. Set the shipping intervals against the actual battery capacity and required runtime.
