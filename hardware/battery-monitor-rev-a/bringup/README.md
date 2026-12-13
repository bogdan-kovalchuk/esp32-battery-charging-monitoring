# Bring-up kit for battery-monitor rev-a

Test firmware, host scripts and a test plan for the first power-up of a hand-assembled
`battery-monitor rev-a` board (ESP32-S3-WROOM-1-N16R8, ADS1115, optional Ra-02 LoRa module).
The firmware speaks a JSON-line command line over USB; the host scripts drive it, and
`run_auto.py` saves the log of a suite.

Status: the owner reports that stage A (the suites `all_auto` and `all_ext`) passed on three
boards on 2026-12-01 with an earlier build of this firmware; the raw logs are not published.
Later changes to the firmware are compiled for the target but have not run on a board. Stage B
(bench measurements) and stage C (LoRa module) are pending. See [`RESULTS.md`](RESULTS.md).

## Layout

| Path | Content |
|---|---|
| [`RESULTS.md`](RESULTS.md) | Status matrix and per-board notes |
| [`plan/PROCEDURE.md`](plan/PROCEDURE.md) | Run order for one board (steps 0 to 8, probe points, stop rules) |
| [`plan/TEST-PLAN.md`](plan/TEST-PLAN.md) | Test IDs with method and pass criterion |
| [`plan/TEMPLATE-measurements.md`](plan/TEMPLATE-measurements.md) | Blank bench sheet that matches the procedure |
| `fw/` | PlatformIO test firmware (one image for all boards) |
| `host/` | Python runners: `run_auto.py`, `setpat.py`, `hold.py`, `watchboot.py`; verdict logic `suite_check.py` with its tests |

Board CAD files (`../*.kicad_*`) are read-only during bring-up. Test IDs `B1` to `B17` and
firmware obligations `F1` to `F11` refer to
[`ASSEMBLY-NOTES.md`](../production/03-documentation/ASSEMBLY-NOTES.md).

## Build the test firmware

```bash
python -m pip install platformio==6.2.0
cd fw
python -m platformio run             # test firmware for the board
python -m platformio test -e native  # host tests of the limits and verdict logic
```

The platform (`platformio/espressif32@6.12.0`) and the library (`jgromes/RadioLib@7.8.1`) are
pinned in `fw/platformio.ini`; build output goes to `fw/.pio/`.

`python -m unittest discover -s host` (from this folder) tests the suite verdict with synthetic
serial output. None of these checks replaces a run on a board.

## Run it on a board

Run these commands from this folder (`bringup/`). They need a board.

```bash
python -m venv .venv
.venv/bin/python -m pip install -r host/requirements.txt   # Windows: .venv\Scripts\python
PORT=/dev/ttyACM0                                           # the board's serial port
python -m platformio run -d fw -t upload --upload-port "$PORT"
.venv/bin/python host/run_auto.py --port "$PORT" --board 1
```

`PORT` is the board's USB serial device: `/dev/ttyACM*` on Linux, `/dev/cu.usbmodem*` on
macOS, or the COM port that Windows Device Manager shows. Every host script takes it: as
`--port` for `run_auto.py`, as the first argument for the others. `run_auto.py --help` lists
its options. Logs go to `results/board<N>/<date>/` (ignored by Git). They hold the board's MAC
address and the names of nearby Wi-Fi networks: keep them local and name boards by number in
any tracked file.

Run the scripts below with the same Python (`.venv/bin/python host/...`):

| Purpose | Command |
|---|---|
| Automatic suite (`all_auto`) | `host/run_auto.py --port PORT --board N` |
| Extended suite (`all_ext`) | `host/run_auto.py --port PORT --board N --suite all_ext` |
| Capture one command for N seconds | `host/hold.py PORT 70 "load 60"` |
| One or more commands that answer within 1.8 s | `host/setpat.py PORT "info"` |
| Watch boots during hot-plug | `host/watchboot.py PORT 240` |
| End a running command, all outputs safe | `host/setpat.py PORT "stop"` |

`setpat.py` and `hold.py` open the port with DTR and RTS low, so the ESP32-S3 is not reset.
`run_auto.py` exits with 0 only for a complete run without a failure, 1 for a failed check or a
stopped suite and 2 for an incomplete run (a missing, repeated, unexpected or unreadable
record, a skipped check, a lost port). Once `U401` is soldered, add `--u401-fitted`: a module that gives no answer is then a failure
and not only information.

`stop` (or Ctrl-C sent to the firmware) also works while a command runs: it switches `GAUGE_EN` and
both LEDs off and releases `LORA_RST`, prints a `STOP` record and ends the command. Commands that
run for seconds check the input at least every 0.1 s; a short one finishes first, within about 1 s.
Switching Wi-Fi, the access point or Bluetooth on or off is a single step of the radio driver:
`stop` acts after it. These times follow from the code and have not been measured on a board.
A check with an automatic verdict that `stop` ends early reports `FAIL`. Any other line sent during a
running command is discarded. If a host script still holds the port,
end it with Ctrl-C first; this alone does not stop the firmware command.
Send `help` to the firmware for the full command list; every output line is JSON
`{"test", "result", "data"}`.

## Safety rules

- Check `D102` polarity before first power: red on `C101` `+` (`VIN_PROT`), black on `TP103`
  (`GND`) must read OL. About 0.6 V means `D102` is reversed and `F101` blows on first power.
- Power `J101` before plugging USB-C (`J201`): USB VBUS does not power the board.
- A logic analyser goes on 3.3 V logic only, never on `J101` or `J503` pins 1 and 3 (battery
  voltage).
- The firmware refuses `gauge on` above 30.0 V, below 4.5 V or when the ADC read fails, and a
  hardware timer ends the on-window after 20 s even while another command runs. The voltage is
  rechecked every 0.5 s only while the command line is idle and on every ADC reading of a running
  command: do not raise the supply while the gauge is on. `stop` switches it off with the reaction
  time given above. The cut-off has not been measured on a board yet.
- Remove the voltmeter from `J503` before `run_auto.py`, `gpio_matrix` or `pinprobe`. They test the pins
  next to `GAUGE_EN`, and a solder bridge there can switch `J503` pin 1 on without the 20 s limit. The
  matrix and `pinprobe 38` read the supply first and are refused above 30.0 V; without a usable
  reading they need the token `J503_OPEN`, which confirms that nothing is connected.
- Never touch `GPIO35` to `GPIO37`: they are the module's internal PSRAM bus. The firmware is
  built without `-DBOARD_HAS_PSRAM` (F1).
- Once `U401` is fitted, never transmit without a 433 MHz antenna on the U.FL connector; the
  transmitting commands (`lora_tx_low`, `i2c_stress <s> ANTENNA_FITTED`) require that token.
