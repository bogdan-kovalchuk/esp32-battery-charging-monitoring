# ESP32 Battery Charging Monitor

[![ci](https://github.com/bogdan-kovalchuk/esp32-battery-charging-monitoring/actions/workflows/ci.yml/badge.svg)](https://github.com/bogdan-kovalchuk/esp32-battery-charging-monitoring/actions/workflows/ci.yml)

An ESP32-based 12 V battery voltage monitor. The firmware measures battery
voltage, while a Flask backend delivers notifications to a Signal group through
`signal-cli`.

```text
ESP32 -- HTTP or HTTPS --> Flask -- SQLite outbox --> signal-cli --> Signal group
```

## Features

- Voltage sampling every 60 seconds while WiFi is connected
- Immediate `ALERT` when voltage drops to or below the critical threshold
- Immediate `INFO` when voltage recovers
- Undelivered state changes stay queued on the device and are sent in order
- Separate reminder intervals for INFO and ALERT states
- Fallback WiFi access point with a web configuration form
- CRC-protected ESP32 configuration stored in alternating NVS slots
- Persistent SQLite outbox with retries and `event_id` deduplication
- Optional HTTP or HTTPS transport
- Health check and Prometheus metrics

## Project structure

| Path | Purpose |
|---|---|
| `firmware/` | PlatformIO/Arduino firmware for ESP32 |
| `server/` | Flask API and signal-cli integration |
| `firmware/test/` | Host-side firmware logic tests |
| `server/tests/` | Backend tests |
| `hardware/battery-monitor-rev-a/` | KiCad 10 project of the rev-a PCB and its production package |

## Hardware

### Rev-a PCB

[`hardware/battery-monitor-rev-a/`](hardware/battery-monitor-rev-a/) is a
dedicated board for 6-24 V batteries: ESP32-S3-WROOM-1-N16R8, ADS1115 for the
battery voltage, a switched output for an LED voltmeter and a place for a Ra-02
433 MHz LoRa module. 4 layers, 62 x 50 mm, hand assembly. The
[schematic PDF](hardware/battery-monitor-rev-a/production/03-documentation/battery-monitor-rev-a-schematic.pdf)
is the quickest way in.

![Rev-a board 1 during hand assembly, without the LoRa module and connectors](docs/images/board-rev-a.jpg)

Rev-a board 1 during hand assembly: the LoRa module `U401`, the battery terminal wires and the
connectors for the voltmeter and the button are not fitted yet. One board label is masked.

| Path | Content |
|---|---|
| `hardware/battery-monitor-rev-a/*.kicad_*`, `lib/`, `3dmodels/` | KiCad 10 schematic (5 sheets), board, design rules, project library and 3D models |
| [`production/`](hardware/battery-monitor-rev-a/production/README.md) | Gerbers and drill files, BOM, purchase workbook, schematic PDF, assembly drawings, STEP; board revisions and errata |
| [`ASSEMBLY-NOTES.md`](hardware/battery-monitor-rev-a/production/03-documentation/ASSEMBLY-NOTES.md) | Soldering order, wiring, pin map, what the firmware must do, bring-up tests |
| [`bringup/`](hardware/battery-monitor-rev-a/bringup/README.md) | Test firmware, host scripts and test plan. Three boards passed the [automatic checks](hardware/battery-monitor-rev-a/bringup/RESULTS.md) (stage A, own record, raw logs not published); bench measurements and LoRa (stages B and C) are pending |

The firmware in `firmware/` still targets the ESP32 DevKit prototype below; it
is not yet ported to the ESP32-S3 and the rev-a pin map.

### DevKit prototype

| Signal | ESP32 pin | Notes |
|---|---:|---|
| Voltage divider | GPIO 32 | ADC input, 30 kOhm / 7.5 kOhm |
| Button | GPIO 34 | Requires an external 10 kOhm pull-down |
| Divider/gauge enable | GPIO 4 | Through a transistor and 1 kOhm resistor |

The ADC calibration factor is `CORR_FACTOR` in
`firmware/include/app_config.h`.

## Firmware

Create the configuration file:

```bash
cp firmware/include/secrets.h.example firmware/include/secrets.h
```

Set the WiFi credentials, backend host, API token, and passwords. `secrets.h`
is ignored by Git. Its values provide the initial defaults; after the first
boot, runtime configuration is stored in NVS.

Build and upload:

```bash
pio run -d firmware -e esp32dev
pio run -d firmware -e esp32dev -t upload
pio device monitor -b 115200
```

### HTTP and HTTPS

The configuration template uses HTTP by default:

```cpp
#define SERVER_PORT 5000
#define SERVER_USE_TLS 0
#define SERVER_ROOT_CA ""
```

Existing private `secrets.h` files without the TLS macros also continue to use
HTTP.

To enable HTTPS, select the TLS port and provide the PEM CA root:

```cpp
#define SERVER_PORT 443
#define SERVER_USE_TLS 1
#define SERVER_ROOT_CA \
  "-----BEGIN CERTIFICATE-----\n" \
  "...\n" \
  "-----END CERTIFICATE-----\n"
```

The CA root is required only when HTTPS is enabled. It is part of the build: the
configuration form accepts the TLS option only when the firmware was built with
one.

### Fallback access point

If the ESP32 cannot connect to WiFi within 30 seconds, it starts the configured
fallback access point while continuing STA connection attempts in the
background.

1. Connect to the network configured by `AP_SSID`.
2. Open `http://192.168.4.1/`.
3. Sign in with `WEB_USER` and `WEB_PASSWORD`.
4. Update the WiFi, backend, threshold, and interval settings.
5. Save the configuration.

The fallback access point stops after the STA connection remains stable.
Holding the button for 10 seconds restores the compile-time defaults.

## Backend

The backend requires Python 3.10+ and an installed `signal-cli`. Follow the
official [signal-cli README](https://github.com/AsamK/signal-cli) for current
installation and account setup instructions.

```bash
cd server
python3 -m venv .venv
. .venv/bin/activate
pip install -r requirements.txt
cp .env.example .env
```

Set at least these values:

```dotenv
SIGNAL_USER=+380XXXXXXXXX
SIGNAL_GROUP_ID=group-id
API_TOKEN=same-token-as-in-firmware
```

By default the backend listens on `127.0.0.1` only, so an ESP32 cannot reach it.
Choose one of these:

- Trusted local network, plain HTTP: set `FLASK_HOST=0.0.0.0` in `.env` and allow
  the port in the firewall. On the device use the computer's LAN address as
  `SERVER_HOST` and `5000` as `SERVER_PORT`. The API token then crosses the
  network unencrypted.
- Any other network: keep `127.0.0.1`, put a reverse proxy with TLS in front, and
  use its host name and port with [HTTPS](#http-and-https) on the device.

Start the backend:

```bash
python -m battery_monitor.wsgi
```

Before opening the socket, the backend verifies the signal-cli binary, account,
and target group. Accepted events are persisted in
`server/.data/outbox.sqlite3` and then sent sequentially through signal-cli.

## API

`POST /send` requires `Authorization: Bearer <API_TOKEN>`.

```json
{
  "event_id": "device-boot-sequence",
  "device_id": "BATT#1",
  "msg_type": "ALERT",
  "voltage": 10.8,
  "critical_voltage": 11.0
}
```

| Status | Meaning |
|---:|---|
| `202` | Event persisted or previously accepted |
| `400` | Invalid payload |
| `401` | Invalid API token |
| `413` | Request body too large |
| `503` | Outbox full; retry with the same `event_id` |

Additional endpoints:

- `GET /healthcheck` – public unless `HEALTHCHECK_REQUIRE_AUTH=true`
- `GET /metrics` – requires the bearer token unless `METRICS_REQUIRE_AUTH=false`
- `GET /signal-cli/version` – follows the `/metrics` setting

## Tests

```bash
pio test -d firmware -e native
pio run -d firmware -e esp32dev-ci

cd server
python -m pytest
```

On Windows, `firmware/scripts/native_toolchain.py` lets `pio test -e native`
use the MinGW toolchain bundled with PlatformIO when no `gcc` is on `PATH`.

`esp32dev-ci` uses dummy credentials for compile checks only. Upload firmware
with the `esp32dev` environment and your own `secrets.h`.

## Limitations

- HTTP does not encrypt the API token; enable HTTPS on untrusted networks.
- The ESP32 configuration portal uses HTTP.
- ESP32 NVS is not encrypted.
- Undelivered reports are kept in RAM: a restart loses them. The queue holds 8;
  when it is full, the oldest `INFO` is dropped before any `ALERT`.
- Devices using the same `API_TOKEN` share access. Use individual tokens when
  separate device identities are required.

## License

[MIT](LICENSE)
