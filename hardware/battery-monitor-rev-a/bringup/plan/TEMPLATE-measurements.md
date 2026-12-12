# Board <N> – owner measurements, <YYYY-MM-DD>

Copy this file to `results/board<N>/<YYYYMMDD>/measurements.md` and fill it while following `plan/PROCEDURE.md`.
Verdict: `PASS` / `FAIL` / `INFO` / `not done`.

Firmware build (from `info`): ______  Supply: ______ V  Meter: ANENG AOS03  serial port: ______
`U101` top marking: ______  `U401` (Ra-02) fitted?: NO / YES  `R401/C401/C402` fitted?: ______

## 1. Pre-power inspection and diode checks (unpowered)

| Step | Measured | Expected | Verdict |
|---|---|---|---|
| 1.0 Visual orientation (`D101/D102` bands right, `C101` `+` right, pin-1 `U101/U202/U203/U301`, `R208/R209` vertical, `D501/D502` cathodes left) | | matches `assembly-top.pdf` | |
| 1.1 Resistance to `TP103`: `VBAT_FUSED` / `VIN_PROT` / `+3V3` | | high & rising (`VBAT_FUSED` ~230 kOhm); no short | |
| 1.2 Diode `D102` (`C101` `+` red to `TP103` black) | | **OL** (NOT ~0.6 V!) | |
| 1.2 Diode `D101` (`F101.2` red to `C101` `+` black / reverse) | | 0.20–0.45 V / OL | |
| 1.3 `J503.1`–`J503.2` / `J503.3`–`J503.2` / `Q501` gate–`TP103` [B13] | | no short / >200 kOhm / >1 MOhm | |
| 1.4 Unpopulated `U401` pads clean (no bridges) | | clean | |

## 2. First power, USB, and first proof

| Step | Measured | Expected | Verdict |
|---|---|---|---|
| 2.1 PSU open-circuit voltage (`J101` polarity checked) | | 11.5–13.0 V | |
| 2.1 `VIN_PROT` (`C101` `+`) / `+3V3` (`TP102`) / `EN` (`C204.1`) | | `V_in - 0.25..0.55 V` / 3.22–3.45 V / >=2.48 V | |
| 2.1 Touch-check (`U101`, `D101`, `D102`, `L101`, `U201`) & LEDs | | cool; LEDs dark | |
| 2.2 Blank-flash current on `10A` jack (if break fitted) | | ~10–40 mA fluctuating, `< 100 mA` | |
| 2.3 USB-only isolation (`J101` off, USB in): `+3V3`, serial port [PWR-02] | | `<= 0.1 V`, no serial port | |
| 2.4 USB enumeration with 12 V ON: serial port | | `VID_303A&PID_1001` | |
| 2.5 `esptool flash-id`: chip / flash / MAC (keep this filled sheet local) | | ESP32-S3, 16 MB quad | |
| 2.6 First PlatformIO upload | | `SUCCESS`, hashes verified | |
| 2.7 First proof: `D501` (`STATUS` green) & `D502` (`ALERT` red) blink | | both blink cleanly | |

## 3. Automatic suite

| Run | File | PASS / FAIL / INFO | Notes (failures, reworks) |
|---|---|---|---|
| first | | | |
| final | | expect 0 FAIL | |
| `ads_noise 100 LOAD` (B9) | | `PASS`, `rms_lsb` ______ (limit 1.0) | |

Reworks done (part, symptom, how found):

## 4. Owner session A (multimeter + single jumper)

| Step | Measured | Expected | Verdict |
|---|---|---|---|
| 4.1 `D501` (`STATUS`) on/off; `D502` (`ALERT`) on/off | | lit / dark | |
| 4.2 `J503.1` (`+`) with `gauge off` / `gauge on` / `gauge off` | | `<=0.1 V` / `VIN_PROT` / `<=0.1 V` | |
| 4.2 `J503.1` after `gauge on` followed at once by `load 30` | | `<=0.1 V` from 20 s on, while `load` runs | |
| 4.2 `J503.1` after `stop` during `load 30` | | `<=0.1 V` within 1 s | |
| 4.2 `J503.1` with `R504` pad 2 held to `GND` | | `<=0.1 V` within 1 s, `adc_read_failed_while_on` | |
| 4.2 `J503.3` (`SNS`) with `gauge off` | | `~V_J101` | |
| 4.2 `J503.1` during `sw_reset` | | stays `<= 0.1 V` | |
| 4.3 `J504.1` / `J504.2` unpressed | | `~3.3 V` / `<= 0.1 V` | |
| 4.3 `J504.2` pressed; `btn_watch` count (10 presses, 0 resets) [B12] | | `~3.0 V`; 10/10, 0 resets | |
| 4.3 `sleep_btn 60` wake on `J504` short | | `DEEPSLEEP` / `EXT0` | |
| 4.4 DMM `V_J101` vs uncalibrated `ads_read 20` | | error `<= 2.0 %` | |
| 4.4 Ratio `v_ain0 / V_J101` [ADC-04] | | `0.0430–0.0440` | |
| 4.4 `ads_cal` factor (and optional 6 V check) | | `0.985–1.015` (error `<= 0.5 %`) | |
| 4.4 `ads_cal` with a value 5 % too high | | `FAIL`, `saved: false`, factor unchanged | |
| 4.5 `+3V3` (`TP102`) idle / lowest under `load 60` | | 3.22–3.45 V, drop `< 50 mV` | |
| 4.5 `load 60`: `THM-01` verdict / I2C errors / `workers_ok` / scans failed / die temperature rise / touch-check | | `PASS`, 0 errors, `true`, 0, `< 20 C`, cool/warm | |
| 4.6a Upload, USB-C flipped 180 deg | | `SUCCESS` | |
| 4.6b Hot plug x5: reset reasons | | 5/5 `POWERON` | |
| 4.6c Host off (hibernate): reset reason, uptime, upload | | `POWERON`, uptime matches, OK | |
| 4.6d Manual reset via `C204` short | | clean reset | |

## 6. Supply current & deep sleep (12 V, series ammeter)

| State | Jack / mode | Measured | Expected | Verdict |
|---|---|---|---|---|
| Idle | `10A` / `A` | | `8–30 mA` | |
| `load 60` | `10A` / `A` | | `< 0.10 A` | |
| `gauge on` (no load) | `10A` / `A` | | ~idle (+0.1 mA) | |
| `sleep 120` (coarse) | `10A` / `A` | | `0.00 A` | |
| After timer wake | `10A` / `A` | | idle returns, `DEEPSLEEP` | |
| `sleep 120` (precise, supply unplugged before the wake) | `mA` / `mA` | | PFM `0.09–0.15 mA`; PWM `1–6 mA` (`INFO`) | |

## 7–8. Optional & deferred LoRa

| Step | Done? | Result |
|---|---|---|
| 7.1 `long 30` (30-min endurance) | | |
| 7.2 Connected voltmeter module (`J503`, B6/B7) | | |
| 7.3 24 V / 30.5 V lockout (B5/B16) | | |
| 7.4 Reverse polarity (B4, optional, last) | | |
| 8.3 `U401` Ra-02 soldered: `LORA-01..05`; `lora_rssi 20` idle / `WIFI_LOAD` average (B8, delta `<= 3 dB`) | | |
| 8.4 `I2C-03` (`i2c_stress 120 ANTENNA_FITTED`, B14): errors / `reads_on_air` / duty cycle | | |
| 8.5 `all_auto` with `--u401-fitted` and `SLP-01` again (`lora_asleep` = `true`) | | |
