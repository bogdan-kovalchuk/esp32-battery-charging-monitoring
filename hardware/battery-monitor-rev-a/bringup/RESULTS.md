# Bring-up results: battery-monitor rev-a

Three boards were assembled and tested on 2026-12-01 with one test-firmware build
(`build_date` `Dec  1 2026 12:54:10` in the firmware's `info` line on all three boards).

**Where the numbers come from.** They are summary values copied by hand from local bench logs. The logs
contain device identifiers and are not published, so the values cannot be checked from this
repository and nobody else has verified them. CI only compiles the firmware and runs host tests.

**Firmware changes since that build.** The firmware in `fw/` was changed afterwards: gauge
cut-off timer, `stop` during a running command, noise test under load, calibration check, I2C
scan on a blocked bus, I2C stress under a running scan, strapping pin check, Wi-Fi, BLE and load
verdicts, LoRa setup, GPIO matrix coverage, a voltage reading before the matrix and before every switch-on of
the gauge, `FAIL` for a stopped check, the LoRa transmit load (`I2C-03`) and the platform pin
(`espressif32` 6.12.0 instead of 6.13.0). The current version is compiled for the target but has not
run on a board, so the table below does not cover it. Rerun stage A before stage B.

## Status

| Stage | Board 1 | Board 2 | Board 3 |
|---|---|---|---|
| A: unattended checks over USB | **pass** | **pass** | **pass** |
| B: bench measurements (supply, button, voltmeter output, calibration, sleep current, 30-minute run) | **pending** | **pending** | **pending** |
| C: LoRa module `U401` (`LORA-01` to `LORA-05`, `I2C-03`) | **pending**, `U401` not fitted | **pending**, fitment not confirmed | **pending**, fitment not confirmed |

Stage A means the two suites `all_auto` and `all_ext`. The other steps of section 3 of the
procedure (pin probes, `coexist`, software reset, timed sleep and wake) have no result recorded
here.

## Stage A in numbers

The verdicts are those of the build of 2026-12-01.

| Check | Limit | Board 1 | Board 2 | Board 3 |
|---|---|---|---|---|
| Automatic suite `all_auto` (pass / fail / informational) | 0 fail | 20 / 0 / 3 | 20 / 0 / 3 | 20 / 0 / 3 |
| Extended suite `all_ext` (pass / fail) | 0 fail | 7 / 0 | 7 / 0 | 7 / 0 |
| GPIO bridge matrix `GPIO-02` (26 driven pins, 31 pins observed) | 0 bridges | 0 | 0 | 0 |
| Pull check of unconnected pins `GPIO-03` | all pass | 17 of 17 | 17 of 17 | 17 of 17 |
| ADS1115 idle noise `ADC-02` (100 samples) | 1.0 LSB rms | 0.099 LSB rms | 0.496 LSB rms | 0.237 LSB rms |
| I2C stress `I2C-02` (15 s, reads between Wi-Fi scans) | 0 errors | 975 reads, 0 errors | 975 reads, 0 errors | 975 reads, 0 errors |
| LoRa probe `LORA-01` (SX1278 version register, expected `0x12`) | informational | `0x00` | `0x00` | `0x00` |

Limits of these verdicts in that build:

- `I2C-02`: the Wi-Fi scan blocked the loop, so the reads ran between scans and not during one.
  Reads during a scan (the criterion of the test plan) are still to be shown.
- `RF-01` and `RF-02` would also have passed with nothing received or with a failed BLE scan, and
  `load` did not check the temperature rise. The observed values are not recorded here.
- `GPIO-02` drove the LoRa signal pins because the module gave no answer. The current firmware
  does so only after the operator confirms that `U401` is absent.

The suite totals are quoted as the firmware's own summary lines (`SUMMARY` and `EXT_SUMMARY`)
print them. The summary counts results per test routine in `fw/src/cli.cpp`, not per log
line: for example the flash routine prints `MEM-01` (pass) and `MEM-02` (informational).
Counting the raw result lines of a log therefore gives other totals.

## Board notes

- **Board 1:** LEDs `D501` and `D502` were fitted reversed and stayed dark under `led blink`.
  Both were resoldered on 2026-12-01 and then blinked. `U401` is not fitted.
- **Board 2:** no rework. `D502` was confirmed with `led alert on`, because the result of the blink
  test was uncertain. `U401` gave no SPI response (`0x00`); check whether it is fitted before stage C.
- **Board 3:** no rework. `U401` gave no SPI response (`0x00`); check whether it is fitted
  before stage C.

Stage B and C rows are added here after the bench session, following
[`plan/PROCEDURE.md`](plan/PROCEDURE.md).
