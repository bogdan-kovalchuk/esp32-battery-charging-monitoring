# Bring-Up Test Plan: `battery-monitor rev-a`

**Target hardware:** `battery-monitor rev-a`, hand-assembled board (`battery-monitor-rev-a.kicad_pcb`, 4L 62 x 50 mm, 62 BOM refs, all top-side)
**MCU module:** `U201` ESP32-S3-WROOM-1-N16R8 (16 MB Quad SPI flash, 8 MB Octal SPI PSRAM – PSRAM **not** initialised per F1)
**ADC:** `U301` TI ADS1115IDGSR (16-bit I2C ADC at `0x48`, `ADDR = GND`, `AIN0` = `VBAT_FUSED / 23.0`)
**LoRa module:** `U401` Ai-Thinker Ra-02 433 MHz (SX1278) – **not part of the initial bring-up** (soldering stage 7 deferred; `LORA-01..05` run after `U401` is soldered)
**Role of this document:** Reference specification per test ID (method, pass criterion, primary source) for every assembled board. The step-by-step run order is in `plan/PROCEDURE.md`. Test IDs are aligned with `production/03-documentation/ASSEMBLY-NOTES.md` (tests B1–B17, firmware obligations F1–F11).

---

## 1. Test Classification, Bench Constraints, and Safety Rules

### 1.1 Classification Legend
- **Execution Mode:**
  - `AUTO`: Executed by test firmware and/or host Python script over USB (`J201`) with no manual probing or switching during the test.
  - `OWNER`: Requires physical owner action (power adjustment, cable orientation, jumper wire, multimeter/logic analyzer probing, or pad shorting).
  - `OPTIONAL`: Requires optional external modules/equipment (voltmeter module, >30 V supply, oscilloscope), carries elevated hardware risk (reverse polarity, fuse blow), or is deferred.
  - `DEFERRED-LORA`: Cannot run until `U401` (Ra-02) is soldered; included here so that the kit covers the full bring-up.
- **Eligibility tags:**
  - **[NO-JUMPER / NO-EXT]**: Runs with zero jumper wires and zero external modules, only the USB-C cable (`J201`) and 12 V supply on `J101`.
  - **[SERIES-LEAD]**: Needs the ammeter in series with the `+` supply lead to `J101` pin 1 (`PWR-03`, `SLP-01`).
  - **[JUMPER]**: Needs a temporary wire/tweezers short on `J504` (`BTN-01`, `BTN-02`), `C204` (`RST-03`), or `R202` (`RST-04`).

### 1.2 Hardware Baseline & Known Unchecked As-Built Items (Board 1)
From `production/03-documentation/ASSEMBLY-NOTES.md`:
1. **`U401` (Ra-02) not fitted yet:** `GPIO11` (MOSI), `GPIO12` (SCK), `GPIO13` (MISO), `GPIO14` (DIO0), `GPIO15` (RST), and `GPIO21` (DIO1) are floating on the PCB. `GPIO10` (NSS) is pulled HIGH to `+3V3` by `R401` (10 kOhm) if `R401` is fitted.
2. **`U101` marking to verify (`C3801S` vs `C3801F`/`C801FS`):** Both the `SDDAR` (PFM) and the `FSDDAR` (forced PWM) variant fit the footprint. Both regulate `+3V3` properly, but forced PWM draws ~1–6 mA in deep sleep instead of ~40 uA. Check top marking visually in `PWR-01` and confirm via `SLP-01`.
3. **No hardware `RESET` or `BOOT` buttons.** Recovery points are `C204` pads for reset (`EN` = pad 1 at `(9.5, 11.3)`, `GND` = pad 2 at `(9.5, 9.7)`) and `R202` pad 2 for download mode (`BOOT = GPIO0` at `(48.8, 15.0)` – pad 1 next to it is `+3V3`, never bridge pads 1 and 2 of `R202`).
4. **Always-on voltage divider (F5):** `R304` (220 kOhm 0.1%) + `R305` (10 kOhm 0.1%) draw `V_BAT / 230 kOhm` continuously (~52 uA at 12 V, ~104 uA at 24 V).

### 1.3 Bench Safety Rules (Mandatory)
1. **No current-limited lab PSU / no standalone oscilloscope:** Owner bench uses a 12 V 1.5 A router PSU (plus LM2596 module when lower voltages like 6 V are needed) and an **ANENG AOS03** multimeter. **Always verify polarity at `J101`** (square pad = `BAT +`, round pad = `BAT -`) with the DMM before powering on.
2. **ANENG AOS03 meter jack rule:** No jack detection. Mode key (`F1 = V`, `F3 = A`, `F4 = mA`) must match the jack (`V`, `10A`, `mA`). Always start current measurements on the `10A` jack; use the `mA` jack (250 mA fuse) **only** for idle and deep-sleep currents that the `10A` jack has shown to be below 100 mA, and end a sleep test on it by unplugging the supply, not by the timer wake. Never run `load` on the `mA` jack. Put the red lead back into `V` immediately after current work.
3. **USB is NOT a power input (B15):** `VBUS_USB` feeds only `U203` pin 5. Always power `J101` first, then plug USB-C (`J201`).
4. **Never touch `GPIO35`, `GPIO36`, `GPIO37`:** Internally connected to the 8 MB Octal SPI PSRAM on `U201` (N16R8).
5. **`GAUGE_EN` voltage limit (F6):** Never assert `GAUGE_EN` (`GPIO38`) with a voltmeter module connected above `30.0 V`. Test firmware refuses `gauge on` if ADS1115 reads `> 30.0 V` (the higher of the calibrated and the uncalibrated value), `< 4.5 V` or not at all. A timer ends the on-window after 20 s independently of running commands. The voltage is rechecked every 0.5 s while the command line is idle and on each ADC reading of a running command; a command that reads no ADC (for example `btn_watch`) leaves only the 20 s limit, so never raise the supply while the gauge is on. **Remove the voltmeter from `J503` before `all_auto`, `gpio_matrix` and `pinprobe`:** they switch neighbouring pins, and a solder bridge to `GPIO39` can raise `GAUGE_EN` for a short time without the 20 s timer. The matrix and `pinprobe 38` take a new voltage reading first and are refused above `30.0 V`; without a usable reading they need the token `J503_OPEN` (nothing connected to `J503`). The reading is taken once, so this remains a risk of the hardware when the supply rises during the test.
6. **Logic analyzer isolation:** USB-powered from the laptop only; never connect to mains-referenced circuits; never probe nodes above 5 V (`VBAT_FUSED`, `VIN_PROT`, `V_GAUGE`, `GAUGE_SENSE` are at battery voltage – **logic analyzer is for 3.3 V logic only**, never touch `J101` or `J503` pins 1/3 with the logic analyzer!).
7. **LoRa TX safety (after `U401` is fitted):** Never transmit without a 433 MHz antenna on `U401` U.FL. The two transmitting commands (`lora_tx_low`, `i2c_stress`) need the explicit `ANTENNA_FITTED` token and use `+2 dBm` at `433.92 MHz`. `i2c_stress` limits its own duty cycle to `<= 1 %`; `lora_tx_low` sends one packet of about 40 ms, so leave at least 5 s between two calls.

### 1.4 Reference Firmware Commands (`fw/src/cli.cpp`)
Every output line is one JSON record `{"test":"...","result":"PASS|FAIL|INFO","data":{...}}`. Send via `host/setpat.py` or `host/hold.py` (DTR/RTS low, no reset). Test IDs without a command below (`PWR-*`, `USB-*`, `MCU-01`, `RST-02`, `RST-03`) are bench checks without a firmware record; `ADC-04`, `GAUGE-01` and `GAUGE-03` are judged by the owner from meter readings.

| Test IDs | Commands |
|---|---|
| Full automatic / extended suites | `all_auto [U401_ABSENT] [J503_OPEN]`, `all_ext` (unattended deep check: ADS1115 linearity/Wi-Fi delta, `GAUGE_EN` cross-talk, SoftAP, RNG/TLS heap, I2C stress, load), `help`, `info`, `stop` (`GAUGE_EN` and LEDs off, `LORA_RST` released; also ends a running command and suite. Commands that run for seconds check for it at least every 0.1 s, a short one finishes first, within about 1 s; a radio driver step such as starting Wi-Fi is not interrupted) |
| `RST-01`, `MCU-02..05` | `info`, `sw_reset`, `cores`, `temp`, `wdt_check`, `bod_info`, `sys_crypto` |
| `MEM-01..02` | `flash_test` |
| `GPIO-01..03`, `RST-04` | `gpio_idle`, `gpio_matrix [U401_ABSENT] [J503_OPEN]`, `odtest <8\|9\|10>`, `pinprobe <pin>`, `pinprobe 38 J503_OPEN` |
| `I2C-01..02` | `i2c_idle`, `i2c_recover`, `i2c_scan`, `i2c_stress [s]` |
| `I2C-03` (after `U401` fitted) | `i2c_stress <s> ANTENNA_FITTED` |
| `ADC-01..06` | `ads_read [n]`, `ads_noise [n]`, `ads_noise <n> LOAD`, `ads_cal <v_dmm>`, `ads_diag`, `ads_wifi_delta` |
| `GAUGE-01..05` | `gauge <on\|off\|pulse>` (refuses if `V_bat > 30.0 V`), `ads_gauge_check` |
| `BTN-01..02` | `btn_read`, `btn_watch [s]`, `sleep_btn [s]` |
| `LED-01..02` | `led <status\|alert\|both> <on\|off\|blink>` |
| `RF-01..04`, `THM-01`, `SLP-01`, `LNG-01` | `wifi_scan`, `ble_scan [s]`, `ap_test`, `load [s]`, `coexist [s]`, `sleep [s]`, `long [min]` |
| `LORA-01..05` (after `U401` fitted) | `lora_id`, `lora_reset_test`, `lora_cad`, `lora_rssi [s]`, `lora_rssi <s> WIFI_LOAD`, `lora_sweep`, `lora_tx_low ANTENNA_FITTED` |

---

## 2. Master Execution Order

1. **Phase 0 – Pre-Power Inspection & Safety (unpowered, DMM):**
   - `PWR-01` part A (visual orientation + rail resistance + `D101`/`D102` diode checks + `GAUGE-01` pre-power `B13` check).
2. **Phase 1 – First Power, USB & First Proof (12 V on `J101`, then USB-C):**
   - `PWR-01` part B (`VIN_PROT`, `+3V3`, `EN`) -> `PWR-03` blank-flash current (if series break fitted) -> `PWR-02` (USB-only isolation) -> `USB-01` -> `MCU-01` -> flash test firmware -> `LED-01` & `LED-02` blink proof.
3. **Phase 2 – Automatic Test Suite (operator over USB, no jumpers):**
   - `all_auto`: `RST-01`, `RST-04` (auto), `MCU-02..05`, `MEM-01..02`, LED blink (visual, record `LED-BOTH`), `GPIO-01..03`, `GPIO-OD` (`odtest 8/9`), `I2C-01`, `ADC-01`, `ADC-02`, `ADC-06`, `BTN-01` (idle), `LORA-01` (informational without `U401`; with it also `LORA-02` and `LORA-03`), `RF-01`, `RF-02`.
   - `all_ext`: `ADC-06`, `ADC-05`, `GAUGE-05`, `RF-04`, `MCU-05`, `I2C-02` (15 s), `THM-01` (20 s).
   - `ads_noise 100 LOAD`: `ADC-02` under load (B9).
4. **Phase 3 – Interactive Owner Bench Session (DMM + single jumper, no rewiring):**
   - `LED-01..02` -> `GAUGE-01..02` (`J503` off/on/sense) -> `BTN-01..02` (`J504` jumper & deep-sleep wake) -> `ADC-03` (DMM vs ADS1115 at 12 V, optional 6 V via LM2596) -> `PWR-01` loaded (`+3V3` under `load 60`) & `THM-01` -> `USB-01` (180 deg flip) -> `PWR-05` (hot plug x5) -> `USB-02` (host off / hibernate) -> `RST-03` (manual `C204` reset) -> `RST-04` (manual `R202` download mode).
5. **Phase 4 – Supply Current & Deep Sleep (series ammeter in `J101` `+` lead):**
   - `PWR-03` (idle, `load 60`, `gauge on`) -> `SLP-01` (deep sleep 120 s on `mA` jack; also confirms `U101` PFM vs forced PWM).
6. **Phase 5 – Endurance & Optional / Deferred Tests:**
   - `LNG-01` (`long 30` unattended) -> optional `PWR-04` (6 V / 24 V sweep), `GAUGE-03` (connected voltmeter module, B6/B7), `GAUGE-04` (30.5 V lockout B16; B17 skip unless sacrificial), `PWR-06` (reverse polarity B4, last & optional).
   - **After `U401` (Ra-02) is soldered:** `LORA-01..05` + `I2C-03` (B14) + re-run `GPIO-01..02` + `SLP-01` (verify Ra-02 sleep current).

Open items not measurable with the current bench instruments (need oscilloscope or >30 V lab PSU): `+3V3` short-burst droop at `U201` pad 2 (B1), `U101` VIN/SW/output switching ripple at 388 kHz (B10/B11), `D102` transient overshoot at 29.5 V hot plug (B3).

---

## 3. Detailed Test Specifications

### Block 1: Power Path (`PWR-01`..`PWR-06`)

#### `PWR-01` – Pre-Power Orientation, Diode Checks, and Static Rail Verification
- **Block:** Power input & buck (`J101`, `F101`, `D101`, `D102`, `C101..C107`, `U101`, `R101..R103`, `L101`, `TP102`, `TP103`, `U202`, `R201`, `C204`)
- **Type:** `OWNER` | **[NO-JUMPER / NO-EXT]**
- **Purpose:** Catch reversed diodes, rotated symmetric ICs, and rail shorts before applying power; then confirm `VIN_PROT`, `+3V3`, and `EN` at 12 V input.
- **Method:**
  - **Part A (unpowered):**
    1. Visual inspection under magnification: `D101` and `D102` cathode bands both toward the **right** (`VIN_PROT`); `C101` `+` pad toward the **right** (`VIN_PROT`); pin-1 dots on `U101` (HSOIC-8), `U202` (SOT-23-6), `U203` (SOT-23-6), `U301` (TSSOP-10); `D501`/`D502` cathodes toward the **left** (`GND`); record `U101` top marking (`C3801S` vs `C3801F`/`C801FS`).
    2. Resistance to `GND` (`TP103`): `VBAT_FUSED` (`F101` pad 2), `VIN_PROT` (`C101` `+`), and `+3V3` (`TP102`) -> high and rising (capacitors charging; no short).
    3. Diode mode (`D102` check): red probe on `C101` `+` (`VIN_PROT`), black on `TP103` (`GND`) -> **OL** (or > 1.5 V). Reading ~0.5–0.7 V means **`D102` is reversed** -> STOP and fix before powering (otherwise `F101` blows immediately).
    4. Diode mode (`D101` check): red probe on `F101` pad 2 (`VBAT_FUSED`), black on `C101` `+` (`VIN_PROT`) -> **~0.20–0.45 V** (Schottky forward drop); reversed leads -> **OL**.
    5. `GAUGE-01` pre-power check (`B13`): `J503` pin 1 (`V_GAUGE`) and pin 3 (`GAUGE_SENSE`) to pin 2 (`GND`) -> no short (pin 3 sees `R512` 10 k + `R304/R305` 230 k to GND, so > 200 kOhm); `Q501` pin 1 (`GAUGE_GATE`) to `GND` -> `> 1 MOhm` (charging).
  - **Part B (powered, 12 V router PSU on `J101`):**
    1. Measure router PSU open-circuit voltage and polarity (`11.5–13.0 V`).
    2. Connect to `J101` (`+` to square pad `BAT +`, `-` to round pad `BAT -`) with PSU unplugged from mains, then plug PSU in.
    3. Touch-check `U101`, `D101`, `D102`, `L101`, `U201` for heat.
    4. Measure DC voltage relative to `TP103` (`GND`): `VIN_PROT` (`C101` `+`), `+3V3` (`TP102`), `EN` (`C204` pad 1, lower pad at `(9.5, 11.3)`).
- **Pass Criterion:**
  - Part A: all orientations match `assembly-top.pdf`; `D102` diode test = OL; `D101` forward = 0.20–0.45 V; no rail short.
  - Part B: `VIN_PROT` = `V_in - 0.25..0.55 V` (D101 drop at light load); `+3V3` = **3.22–3.45 V** (nominal 3.318 V, `ASSEMBLY-NOTES.md` Stage 1); `EN` >= **2.48 V** (typ ~3.3 V); no component hot; `D501`/`D502` dark.
- **Primary Source:** `ASSEMBLY-NOTES.md` Stage 1, B13; `LMR38010` SNVSC73B; `ESP32-S3-WROOM-1` Table 6-2/6-3.

#### `PWR-02` – USB-Only Supply Isolation (No Back-Powering)
- **Block:** USB / power isolation (`J201`, `U203`)
- **Type:** `OWNER` | **[NO-JUMPER / NO-EXT]**
- **Purpose:** Verify USB `VBUS` does not back-power `+3V3` or `VIN_PROT` (`ASSEMBLY-NOTES.md` Stage 3, B15).
- **Procedure:** Disconnect `J101`, wait 10 s for `C101` to discharge, plug USB-C cable into `J201` and laptop. Measure `+3V3` (`TP102`) and `VIN_PROT` (`C101` `+`) vs `TP103` (`GND`). Check Windows Device Manager.
- **Pass Criterion:** `+3V3 <= 0.1 V`, `VIN_PROT <= 0.1 V`, LEDs dark, no `VID_303A&PID_1001` serial port appears.

#### `PWR-03` – Input Supply Current at 12 V (Blank Flash, Idle, Loaded, Gauge On)
- **Block:** Power path (`J101`, `F101`, `D101`, `U101`, `U201`, `Q501/Q503`)
- **Type:** `OWNER` | **[SERIES-LEAD]**
- **Purpose:** Catch partial shorts, leaky parts, or buck faults using the only current indicator on the bench.
- **Procedure:** Insert ANENG AOS03 in series with `J101` `+` lead (**10A jack, mode F3 = A** first; `mA` jack only for idle once confirmed < 100 mA). Measure at 12 V:
  1. Blank flash (fluctuating as ROM boot-loops). **Stop** if steady `> 100 mA` at 12 V (~1.2 W) or anything heats up.
  2. Test firmware idle (CLI idle, 240 MHz, Wi-Fi/BLE off, LEDs off, gauge off).
  3. Under `load 60` (dual-core + Wi-Fi scans) – record average and Max on 10A jack.
  4. With `gauge on` (no voltmeter module connected) – verifies `Q503` gate-sink current (~0.1 mA) adds negligible draw.
- **Pass Criterion:**
  - Blank flash: roughly `10–40 mA` at 12 V, fluctuating (buck converts 3.3 V current by ~0.32x).
  - Idle: `8–30 mA` at 12 V (expected ~12–20 mA at 240 MHz idle).
  - `load 60`: `< 100 mA` average at 12 V (DMM misses sub-ms Wi-Fi TX peaks).
  - `+3V3` at `TP102` during `load 60` stays within `3.22–3.45 V` (drop `< 50 mV` from idle).

#### `PWR-04` – Multi-Voltage Input Sweep (6 V, 12 V, optional 24 V)
- **Block:** Power path (`U101` LMR38010 4.2–80 V)
- **Type:** `OPTIONAL` / `OWNER` | **[NO-JUMPER / NO-EXT]**
- **Purpose:** Verify buck regulation across the nominal 6–24 V battery range.
- **Procedure:** Feed `J101` with 6.0 V (LM2596 trimmed from 12 V PSU), 12 V (router PSU), and optionally 24 V (battery/supply). Measure `+3V3` (`TP102`) at each voltage and run `ads_read` (pairs with `ADC-03`).
- **Pass Criterion:** `+3V3` stays in `3.22–3.45 V` at all tested input voltages; USB stays stable.

#### `PWR-05` – Hot-Plug & Power-Cycle Stability
- **Block:** Input protection, buck, supervisor (`F101`, `D101`, `D102`, `C101`, `U101`, `U202`)
- **Type:** `OWNER` | **[NO-JUMPER / NO-EXT]**
- **Purpose:** Verify clean startup and no reset loops on repeated power-ups (bench-safe subset of B3).
- **Procedure:** Operator runs `PY host/watchboot.py PORT 240`. Owner power-cycles the 12 V PSU 5 times (unplug mains 10 s, plug in 10 s) while USB stays connected.
- **Pass Criterion:** 5/5 enumerations, every boot reports `reset_reason: POWERON`, monotonic uptime, no brownout or reset loop. (Full B3 29.5 V x20 hot-plug with alligator clips is `OPTIONAL` when a 29 V supply is available.)

#### `PWR-06` – Reverse-Polarity Protection (`OPTIONAL`, Run Last)
- **Block:** `D101` (B1100), `R304/R305/R307`, `R512`
- **Type:** `OPTIONAL` / `OWNER`
- **Purpose:** Verify B4: reversed battery polarity is blocked by `D101` with no damage.
- **Procedure:** Unplug USB and all connectors (`J503`, `J504`). Apply `-12 V` (or `-29.5 V` per B4) to `J101` with ammeter (`mA` jack) in series for 60 s. Restore normal polarity and run `all_auto`.
- **Pass Criterion:** Board unpowered (`+3V3 <= 0.1 V`, `VIN_PROT <= 0.1 V`), reverse current `<= 0.10 mA` at -12 V (`<= 0.25 mA` at -29.5 V), normal operation afterwards. Source: `ASSEMBLY-NOTES.md` B4.

---

### Block 2: Reset, Supervisor & Strapping (`RST-01`..`RST-04`)

#### `RST-01` – Reset Reason Verification
- **Type:** `AUTO` | **[NO-JUMPER / NO-EXT]**
- **Procedure:** Read `info` after cold boot (`POWERON`), run `sw_reset` (`SW`), and check after `sleep` (`DEEPSLEEP`).
- **Pass Criterion:** Expected reset reasons reported. `UNKNOWN` immediately after a USB-JTAG port-open reset is `INFO`, not a fault. Brownout, panic and any watchdog reset are `FAIL`.

#### `RST-02` – Supervisor `U202` (TPS3808G33DBVR) Hold-Off
- **Type:** `AUTO` + `OWNER`
- **Purpose:** Confirm `U202` releases `EN` cleanly on power-up and causes no spurious resets during Wi-Fi TX bursts or button presses (B12).
- **Pass Criterion:** `EN` rises cleanly to `~3.3 V`; zero unexpected resets during `load 60`, `wifi_scan`, and 10 presses of `J504`.

#### `RST-03` – Manual Reset Recovery (`C204`)
- **Type:** `OWNER` | **[JUMPER]**
- **Purpose:** Verify buttonless reset recovery path (`ASSEMBLY-NOTES.md` Stage 3).
- **Procedure:** Briefly short `C204` pad 1 (`EN`, `(9.5, 11.3)`) to pad 2 (`GND`, `(9.5, 9.7)`) with fine tweezers for ~0.1 s. Check `info`.
- **Pass Criterion:** Chip resets cleanly, USB re-enumerates, `uptime_ms` resets to ~0.

#### `RST-04` – Strapping Pins & Manual Download Mode (`R202`)
- **Type:** `AUTO` + `OWNER` | **[JUMPER]**
- **Purpose:** Verify `GPIO0` pull-up (`R202` 10 kOhm) and buttonless ROM download recovery (`ASSEMBLY-NOTES.md` Stage 3).
- **Procedure:**
  - `AUTO` (record `RST-04` of `all_auto`): `GPIO0` must read `1` without a pull and with the internal pull-down (proves `R202` 10 kOhm to `+3V3` is connected to `U201` pad 27); the strapping pins `GPIO45` and `GPIO46`, which are not connected on the board, must read `0` with the internal pull-down after the internal pull-up has charged them. `pinprobe 0` repeats the `GPIO0` part.
  - `OWNER` (optional if auto-upload works): hold `R202` pad 2 (`BOOT`, right pad at `(48.8, 15.0)`) to `TP103` (`GND`) while pulsing `C204` reset (or powering on). **Do not bridge `R202` pad 1 (`+3V3`) to pad 2.** Run `esptool flash-id`.
- **Pass Criterion:** `RST-04` record `PASS` (`gpio0_with_pd` = `1`, `gpio45` = `gpio46` = `0`); manual download mode enumerates and `esptool` connects cleanly (`D501` yellow-green LED may glow in ROM download mode – F10, normal).

---

### Block 3: USB-C Native Interface (`USB-01`..`USB-03`)

#### `USB-01` – Enumeration, Flip & Full-Speed Flashing (B15)
- **Type:** `OWNER` + `AUTO` | **[NO-JUMPER / NO-EXT]**
- **Procedure:** Plug USB-C into `J201` (with 12 V on `J101`) over a 1 m cable. Run `esptool flash-id` and full PlatformIO upload. Flip USB-C plug 180 deg at `J201` and repeat upload.
- **Pass Criterion:** `VID_303A&PID_1001` enumerates in both orientations; both uploads succeed without touching `R202`/`C204` and verify hashes. Source: `ASSEMBLY-NOTES.md` B15.

#### `USB-02` – Host-Off / Hibernate Resilience
- **Type:** `OWNER` | **[NO-JUMPER / NO-EXT]**
- **Procedure:** Leave USB-C plugged in, hibernate laptop, power-cycle 12 V PSU, wait 60 s, wake laptop. Run `setpat.py PORT "info"` and a full upload.
- **Pass Criterion:** Board ran normally while host was off (`reset_reason: POWERON`, `uptime_ms` matches ~60+ s); upload succeeds without buttons.

#### `USB-03` – No-Reset Serial Control & HWCDC Boundary
- **Type:** `AUTO` | **[NO-JUMPER / NO-EXT]**
- **Procedure:** Send 5 consecutive `setpat.py PORT "info"` calls.
- **Pass Criterion:** `uptime_ms` increases monotonically across all 5 calls (zero unintended DTR/RTS resets); no stalled responses on 64-byte multiples.

---

### Block 4: MCU & Memory (`MCU-01`..`MCU-05`, `MEM-01`..`MEM-02`)

#### `MCU-01` – Chip ID, Flash Size & MAC Registration
- **Type:** `AUTO`
- **Procedure:** `PY -m esptool --port PORT --after no-reset flash-id`.
- **Pass Criterion:** `ESP32-S3 (QFN56)`, 16 MB Quad SPI flash (8 MB embedded PSRAM reported by esptool on N16R8). Record the MAC only in the local `measurements.md`; `RESULTS.md` names boards by number.

#### `MCU-02` – Dual-Core Execution & 240 MHz Clock
- **Type:** `AUTO` (`cores`)
- **Pass Criterion:** Core 0 and Core 1 both complete the workload with the same checksum; CPU frequency = 240 MHz.

#### `MCU-03` – Internal Temperature Sensor
- **Type:** `AUTO` (`temp`)
- **Pass Criterion:** Automatic verdict: `10–75 C` (sensor plausibility only). The operator compares the value with the expected `20–45 C` at idle and ~22 C room ambient.

#### `MCU-04` – Watchdog & Brownout Detector
- **Type:** `AUTO` (`wdt_check`, `bod_info`)
- **Pass Criterion:** Task WDT active and feedable; BOD enabled. The firmware reads only the enable bit: the ESP32-S3 has no threshold field in `RTC_CNTL_BROWN_OUT_REG`, so the threshold is not checked.

#### `MCU-05` – Hardware RNG & TLS Heap Headroom
- **Type:** `AUTO` (`sys_crypto`, part of `all_auto` & `all_ext`)
- **Pass Criterion:** 32 `esp_random()` draws are non-zero and unique; free heap `>= 90000` bytes and largest free block `>= 45000` bytes.

#### `MEM-01` – Flash NVS Read/Write/Verify
- **Type:** `AUTO` (`flash_test`)
- **Pass Criterion:** NVS write, read-back, verify, and cleanup pass with 0 errors (confirms NVS storage for ADS1115 calibration factor, F3).

#### `MEM-02` – PSRAM Policy Check (F1)
- **Type:** `AUTO` (`flash_test`)
- **Pass Criterion:** `INFO` – `psram_init: false` (build excludes `-DBOARD_HAS_PSRAM` per F1; `GPIO35–37` untouched).

---

### Block 5: GPIO Continuity & Bridge Matrix (`GPIO-01`..`GPIO-03`)

#### `GPIO-01` – Idle Pin States
- **Type:** `AUTO` (`gpio_idle`)
- **Purpose:** Verify external pull resistors and idle states of all connected GPIOs.
- **Pass Criterion:**
  - `GPIO0` (`BOOT`, `R202` 10k PU) = `1`
  - `GPIO5` (`BTN_USER`, `R501` 10k PD) = `0`
  - `GPIO8` (`I2C_SDA`, `R504` 4.7k PU) = `1`
  - `GPIO9` (`I2C_SCL`, `R505` 4.7k PU) = `1`
  - `GPIO10` (`LORA_NSS`, `R401` 10k PU) = `1`. The firmware always checks it: on a board without `R401` the check reports `FAIL`, so fit `R401` first or record this pin as the known cause
  - `GPIO38` (`GAUGE_EN`, `R508` 100k PD via `R509` 100k) = `0`
  - `GPIO40` (`LED_STATUS`), `GPIO41` (`LED_ALERT`) = `0` (driven LOW at boot)
  - Floating without `U401`: `GPIO11, 12, 13, 14, 15, 21` (not part of this check).

#### `GPIO-02` – Cross-Pin Bridge Matrix (31 ESP32-S3 GPIOs)
- **Type:** `AUTO` (`gpio_matrix`)
- **Prerequisite:** nothing connected to `J503` (rule 5 of section 1.3). Without a voltage reading that allows it, both `GPIO-02` and `GPIO-03` are `FAIL` with `refused` and no pin is driven.
- **Purpose:** Detect solder bridges that force a sampled ESP32-S3-WROOM-1 input away from its expected level, including between adjacent active and NC castellations such as `IO15<->IO16`, `IO8<->IO18`, `IO21<->IO47`, `IO38<->IO39`, `IO40<->IO39`, and `IO41<->IO42`.
- **Method:** The matrix monitors `GPIO0..18, 21, 38..48`. With `U401` confirmed absent by the operator (`gpio_matrix U401_ABSENT`, `all_auto U401_ABSENT`, `run_auto.py --u401-absent`) it drives 26 pins one at a time and samples the other 30. Without that confirmation and without a `U401` response it treats the module as possibly fitted: `GPIO13, 14, 15, 21` stay inputs and give no verdict, so 22 pins are driven and the other 26 of 27 are sampled. The field `u401` records which case ran. Pins without external pulls are driven HIGH and LOW. Pins with an external pull are driven opposite that pull. Floating inputs receive an internal pull opposite the drive level. The strapping pins `GPIO0, 3, 45, 46` and `GAUGE_EN` (`GPIO38`) remain inputs during stimulus. When `U401` responds, `GPIO13, 14, 15, 21` leave the stimulus set and the SX1278 is held in reset. Safe outputs are restored and I2C/SPI are marked for reinitialization.
- **Coverage limits:** USB `GPIO19, 20`, internal PSRAM `GPIO35, 36, 37`, and non-GPIO pads are outside the matrix. Pairs made up of two input-only pins receive no direct output stimulus. The selected drive levels can leave both inputs at their expected levels for a bridge between pins with opposing external pulls. Use `GPIO-03` and `odtest 8/9` for their separate NC pull and I2C line checks.
- **Pass Criterion:** 0 bridges detected.

#### `GPIO-03` – NC Pin Pull Isolation & Open-Drain / Pull-Resistor Probe
- **Type:** `AUTO` (`gpio_matrix` emits `GPIO-03` for all 17 NC GPIOs; `odtest 8`, `odtest 9` emit `GPIO-OD`; `pinprobe <pin>` emits `GPIO-PROBE`)
- **Purpose:** Catch NC pins shorted to a rail and I2C/NSS lines shorted to `+3V3` or `GND` (which `gpio_matrix` cannot see).
- **Pass Criterion:** All 17 NC pins read `1` with internal PU and `0` with internal PD; the `GPIO-OD` records of `odtest 8` and `odtest 9` have `not_low_when_driven` = `0` and `8us` = `0` (no sample still LOW 8 us after release).

---

### Block 6: I2C Bus & ADS1115 Battery Voltage Sensing (`I2C-01`..`I2C-03`, `ADC-01`..`ADC-06`)

#### `I2C-01` – I2C Bus Idle, Recovery & 400 kHz Scan (F7)
- **Type:** `AUTO` (`i2c_idle`, `i2c_recover`, `i2c_scan`)
- **Purpose:** Verify `U301` (ADS1115) soldering (`SDA=GPIO8`, `SCL=GPIO9`, `ADDR=GND` -> `0x48`) and 400 kHz bus operation (`ASSEMBLY-NOTES.md` Stage 4, F7).
- **Pass Criterion:** `SDA=1`, `SCL=1` idle; the recovery sequence (up to 9 clocks and a STOP) runs and the bus driver starts; the 400 kHz scan probes all 112 addresses and finds **exactly one: `0x48`**. After three bus errors in a row the scan ends with `FAIL` and `bus_blocked` = `true`.

#### `I2C-02` – I2C Bus Integrity Under Wi-Fi Load (B14 partial)
- **Type:** `AUTO` (`i2c_stress 15`)
- **Purpose:** Verify zero I2C NACKs or timeouts during active Wi-Fi TX/scanning (`ASSEMBLY-NOTES.md` B14; the part with simultaneous LoRa TX is `I2C-03`).
- **Pass Criterion:** >= 300 ADS1115 conversions while a Wi-Fi scan is running (`reads_in_scan`), at least one completed and no failed scan, no abort, **0 I2C errors**.

#### `I2C-03` – I2C Bus Integrity During Simultaneous Wi-Fi + LoRa TX (B14) – `[DEFERRED-LORA]`
- **Type:** `AUTO` (`i2c_stress 120 ANTENNA_FITTED`), only after `U401` is soldered and the 433 MHz antenna is on U.FL
- **Status:** the firmware part is compiled for the target and its decisions are unit-tested on the host; it has not run on a board.
- **Purpose:** Verify zero I2C NACKs or timeouts while a Wi-Fi scan runs and a LoRa packet is on air (`ASSEMBLY-NOTES.md` B14).
- **Method:** The `I2C-02` loop runs for 120 s (minimum 60 s). Between conversions the firmware starts non-blocking 12-byte packets (`+2 dBm`, `433.92 MHz`, SF7, 125 kHz, about 40 ms each) and takes the end of a packet from `DIO0`. A packet starts only when the airtime including it stays within 1 % of the time since the command started, so the first one follows after about 4 s and 120 s hold at most about 29 packets. A conversion counts as `reads_on_air` only when one scan and one packet cover it from start to end.
- **Pass Criterion:** All `I2C-02` criteria, `reads_on_air` `>= 30`, at least one packet sent, `lora_tx_fails` = `0`, `lora_duty_pct` `<= 1.00`.
- **No verdict without the module:** without the token nothing is transmitted and the command is `I2C-02`; a wrong token is refused (`FAIL`); without an answer from `U401` the record is `INFO` (`present: false`) and nothing runs.

#### `ADC-01` – ADS1115 Single-Shot Conversion & Nominal Reading (F4)
- **Type:** `AUTO` (`ads_read 10`)
- **Purpose:** Verify ADS1115 configuration (`OS=1`, `MUX=100b` AIN0-GND, `PGA=010b` +/-2.048 V, `MODE=1`, `DR=128 SPS`) and battery voltage calculation (`V_bat = raw * 62.5e-6 * 23.0`).
- **Automatic verdict (plausibility only):** every conversion completes within the 25 ms timeout, the raw reading is positive and non-saturated, `4.5 V < V_bat < 35 V`. It does not prove accuracy.
- **Accuracy criterion (operator, step 4.4 of the procedure):** `V_bat` matches the 12 V supply within `+/- 2.0 %` uncalibrated (covers 0.1% divider + 0.15% ADS1115 gain + ~0.2–0.4% RIN loading).

#### `ADC-02` – ADS1115 Noise Floor (B9)
- **Type:** `AUTO` (`ads_noise 100`, `ads_noise 100 LOAD`)
- **Purpose:** Verify `C301` (100 nF), `C302` (100 nF), `R307` (1 kOhm), and buck noise decoupling (`ASSEMBLY-NOTES.md` B9).
- **Procedure:** Take 100 consecutive single-shot conversions at 128 SPS (`FSR +/-2.048 V`) at idle (`ads_noise 100`, part of `all_auto`) and again under load (`ads_noise 100 LOAD`). `LOAD` keeps both cores busy and counts only samples that a running Wi-Fi scan covers completely. Compute RMS noise in LSB (`1 LSB = 62.5 uV` at AIN0 = `1.4375 mV` at battery).
- **Pass Criterion:** both records `PASS`: `rms_lsb <= 1.0`, 100 samples, 0 I2C errors; with `LOAD` also both load workers and all Wi-Fi scans completed (`load_ok`). `ADC-05` compares other conditions (access point plus scan) and has its own limit.

#### `ADC-03` – Multi-Point Accuracy & One-Point Calibration (B5)
- **Type:** `OWNER` + `AUTO` (`ads_cal <v_dmm>`, `ads_read 20`)
- **Purpose:** Verify linearity and calibrated accuracy against owner's DMM (`ASSEMBLY-NOTES.md` B5).
- **Procedure:** Measure `J101` (`BAT +` to `BAT -`) with DMM at 12 V, run `ads_cal <v_dmm>` to store one-point calibration factor in NVS, then check at 6 V (LM2596) and optionally 24 V / 29.5 V.
- **Pass Criterion:** Calibration factor within `0.985–1.015` (if outside, check `R304`/`R305` values!); post-calibration error `<= 0.5 %` across tested voltages (B5; note DMM accuracy on ANENG AOS03 is ~0.5% so compare within DMM tolerance). A value 5 % above the DMM reading must be refused: `FAIL`, `saved` = `false`, `active_factor` unchanged.

#### `ADC-04` – Divider & Series Resistor Sanity Check
- **Type:** `AUTO` + `OWNER`
- **Purpose:** Confirm `R304` (220 kOhm 0.1%), `R305` (10 kOhm 0.1%), and `R307` (1 kOhm) are the exact right parts and not swapped or open.
- **Pass Criterion:** Uncalibrated `V_AIN0 / V_J101` ratio = `0.04348 +/- 0.0005` (`1 / 23.0`); at 12.00 V, `ADC_AIN0` = `0.5217 V` (`raw` ~ `8348`). Compute the ratio from `v_ain0` of `ads_read 20` and the DMM voltage at `J101`: `0.0430–0.0440` passes. This is tighter than the `2 %` of `ADC-01`.

#### `ADC-05` – ADS1115 Stability Under Active Wi-Fi AP+STA Load
- **Type:** `AUTO` (`ads_wifi_delta`, part of `all_ext`)
- **Purpose:** Compare 50 ADS1115 samples with Wi-Fi OFF vs 50 samples taken *during* simultaneous SoftAP + async STA scan (matching product `config_portal.cpp` + `net_wifi.cpp`).
- **Pass Criterion:** SoftAP started, one scan covers all Wi-Fi samples and completes (`ap_and_scan_active`), no abort, 0 I2C errors, `|v_wifi - v_idle| <= 25 mV`, `rms_wifi_lsb <= 1.5 LSB`.

#### `ADC-06` – ADS1115 Self-Consistency Diagnostic (Registers, PGA Linearity, Data Rates, Nominal Bin)
- **Type:** `AUTO` (`ads_diag`, part of `all_auto` & `all_ext`)
- **Purpose:** Verify ADS1115 threshold defaults (`LO_THRESH=0x8000`, `HI_THRESH=0x7FFF`), PGA linearity (`+/-2.048 V` vs `+/-4.096 V` within `<= 0.30 %`), data-rate consistency (`8 SPS` vs 16-sample avg `860 SPS` within `<= 0.30 %`), and F3 nominal battery bin (`6V`/`12V`/`24V`).
- **Pass Criterion:** All register, PGA, and DR checks pass with 0 I2C errors.

---

### Block 7: LED Voltmeter Switch & Sense (`GAUGE-01`..`GAUGE-05`)

#### `GAUGE-01` – Off-State Isolation & Live Sense Pin (`J503`, B13)
- **Type:** `OWNER` | **[NO-JUMPER / NO-EXT]**
- **Purpose:** Verify `Q501` (SI2309CDS) stays fully OFF when `GAUGE_EN = 0`, and `J503` pin 3 (`GAUGE_SENSE`) connects to `VBAT_FUSED` through `R512` (10 kOhm).
- **Procedure:** With 12 V on `J101` and `gauge off`: measure `J503` pin 1 (`+` / `V_GAUGE`) and pin 3 (`SNS` / `GAUGE_SENSE`) relative to `J503` pin 2 (`GND`).
- **Pass Criterion:** `J503.1 <= 0.1 V` (Q501 off); `J503.3 = V_J101 +/- 0.1 V` (10 kOhm `R512` into 10 MOhm DMM drops ~0.1%).

#### `GAUGE-02` – High-Side Switch On/Off & Boot-Glitch Check
- **Type:** `OWNER` + `AUTO` (`gauge on`, `gauge off`)
- **Purpose:** Verify the full `GPIO38 -> R509/R508 -> Q503/R507 -> R506 -> Q501 -> F501 -> R511 -> J503.1` chain.
- **Procedure:**
  1. Operator runs `gauge on` (20 s bounded window). Owner measures `J503.1` vs `J503.2`.
  2. Operator runs `gauge off` (or wait for 20 s auto-off). Owner verifies `J503.1` drops back to `<= 0.1 V`.
  3. Watch `J503.1` with DMM (or logic analyzer on `GPIO38` – **NOT on `J503.1`**, which is 12 V!) during power-up, `sw_reset`, and USB upload.
  4. Operator runs `gauge on` and at once `load 30`. Owner verifies that `J503.1` drops 20 s after `gauge on`, before `load` ends.
  5. Operator runs `gauge on`, then `load 30`, then `stop` after a few seconds. Owner verifies that `J503.1` drops within 1 s of `stop`, not after the 20 s window.
  6. Operator runs `gauge on` and sends nothing else. Owner holds `R504` pad 2 (`I2C_SDA`, right pad at `(14.8, 24.5)`) to `GND` with tweezers for 2 s; never touch pad 1 (`+3V3`). Operator then runs `i2c_recover`. This checks that a failed ADC reading ends the on-window.
- **Pass Criterion:** `J503.1` = `VIN_PROT` (`V_J101 - 0.3..0.7 V` for D101 drop) when ON; `<= 0.1 V` when OFF and throughout power-up/reset/upload. Step 5: `STOP` record, `<= 0.1 V` within 1 s of `stop`. Step 6: `<= 0.1 V` within 1 s and a `GAUGE-04` `FAIL` record with `adc_read_failed_while_on` (expected here).

#### `GAUGE-03` – Connected Voltmeter Module Check (`OPTIONAL`, B6 & B7)
- **Type:** `OPTIONAL` / `OWNER`
- **Purpose:** Verify real 3-wire 0.28 in LED voltmeter operation and sense impedance (`ASSEMBLY-NOTES.md` Section 4.1, B6, B7).
- **Procedure:** Measure module sense input resistance (B7 -> if `<= 100 kOhm`, note `R512` 2.2 kOhm swap). Plug module into `J503` (red=1, black=2, yellow=3). Toggle `gauge on`/`off` 20 times (at 12 V now, and at 29 V when available).
- **Pass Criterion:** Display lights cleanly on `gauge on`, dark on `gauge off`, `F501` and `R511` intact, reading matches DMM after module trimmer adjustment.

#### `GAUGE-04` – Over-30 V Lockout (`B16`, F6) & Fault Fuse (`B17`) (`OPTIONAL`)
- **Type:** `OPTIONAL` / `OWNER`
- **Purpose:**
  - `B16` (F6): At `30.5 V` input, `gauge on` is refused by firmware (`J503.1 < 1 V`, `D502` red alert LED blinks). Testable when >30 V supply is available (a temporary lower threshold in the firmware exercises the same path at 12 V, but does not replace B16).
  - `B17`: Shorting `J503.1–2` intentionally blows `F501` (0.25 A) within 5 s while `R511` (4.7 R 2512 1 W) survives. **Do NOT run on a finished board unless intentionally testing with a spare `F501`.**

#### `GAUGE-05` – `GAUGE_EN` Cross-Talk on the ADS1115
- **Type:** `AUTO` (`ads_gauge_check`, part of `all_ext`)
- **Purpose:** Verify that switching `GAUGE_EN` does not disturb the ADS1115 reading or the I2C bus.
- **Method:** mean of 20 readings with the gauge off, on and off again. The gauge is switched on only after a separate new reading passes the lockout; the mean does not decide.
- **Pass Criterion:** `GAUGE_EN` stays on during the 20 samples, 0 I2C errors, the mean shifts by `<= 20 mV` with the gauge on and after it is off again. Above the 30 V lockout the check is skipped: it counts as `skip` and makes `EXT_SUMMARY` `INFO`.

---

### Block 8: External Wake Button (`BTN-01`..`BTN-02`)

#### `BTN-01` – External Button Voltage & Logic (`J504`, B12)
- **Type:** `OWNER` + `AUTO` (`btn_read`, `btn_watch 15`) | **[JUMPER]**
- **Purpose:** Verify `R510` (1 kOhm current limiter), `R501` (10 kOhm pull-down), and `GPIO5` input (`ASSEMBLY-NOTES.md` Section 4.2).
- **Procedure:**
  1. Unpressed: measure `J504.1` (`BTN_PULL`) and `J504.2` (`BTN_USER`) vs `TP103` (`GND`).
  2. Operator runs `btn_watch 15`. Owner shorts `J504.1–J504.2` 10 times with a jumper/tweezers (or momentary button), and measures `J504.2` while held closed.
- **Pass Criterion:** Unpressed: `J504.1` ≈ `+3V3` (~3.3 V), `J504.2 <= 0.1 V`, `btn_read` = `0`. Pressed: `J504.2` ≈ **`3.0 V`** (`3.3 * 10/11`), `btn_watch` counts all presses cleanly, **zero spurious resets** (B12).

#### `BTN-02` – Deep-Sleep External Wake (`EXT0` on `GPIO5`)
- **Type:** `OWNER` + `AUTO` (`sleep_btn 60`) | **[JUMPER]**
- **Purpose:** Confirm hardware wake from deep sleep via `J504` (active-high EXT0 on `GPIO5`).
- **Procedure:** Operator sends `sleep_btn 60` (USB drops). Wait 5 s, owner briefly shorts `J504.1–J504.2`. Wait for USB to re-enumerate and run `info`.
- **Pass Criterion:** Board wakes immediately upon shorting `J504`, reports `reset_reason: DEEPSLEEP` and `wakeup_cause: EXT0`.

---

### Block 9: Status & Alert LEDs (`LED-01`..`LED-02`)

#### `LED-01` – Status LED `D501` (Yellow-Green, `GPIO40`)
- **Type:** `OWNER` + `AUTO` (`led status on/off/blink`)
- **Pass Criterion:** `D501` (beside `STATUS` silk) lights bright yellow-green on `on`, blinks on `blink`, completely dark on `off`. (If dark, check `D501` cathode orientation – pad 1 left = `GND` – and `R502` 1 kOhm.)

#### `LED-02` – Alert LED `D502` (Red, `GPIO41`)
- **Type:** `OWNER` + `AUTO` (`led alert on/off/blink`)
- **Pass Criterion:** `D502` (beside `ALERT` silk) lights bright red on `on`, blinks on `blink`, completely dark on `off`. (If dark, check `D502` cathode orientation – pad 1 left = `GND` – and `R503` 1 kOhm.)

---

### Block 10: 2.4 GHz RF, Thermal, Deep Sleep & Endurance (`RF-01..04`, `THM-01`, `SLP-01`, `LNG-01`)

#### `RF-01` – Wi-Fi 2.4 GHz Scan
- **Type:** `AUTO` (`wifi_scan`)
- **Pass Criterion:** Finds >= 1 AP, so an access point must be in range (RSSI typically `-30..-85 dBm`), confirming `U201` RF front end and clear antenna keepout.

#### `RF-02` – BLE 2.4 GHz Scan
- **Type:** `AUTO` (`ble_scan 5`)
- **Pass Criterion:** Scan starts and completes (`>= 0` devices; typically >= 1 nearby BLE device).

#### `RF-03` – Wi-Fi + BLE Coexistence & Stress
- **Type:** `AUTO` + `OWNER` (`coexist 15`)
- **Method:** BLE advertising runs while Wi-Fi scans, ADS1115 readings and, with `U401` fitted, 1 s RSSI measurements alternate.
- **Pass Criterion:** Automatic: at least one ADC reading, 0 I2C errors, 0 failed Wi-Fi scans, 0 failed LoRa runs when `U401` answers, no abort. Operator: no `BOOT` record (no reset or brownout) in the capture.

#### `RF-04` – SoftAP + STA Mode
- **Type:** `AUTO` (`ap_test`, part of `all_ext`)
- **Pass Criterion:** The open test access point starts in `WIFI_AP_STA` mode, gets an IP address and one ADS1115 reading succeeds.

#### `THM-01` – Thermal Check Under Load
- **Type:** `AUTO` + `OWNER` (`load 60`)
- **Pass Criterion:** Automatic: both load workers start and stop, no abort, 0 I2C errors, at least one completed and no failed Wi-Fi scan, die temperature rise `< 20 C` from the start of the command. Owner: die temperature rise `< 20 C` over idle (typically `< 55 C` absolute); `U101`, `L101`, `D101` cool or mildly warm to touch (`< 50 C` at 12 V).

#### `SLP-01` – Deep-Sleep Standby Current (B2 & `U101` PFM Check)
- **Type:** `OWNER` + `AUTO` (`sleep 120`) | **[SERIES-LEAD]**
- **Purpose:** Verify low-power standby budget (`ASSEMBLY-NOTES.md` B2, F5) and confirm whether `U101` is PFM (`SDDAR`) or forced-PWM (`FSDDAR`).
- **Procedure:** Ammeter in series with `J101` `+` lead (start on `10A` jack -> confirm `0.00 A` during `sleep 120`, then power off, switch to `mA` jack `F4`, power on, run `sleep 120`). Check the timer wake (`DEEPSLEEP`) on the `10A` jack. On the `mA` jack wait 15 s into sleep, read the steady current and unplug the supply before the 120 s end.
- **Pass Criterion:**
  - With PFM `U101` (`LMR38010SDDAR`): **~0.09–0.15 mA** at 12 V (~50 uA U101/U201/U301 + 52 uA always-on divider `12 V / 230 kOhm`).
  - If `U101` is forced-PWM (`FSDDAR`): expect **~1–6 mA** -> record as `INFO` (as-built deviation, not a solder fault).
  - Anything `> 10 mA` in deep sleep is a `FAIL` (check `Q501` leakage, `U301` continuous mode, or flux/solder leakage).

#### `LNG-01` – 30-Minute Unattended Endurance
- **Type:** `AUTO` (`long 30`)
- **Purpose:** Confirm long-term stability of buck, MCU, USB-CDC, I2C/ADS1115, and Wi-Fi.
- **Procedure:** Run `PY host/hold.py PORT 1900 "long 30"` (every 60 s: `ads_read`, `temp`, `wifi_scan`, free heap, uptime).
- **Pass Criterion:** Automatic: 30/30 intervals complete, 0 I2C errors, 0 failed scans; a run ended by `stop` is `FAIL`. Log review before a pass is recorded: 0 resets, stable `v_bat`, no falling `free_heap` trend (the firmware sets no limit for these).

---

### Block 11: LoRa Ra-02 (`LORA-01`..`LORA-05`) – `[DEFERRED-LORA: U401 NOT FITTED]`

**Pre-solder check (can be done NOW before soldering `U401`):**
- Verify `U401` pad 3 reads `+3V3` (`3.22–3.45 V`) when powered, pads 1, 2, 9, 16 read `0 Ohm` to `TP103` (`GND`), and `R401` (10 kOhm), `C401` (10 uF), `C402` (100 nF) are fitted.
- Before soldering `U401`, inspect its underside for exposed copper over F.Cu tracks (`ASSEMBLY-NOTES.md` Stage 7; keep a photo with the local records).

**Tests to run immediately after `U401` (Ra-02) is soldered (with 433 MHz antenna on U.FL):**
- **`LORA-01` – SPI & Chip ID (`lora_id`):** Reads SX1278 `RegVersion` (`0x42`) == **`0x12`** over FSPI (`NSS=10, MOSI=11, SCK=12, MISO=13`).
- **`LORA-02` – Hardware Reset (`lora_reset_test`, F11):** Drives `GPIO15` LOW for >= 100 us, returns `GPIO15` to **input (high-Z, never driven HIGH)**, waits >= 5 ms. A register changed before the pulse must be back at its default (`reg_restored`) and `RegVersion == 0x12`.
- **`LORA-03` – Channel Activity Detection (`lora_cad`):** Starts one channel activity detection and requires `CadDone` on `DIO0` (`GPIO14`) within 100 ms. `activity_dio1` reports `DIO1` (`GPIO21`), which rises only when a LoRa signal is present, so a `PASS` does not prove the `DIO1` joint. Repeat `lora_cad` after another `lora_reset_test`: it passes only if the firmware sets the radio up again after a reset.
- **`LORA-04` – Passive RSSI, Band Sweep & Buck EMI (`lora_rssi 20`, `lora_rssi 20 WIFI_LOAD`, `lora_sweep`, B8):** The first two commands give the average noise floor at `433.92 MHz` when idle and only during Wi-Fi scans; `PASS` means that samples were taken (and scans completed). The operator compares the two `avg_dbm` values: B8 delta `<= 3 dB`. `lora_sweep` lists `433.1–434.7 MHz` as `INFO`.
- **`LORA-05` – Low-Power TX (`lora_tx_low ANTENNA_FITTED`):** Single packet at `+2 dBm`, `433.92 MHz`; `PASS` when the radio reports the packet as sent.
- **`I2C-03` – I2C during simultaneous Wi-Fi + LoRa TX (`i2c_stress 120 ANTENNA_FITTED`, B14):** see Block 6.
- **`SLP-01` again (F8):** the firmware puts the SX1278 into sleep mode before deep sleep and reports `lora_asleep`.
