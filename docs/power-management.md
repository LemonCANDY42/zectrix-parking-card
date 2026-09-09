# Battery, charging history and indicator ownership

## Hardware evidence and limits

The pinned official NOTE4 board adapter reads ADC battery voltage (ten calibrated readings, 2:1 divider) and an estimated percentage. GPIO2 (active low) and GPIO1 (full, active high) feed ChargeStatus. It distinguishes no external power, charging phases, full, absent battery and fault. Charging phase subdivisions are voltage/timing heuristics, not measured current. GPIO3 drives a single active-low LED. There is no exposed coulomb counter, charge current, battery temperature, cycle count or health measurement.

Sources: [official hardware map](https://github.com/itopinion/zectrix-note4-epd-demo/blob/ca285c98ed0641f86780edb1f5ec77b0335fe649/docs/HARDWARE.md), [charging adapter](https://github.com/itopinion/zectrix-note4-epd-demo/blob/ca285c98ed0641f86780edb1f5ec77b0335fe649/components/zectrix_board/charge_status.cc), [ESP-IDF 5.5.1 LEDC](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/peripherals/ledc.html), [ESP32-S3 sleep/wake constraints](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/system/sleep_modes.html).

## Contract

- Firmware main task owns power sampling and a bounded durable history, separate from the revisioned card document. Status reads return a cached snapshot and do not independently sample or write history. Telemetry never increments card revisions.
- Preserve charger debounce by polling status pins regularly while awake. Record stable state transitions, clock discontinuities and periodic samples. Battery samples are hourly; charging samples every 15 minutes. Deep-sleep timer sampling must avoid card redraw and return to sleep promptly. Unobserved intervals and cold starts remain explicit boundaries.
- The device menu shows estimated percentage, voltage and charger/connection state. The app/web console shows the same state, observed charging sessions and a voltage/percentage trend. History is bounded and survives firmware updates; data reset clears it.
- App/web JavaScript alone derives duration estimates. Sparse/noisy/time-invalid histories display a learning/unavailable explanation. Remaining runtime uses an adequate recent discharge trend and shows a range with its observation span. Time-to-full uses completed observed charging sessions rather than assuming linear charging. No cloud calculation and no invented battery-health metric.
- One LED owner drives PWM breathing while charging, off while full and on battery/no-battery/fault. Brief connection, authorization, identify and error signals temporarily override the baseline then return to it. Diagnostics use the same owner. No repeated flashes from status polling.
- Charge indication may keep the processor awake on external power, while idle management radios still close normally. Battery-powered idle keeps deep sleep. Charge/full pins wake on cable insertion; explicit power-off suppresses automatic wake. PWM is stopped before deep sleep. Do not use a background task that races GPIO writes or keep radios on merely for an LED.

## Verification boundaries

Host tests exercise the production history codec/recovery, charger decoder, LED pattern function, prediction rejection gates and session derivation. Browser checks use the production editor, including incomplete history and device disconnects. Build/install checks remain separate from physical charging/full/unplug, LED appearance and measured power consumption. Forecast quality requires real elapsed observations after installation.

## Sampling and estimates

Maximum history is 512 observations. Awake charger decoding runs on a 100ms cadence, ADC readings on a 5-second cadence, and committed observations require 1.6 seconds of stable charger/context state. Sampling is hourly on battery, 15 minutes while charging and six-hourly when full; state/context transitions record separately. An hourly history-only timer wake retains the existing card without redraw and returns to sleep after stabilization. No periodic history wake is scheduled before time is synchronized. GPIO2-low and GPIO1-high augment the existing button wake sources (EXT1 and EXT0 respectively). PWM has a dedicated writer task and a stop acknowledgment before sleep.

Runtime estimates exclude one initial settling hour, then need at least six samples spanning six hours, a median drop of at least three percentage points, no time/cold-start/large-gap/radio-context boundary and a discernible consistent slope. Long-baseline pairwise slopes produce a broad range to 5% charge; the reference radio usage is displayed. Models older than seven days are not reused. Time-to-full needs at least two completed non-interrupted, non-partial charging sessions covering the current percentage; near 99% it waits for the hardware full indication. These are voltage-history estimates, not calibrated remaining capacity, and their predictive quality needs real observations.

Fault/no-battery signals briefly flash an error pattern, then go dark. A BLE link or router connection flashes twice; a newly approved client gets one longer pulse. Manual identify flashes three times. Full and charging baseline continue on external power after normal idle radio shutdown. Explicit power-off extinguishes the LED and disables all wake sources.



During active Wi-Fi management, modem sleep is disabled to reduce interactive TLS/TCP latency. This changes active-session consumption, not idle-timeout or deep-sleep ownership. No battery-life improvement is claimed; session energy remains unmeasured.

## On-device status snapshot

DOWN hold opens the bounded status overlay described in buttons.md. The full-charge steady LED enum, override state and dismissal hook are removed; full detection/history remain for battery reporting. Charging breath and finite event signals are unchanged.

The device now computes a duration only for this requested snapshot from its existing observation history. The C++ estimator uses the browser's conservative gates, checked by shared numeric fixtures. Discharge requires a stable, current-context segment, six hours after discarding initial settling, enough samples and visible decline. Cold starts, clock jumps, stale/flat/charging data and context changes cannot be joined to manufacture a range. Charging needs two complete observed charge curves crossing the current percentage. Invalid, low or insufficient data produces a clear unavailable/charge-needed label. No nominal-capacity or fabricated constant-runtime fallback exists. Formatting uses m/h/d units and avoids claiming a positive lower bound when it is below one unit. Snapshot estimates do not alter or persist history, and are not battery-health measurements. Browser estimates may use another historical context and show that context; the small device panel requires the current one.
