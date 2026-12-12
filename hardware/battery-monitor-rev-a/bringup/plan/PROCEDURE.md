# Bring-up procedure for one board (run order)

Follow this order for every assembled `battery-monitor rev-a` board. Full methods and pass criteria per test ID:
`plan/TEST-PLAN.md` (test IDs in brackets). Record every reading in `results/board<N>/<YYYYMMDD>/measurements.md`,
started from `plan/TEMPLATE-measurements.md`.

**Current build note (no LoRa):** `U401` (Ra-02) is not fitted on board 1; on boards 2 and 3 inspect whether it is. Steps 1–7 test every other subsystem on the board
(power, USB, ESP32-S3, ADS1115 + divider, voltmeter switch & sense, external button, LEDs, Wi-Fi/BLE, deep sleep,
endurance). Step 8 lists the exact follow-up pass to run after `U401` is soldered.

Two roles: the **owner** at the bench (soldering iron, multimeter, 12 V PSU) and the **operator** at the laptop (scripts,
serial port). The operator names the probe points and expected readings, sends commands, and logs results.

## 0. Before you start

| Item | What |
|---|---|
| Supply | 12 V 1.5 A router PSU (open-circuit `11.5–13.0 V`). Verify polarity with DMM before connecting to `J101`: **square pad (`BAT +`) = `+`**, **round pad (`BAT -`) = `-`**. |
| Current break (recommended) | Put a removable break (2-pin plug or terminal) in the `+` lead to `J101` before first power, so step 6 (supply current and deep sleep) needs no unsoldering. |
| Meter | Owner's **ANENG AOS03**: no jack detection. Mode key `F1 = V`, `F3 = A`, `F4 = mA` must match the jack (`V`, `10A`, `mA`). Current: **`10A` jack first**; `mA` jack (250 mA fuse) **only** for idle and deep sleep after confirming `< 100 mA`. Put the red lead back into `V` immediately after current work. |
| Reference points | `GND`: **`TP103`** (`GND` silk) or `J503` pin 2 (`GND`, middle pin) or `J101` pin 2 (`BAT -`). `+3V3`: **`TP102`** (`+` silk) or `J504` pin 1 (via `R510` 1 kOhm, accurate on 10 MOhm DMM). `VIN_PROT`: **`C101` `+` pad** (right pad). `EN`: **`C204` pad 1** (lower pad, `(9.5, 11.3)`). `BOOT`: **`R202` pad 2** (right pad, `(48.8, 15.0)`). |
| Laptop | PlatformIO Core 6.2.0, called as `python -m platformio ...`. A Python virtual environment with `host/requirements.txt` installed (`PY` = its Python interpreter). `PORT` = the board's serial port (see `README.md`). All commands run from this kit folder. |
| External modules | None connected during steps 1–6 (no voltmeter on `J503`, no button harness on `J504` unless a step says so). **`J503` must be empty for `run_auto.py`, `gpio_matrix` and `pinprobe`, also later:** they release or test the pins next to `GAUGE_EN`, and a solder bridge there can switch `J503.1` on without the 20 s limit. |

Sending commands without resetting the chip: `PY host/setpat.py PORT "<cmd1>" ["<cmd2>" ...]` and
`PY host/hold.py PORT <seconds> "<cmd>"` open the serial port with DTR/RTS low. `setpat.py` prints 1.8 s of output per
command; use `hold.py` for everything that runs longer (`wifi_scan`, `ble_scan`, `load`, `i2c_stress` and others). In the
tables `setpat.py PORT ...` is short for `PY host/setpat.py PORT ...`. Opening the port with any other terminal
resets ESP32-S3 (`reset_reason: UNKNOWN`, normal). To end a running command, end the host script with Ctrl-C if it still
runs and send `setpat.py PORT "stop"`: `GAUGE_EN` and the LEDs go off, usually within 0.1 s and
after a short command within about 1 s (details in `README.md`).

## 1. Pre-power inspection and diode checks (owner, unpowered)

Assembly reference: [`assembly-top.pdf`](../../production/03-documentation/assembly-top.pdf) and
[`assembly-top.html`](../../production/03-documentation/assembly-top.html).

| Step | Owner does | Expected / stop rule |
|---|---|---|
| 1.0 | **Visual orientation under magnification** [PWR-01A]:<br>- **`D101`** (B1100) and **`D102`** (SMAJ33A): cathode band on the **RIGHT** (`VIN_PROT`) on both.<br>- **`C101`** (22 uF 100 V): `+` pad on the **RIGHT** (`VIN_PROT`).<br>- Pin-1 dots on symmetric ICs: **`U101`** (HSOIC-8), **`U202`** (SOT-23-6), **`U203`** (SOT-23-6), **`U301`** (TSSOP-10, check for pin 9/10 SDA/SCL and pin 4–7 bridges).<br>- **`R208` / `R209`** (22 R): both vertical, clean joints.<br>- **`D501`** (`STATUS`) / **`D502`** (`ALERT`): cathode on the **LEFT** (`GND`).<br>- Read and record **`U101` top marking** (`C3801S` = PFM `SDDAR`; `C3801F`/`C801FS` = forced PWM). | All match drawing. Fix any reversed part before continuing! |
| 1.1 | **Rail resistance to `GND`** (`TP103`, meter in Ohms) [PWR-01A]:<br>- `VBAT_FUSED` (`F101` pad 2) to `TP103`<br>- `VIN_PROT` (`C101` `+`) to `TP103`<br>- `+3V3` (`TP102`) to `TP103` | High and rising (capacitors charging; `VBAT_FUSED` settles near `~230 kOhm` due to `R304+R305`). **STOP** if `< 1 kOhm` on any rail! |
| 1.2 | **Diode-mode check of `D102` and `D101`** [PWR-01A]:<br>- **`D102`:** red probe on `C101` `+` (`VIN_PROT`), black on `TP103` (`GND`).<br>- **`D101`:** red probe on `F101` pad 2 (`VBAT_FUSED`), black on `C101` `+` (`VIN_PROT`); then swap leads. | **`D102`: OL** (or `> 1.5 V`). **~0.5–0.7 V = `D102` REVERSED -> STOP!** (Blows `F101` on first power.)<br>**`D101`:** `0.20–0.45 V` forward, `OL` reverse. |
| 1.3 | **Voltmeter connector & gate check** [GAUGE-01 / B13]:<br>- `J503.1` (`+`) to `J503.2` (`GND`)<br>- `J503.3` (`SNS`) to `J503.2` (`GND`)<br>- `Q501` pin 1 (`GAUGE_GATE`) to `TP103` (`GND`) | No short on `J503.1`; `J503.3` > `200 kOhm` (`R512` 10k + `R304/R305` 230k); `Q501` gate `> 1 MOhm` (rising). |
| 1.4 | **Unpopulated `U401` pad check** (since LoRa is not soldered): confirm no solder bridges between `U401` pads 1–16; check `R401`/`C401`/`C402` state (fitted or deferred) and note in `measurements.md`. | No bridges on `U401` pads. |

## 2. First power, USB enumeration, and first proof (owner + operator, ~10 min)

| Step | Who | Action | Expected / pass |
|---|---|---|---|
| 2.1 | owner | Measure 12 V PSU open-circuit voltage & polarity. With PSU **unplugged from mains**, connect to `J101` (`+` = `BAT +` square, `-` = `BAT -` round). Plug PSU into mains. Touch-check `U101`, `D101`, `D102`, `L101`, `U201`. Measure `VIN_PROT` (`C101` `+`), `+3V3` (`TP102`), `EN` (`C204` pad 1) vs `TP103` (`GND`) [PWR-01B]. | `VIN_PROT` = `V_in - 0.25..0.55 V`; **`+3V3` = 3.22–3.45 V** (typ 3.32 V); `EN >= 2.48 V` (typ ~3.3 V); nothing hot; `D501`/`D502` dark. **STOP** immediately if `+3V3 > 3.6 V` or any part heats up! |
| 2.2 | owner | *(If series break fitted)* Measure blank-flash input current on **10A jack (`F3`)** [PWR-03]. | Fluctuating ~10–40 mA at 12 V (ROM boot loop). **STOP** if steady `> 100 mA`. |
| 2.3 | owner | **USB isolation check** [PWR-02]: unplug 12 V PSU, wait 10 s, plug USB-C into `J201` and laptop. Measure `+3V3` (`TP102`). | `+3V3 <= 0.1 V`, LEDs dark, **no** `VID_303A` serial port. |
| 2.4 | owner + operator | Plug 12 V PSU back into mains (with USB-C in `J201`) [USB-01]. | Windows: `USB JTAG/serial debug unit` (`VID_303A&PID_1001`), serial port appears (blank flash re-enumerates ~1/s, normal). |
| 2.5 | operator | `PY -m esptool --port PORT --after no-reset flash-id` [MCU-01]. | `ESP32-S3 (QFN56)`, 16 MB quad flash; record the MAC only in the local `measurements.md` (ignored by Git), never in `RESULTS.md`. |
| 2.6 | operator | `python -m platformio run -d fw -t upload --upload-port PORT` [USB-01]. | `SUCCESS`, hashes verified, no buttons needed. |
| 2.7 | operator + owner | Announce the start, then run `PY host/hold.py PORT 6 "led both blink"` [LED-01, LED-02]. | Five alternating cycles on **`D501`** (yellow-green `STATUS`) and **`D502`** (red `ALERT`). Both turn off at the end. Record the owner's observations and keep the firmware command log. |

If either LED is hard to see during the blink test, command steady light on that LED alone (`led status on` or
`led alert on`), confirm it visually and finish with `led both off` or repeat `led both blink`. Board 2 on
2026-12-01 used `led alert on` to confirm `D502` after the initial observation was uncertain.

**No serial port at step 2.4?** Work down this list before reflowing anything:

| # | Check | Meaning |
|---|---|---|
| a | Same USB-C cable and laptop port on a known-good board | Rules out charge-only cable or dead USB port. |
| b | Powered (12 V ON!): `C204` pad 1 (`EN`, `(9.5, 11.3)`) to `TP103` (`GND`) | `~3.3 V` = chip out of reset. Without 12 V supply, every pin reads 0 V. |
| c | Powered: `U201` castellation pad 37 (`TXD0`, **4th from TOP-right**: pads 40, 39, 38, 37) to `TP103` | `~1.4 V` average = ROM boot loop printing (chip alive); `3.3 V` steady = idle; `0 V` = dead or held in reset. *(Do NOT probe 4th from bottom-right – that is `GPIO37` PSRAM!)* |
| d | Manual ROM download mode: hold `R202` pad 2 (`BOOT`, right pad `(48.8, 15.0)`) to `TP103` (`GND`), pulse `C204` across (or power-cycle 12 V). **Never bridge `R202` pad 1 (`+3V3`) to pad 2!** | ROM USB always enumerates in download mode (`D501` may glow, F10): still no USB = hardware USB path (`J201`, `U203`, `R208/R209`, `U201` pads 13/14). |
| e | Flip USB-C plug 180 deg at `J201` | Works one way only = one `J201` D+/D- contact row open (A6/A7 or B6/B7). |
| f | Unpowered continuity: `R208` and `R209` = `22 Ohm` each; `R208` to `U201` castellation pad 14 (`D+`) and `R209` to `U201` castellation pad 13 (`D-`) = `~0 Ohm` (probe the module castellation itself, not the PCB pad). Also verify `R205`/`R206` (`5.1 kOhm` on CC1/CC2 to GND). | Isolates open `J201`, rotated `U203`, or open `R208`/`R209`/`U201` joint. |

## 3. Automatic & extended unattended suite (operator, ~2–3 min)

1. `PY host/run_auto.py --port PORT --board <N>` -> `results/board<N>/<date>/auto-<time>.jsonl` (expect **VERDICT: PASS**, exit code 0; add `--u401-absent` only when inspection shows that `U401` is not soldered; tests the safe ESP32-S3 GPIOs for bridges, I2C pull-up rise times `odtest 8/9`, ADS1115 `0x48` + noise + `ads_diag`, Wi-Fi/BLE, RNG/heap).
2. `PY host/run_auto.py --port PORT --board <N> --suite all_ext` -> runs `ads_diag`, `ads_wifi_delta` (AP+STA active), `ads_gauge_check`, `ap_test`, `sys_crypto`, `i2c_stress 15`, `load 20` (expect `EXT_SUMMARY: PASS`, 0 FAIL, 0 skipped; `INFO` means that the gauge check was skipped and the suite is incomplete).
3. Run `pinprobe` for GPIO `0, 5, 8, 9, 10, 38, 40, 41` (38 only with `J503` empty; it checks the supply first and is refused above 30.0 V) and `PY host/hold.py PORT 25 "coexist 15"`. Record all eight probe responses and the `RF-03` verdict. A short `temp` command releases a pending USB CDC fragment if a probe response ends at a packet boundary.
4. Noise under load [ADC-02, B9]: `PY host/hold.py PORT 15 "ads_noise 100 LOAD"`. Expect `PASS`, `rms_lsb` `<= 1.0`.
5. For a standalone bridge recheck, disconnect `J503`, verify the live `info` MAC, then run `gpio_matrix` (`gpio_matrix U401_ABSENT` when `U401` is confirmed absent by inspection), `odtest 8` and `odtest 9`. Expect `GPIO-02` PASS with zero bridges (26 driving GPIOs of 31 with the token; without it and without a `U401` response 22 driving GPIOs of 27, `u401` = `unconfirmed`), `GPIO-03` PASS (17 NC pins, zero pull failures) and two `GPIO-OD` passes. The matrix reads the supply first: above 30.0 V it is refused; when the ADC gives no usable reading it runs only with the token `J503_OPEN`, by which the operator confirms that nothing is connected to `J503`. See `GPIO-02` in `TEST-PLAN.md` for coverage limits.
6. Run `sw_reset`, allow USB to return and check `info` for the same MAC and `reset_reason=SW`. Run `sleep 10`, close the serial handle when the device disconnects and open it after the timer has elapsed. Check `info` for the same MAC, `reset_reason=DEEPSLEEP` and `wakeup_cause=TIMER`. Save the reset and wake logs.

If anything fails, use this triage table before touching the board:

| Symptom | Likely cause | Confirm with (operator) | Fix |
|---|---|---|---|
| `I2C-01` finds no `0x48` or bus not idle HIGH | `U301` (ADS1115) bridge/open on pins 9/10 (SDA/SCL) or pin 8 (`+3V3`), or `R504`/`R505` shorted/missing | `odtest 8`, `odtest 9`, `pinprobe 8`, `pinprobe 9`, `i2c_recover`, `i2c_scan` | Inspect `U301` under magnification; reflow `U301` or `R504`/`R505`. |
| `ADC-01` / `ADC-04` voltage wildly wrong (e.g. 0 V or saturated) | `R304` (220k 0.1%), `R305` (10k 0.1%), `R307` (1k), or `C301` wrong value / open / bridged to GND | Measure `U301` pin 4 (`AIN0`) with DMM (expect `V_J101 / 23.0` = `~0.52 V` at 12 V) | Check/reflow `R304`, `R305`, `R307`, `C301`, `U301` pin 4. |
| `ADC-02` noise `> 1 LSB rms` | Missing/open `C301` (100 nF) or `C302` (100 nF) or noisy PSU | Compare `ads_noise 100` with `PY host/hold.py PORT 15 "ads_noise 100 LOAD"` | Check `C301`, `C302`, `U301` GND pins 1 & 3. |
| `RST-04` `GPIO0` not `1` under pull-down | `U201` pad 27 open or `R202` missing | `pinprobe 0` | Reflow `U201` pad 27 or `R202`. |
| `GPIO-01` `GPIO5` not `0` | `R501` (10k PD) open or `J504` shorted | `pinprobe 5` | Check `R501`, `R510`, `J504`. |
| `GPIO-02` bridges listed (`read == drv`) | Solder bridge between the named pins | Inspect pair under magnification; `pinprobe` both | Rework bridge. |
| `RF-01/02` nothing found | `U201` antenna area obstructed or module fault | Rerun `wifi_scan`, `ble_scan 5` | Inspect `U201` antenna keepout. |
| `RST-01` `BROWNOUT` | Supply sag or bad `U101`/`L101` joint | Measure `+3V3` at `TP102` under `load 30` | Check `J101` wiring, `U101`, `L101`, `C105–C107`. |

## 4. Owner session A: multimeter + single jumper, no rewiring (~25 min)

Meter in **V (`F1`)**, black lead on `TP103` (`GND`) or `J503.2` (`GND`) unless stated.

### 4.1 LEDs [LED-01, LED-02]
- `setpat.py PORT "led status on"` -> `D501` yellow-green lit; `"led alert on"` -> `D502` red lit; `"led both off"` -> both dark.

### 4.2 Voltmeter switch & sense (`J503`) [GAUGE-01, GAUGE-02]
| Step | Command (operator) | Probe (`J503.2` = GND) | Expected |
|---|---|---|---|
| 1 | `gauge off` | `J503.1` (`+`) | `<= 0.1 V` (`Q501` off) |
| 2 | `gauge off` | `J503.3` (`SNS`) | `~V_J101` (live via `R512` 10k) |
| 3 | `gauge on` (20 s window) | `J503.1` (`+`) | `V_J101 - 0.3..0.7 V` (`VIN_PROT`) |
| 4 | `gauge off` | `J503.1` (`+`) | drops back to `<= 0.1 V` |
| 4a | `setpat.py PORT "gauge on" "load 30"` (exit code 2 is expected: `load` answers later) | `J503.1` (`+`) | drops to `<= 0.1 V` 20 s after `gauge on`, while `load` still runs |
| 4b | `setpat.py PORT "gauge on" "load 30" "stop"` (exit code 1 or 2 is expected: the stopped `load` reports `FAIL`) | `J503.1` (`+`) | `STOP` record; drops to `<= 0.1 V` within 1 s of `stop`, about 4 s after `gauge on` |
| 4c | `PY host/hold.py PORT 15 "gauge on"`; owner holds `R504` pad 2 (right pad, `(14.8, 24.5)`, `I2C_SDA`) to `GND` for 2 s, never pad 1 (`+3V3`) | `J503.1` (`+`) | drops to `<= 0.1 V` within 1 s; `GAUGE-04` `FAIL` with `adc_read_failed_while_on` is the expected record (exit code 1); then `i2c_recover` |
| 5 | `sw_reset` | watch `J503.1` | stays `<= 0.1 V` during reset |

### 4.3 External wake button (`J504`) [BTN-01, BTN-02]
| Step | Action | Expected |
|---|---|---|
| 1 | Unpressed: measure `J504.1` and `J504.2` vs `TP103` | `J504.1` ≈ `+3V3` (`~3.3 V`), `J504.2 <= 0.1 V` |
| 2 | Operator runs `PY host/hold.py PORT 20 "btn_watch 15"`. Owner shorts `J504.1–J504.2` 10 times with jumper/tweezers; measure `J504.2` while held | `J504.2` ≈ `3.0 V`; `btn_watch` logs 10 clean presses; **0 resets** [B12] |
| 3 | Operator runs `setpat.py PORT "sleep_btn 60"` (USB drops). Wait 5 s, owner briefly shorts `J504.1–J504.2`. Operator runs `setpat.py PORT "info"` | Wakes immediately; `reset_reason: DEEPSLEEP`, `wakeup_cause: EXT0` |

### 4.4 ADS1115 accuracy & one-point calibration [ADC-01, ADC-03, ADC-04]
1. Measure `J101` (`BAT +` to `BAT -`) with DMM (e.g. `12.15 V`).
2. Operator runs `setpat.py PORT "ads_read 20"` -> record the uncalibrated error (expect `<= 2 %`, [ADC-01]) and the ratio `v_ain0 / V_J101` (expect `0.0430–0.0440`, [ADC-04]).
3. Operator runs `setpat.py PORT "ads_cal <v_dmm>"` -> confirm calibration factor `0.985–1.015`. A factor outside this range is `FAIL` and is not stored; the previous factor stays active. Check this once: `ads_cal` with a value 5 % above the DMM reading must give `FAIL`, `saved: false` and the unchanged `active_factor`.
4. *(Optional if LM2596 on hand)* Feed `6.0 V` into `J101`, measure `J101` and `+3V3` (`TP102`), run `ads_read 20` -> confirm `+3V3` in `3.22–3.45 V` [PWR-04] and calibrated error `<= 0.5 %` [B5].

### 4.5 Rails under load & thermal [PWR-01 loaded, THM-01]
1. Read `+3V3` at `TP102` idle.
2. Operator runs `PY host/hold.py PORT 70 "load 60"` (dual-core + Wi-Fi + periodic I2C ADS1115 reads). Owner reads lowest `+3V3` at `TP102` and touch-checks `U101`, `L101`, `D101`, `U201`.
3. Pass: `THM-01` record `PASS` (0 I2C errors, `workers_ok` `true`, at least one completed and no failed Wi-Fi scan, die temperature rise below `20 C`), `+3V3` stays `3.22–3.45 V` (drop `< 50 mV`), 0 resets, parts cool/mildly warm.

### 4.6 USB flip, hot plug, host off & manual recovery [USB-01, USB-02, PWR-05, RST-03, RST-04]
| Step | Action | Expected |
|---|---|---|
| a | Flip USB-C plug 180 deg at `J201`; operator runs full PlatformIO upload | Succeeds without buttons |
| b | Hot plug x5: operator runs `PY host/watchboot.py PORT 240`; owner unplugs 12 V PSU 10 s / plugs in 10 s x5 | 5/5 `POWERON`, no reset loop |
| c | Host off: USB in, hibernate laptop, power-cycle 12 V PSU, wait 60 s, wake laptop; operator runs `info` + upload | `POWERON`, uptime ~60+ s, upload OK |
| d | Manual reset [RST-03]: briefly short `C204` across with tweezers (~0.1 s); operator runs `info` | Resets cleanly, `uptime_ms` near 0 |

## 5. Final automatic run (before current break)

`PY host/run_auto.py --port PORT --board <N>` -> expect 0 FAIL.

## 6. Supply current & deep sleep [PWR-03, SLP-01]

1. **Unplug 12 V PSU from mains.** Open the `+` lead to `J101`.
2. ANENG AOS03: red lead in **`10A`**, mode **`A` (`F3`)**. PSU `+` -> red lead; black lead -> `J101` `+`.
3. Plug PSU into mains, plug USB in.

| State | Operator | Jack / mode | Expected (at 12 V) |
|---|---|---|---|
| Idle | none | `10A` / `A` (`F3`) | `8–30 mA` (`0.01–0.03 A`) |
| `load 60` | `PY host/hold.py PORT 70 "load 60"` | `10A` / `A` (`F3`) | `< 0.10 A` average |
| `gauge on` (no load) | `setpat.py PORT "gauge on"` | `10A` / `A` (`F3`) | ~same as idle (+0.1 mA) |
| `sleep 120` (coarse) | `setpat.py PORT "sleep 120"` | `10A` / `A` (`F3`) | `0.00 A` |
| Wake | Wait for the 120 s timer, then `info` | `10A` / `A` (`F3`) | Idle current returns, `info` shows `DEEPSLEEP`. |
| `sleep 120` (precise) | **PSU out!** Switch red lead to **`mA`**, mode **`mA` (`F4`)**. PSU in -> `sleep 120`, read after 15 s, then **PSU out before the 120 s end**: no wake on this jack | `mA` / `mA` (`F4`) | **PFM `SDDAR`: `0.09–0.15 mA`** (50 uA + 52 uA divider). **Forced PWM `FSDDAR`: `~1–6 mA`** (record as `INFO`). `> 10 mA` = `FAIL`. |

**Never run `load` on the `mA` jack!** Afterwards: unplug PSU, put red lead back into **`V`**, restore `J101` `+` lead.

## 7. Endurance & optional tests

| Step | Test | How | Pass |
|---|---|---|---|
| 7.1 | 30-min endurance [LNG-01] | `PY host/hold.py PORT 1900 "long 30"` unattended | 30/30 intervals, 0 resets, 0 I2C errors, 0 failed scans; review the per-minute lines for a falling `free_heap` and an unstable `v_bat` before recording a pass |
| 7.2 | Connected LED voltmeter [GAUGE-03, B6/B7] | Measure module sense R (B7); connect to `J503`, toggle `gauge on/off` x20; **unplug the module from `J503` afterwards** | Display clean, `F501`/`R511` intact |
| 7.3 | 24 V / 30.5 V lockout [PWR-04, GAUGE-04, B5/B16] | When 24–31 V supply available: verify `ADC-03` at 24/29.5 V and `gauge on` lockout at 30.5 V | Error `<= 0.5 %`; `J503.1 < 1 V` & `D502` alert at 30.5 V |
| 7.4 | Reverse polarity [PWR-06, B4] *(run last, optional)* | Disconnect USB & all connectors; `-12 V` (or `-29.5 V`) for 60 s via `mA` jack | Unpowered, `I_rev <= 0.10 mA` (`<= 0.25 mA` at -29.5 V), normal after |

## 8. Deferred: after soldering `U401` (Ra-02 433 MHz LoRa)

1. Before soldering `U401`: inspect its underside for exposed copper over F.Cu tracks (keep a photo with the local records); verify `U401` pad 3 = `+3V3`, pads 1/2/9/16 = `GND`, and `R401`/`C401`/`C402` fitted.
2. Solder `U401` by iron (careful near `C105–C107`), wash flux, repeat step 1.1 (`+3V3`-GND no short), attach **433 MHz antenna on U.FL**.
3. With `setpat.py`: `lora_id` (`0x12`), `lora_reset_test` (`GPIO15` open-drain, F11), `lora_cad`, then `lora_reset_test` and `lora_cad` once more (the radio must be set up again after a reset), `lora_sweep`, `lora_tx_low ANTENNA_FITTED` (`+2 dBm`, `433.92 MHz`). Noise floor (B8): `PY host/hold.py PORT 25 "lora_rssi 20"`, then `PY host/hold.py PORT 30 "lora_rssi 20 WIFI_LOAD"`; the two `avg_dbm` values differ by `<= 3 dB`.
4. I2C during simultaneous Wi-Fi + LoRa TX (B14) [I2C-03]: `PY host/hold.py PORT 130 "i2c_stress 120 ANTENNA_FITTED"`. Expect `I2C-03` `PASS`: 0 errors, `reads_on_air` `>= 30`, `lora_tx_fails` `0`, `lora_duty_pct` `<= 1.00`. `INFO` with `present: false` means that `U401` gave no answer and nothing was tested. This command has not run on a board yet: check the first record by hand.
5. With `J503` empty: `PY host/run_auto.py --port PORT --board <N> --u401-fitted` (a silent module is then `FAIL`; expect 23 passed checks) and `SLP-01` again (verify Ra-02 sleep current, F8; `lora_asleep` must be `true` in the line before sleep).

## 9. Records

1. Fill `results/board<N>/<YYYYMMDD>/measurements.md` (from template) and keep raw `*.jsonl` logs.
2. Update `RESULTS.md` (status matrix and board notes: `U101` marking, reworks, defects). Identify boards by number only: no MAC address, network name or serial port, and no raw log in a tracked file.
3. Update `PROCEDURE.md` / `TEST-PLAN.md` the same day with any defect or triage lesson found.
