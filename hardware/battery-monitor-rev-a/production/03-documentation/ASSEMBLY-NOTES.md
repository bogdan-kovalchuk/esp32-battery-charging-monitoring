# Battery monitor rev-a: assembly, firmware and bring-up notes

Three boards were built and passed the automatic checks over USB on 2026-12-01; the bench measurements are still open. Results:
[`bringup/RESULTS.md`](../../bringup/RESULTS.md).

4 layers, 62 x 50 mm, 66 footprints, all on the top side: 59 soldered parts (the position file), the wire pads J101, the test
pads TP102/TP103 and the mounting holes H1–H4. The finish is HASL. Part values and MPNs are in the schematic PDF and in the
BOM (`../02-components/battery-monitor-rev-a-bom.csv`); a few BOM notes carry wrong figures, see "Errata" in
[`../README.md`](../README.md). That file also has the board revisions. What to buy is in
`../02-components/battery-monitor-rev-a-components.xlsx`: sheet `Плата` for the board, sheet `Поза платою` for the voltmeter
module, XH housings and contacts, nylon hardware and the inline battery fuse.

**Never run "Update footprints from library" (or "Change footprints") on U201, J201, U401, L101, TP102, TP103 or R511.** Their
silkscreen is edited on the board, and an update brings back library lines that come too close to pads and board edge (L101
0.04 mm, TP rings 0.14 mm, U401 at C402 0.095 mm) or run through the `BAT -` legend (R511). DRC reports these seven as
`lib_footprint_mismatch`; the warnings are accepted.

| File in this folder | Use |
|---|---|
| `assembly-top.pdf` | Page 1: F.Fab (pad outlines, all 66 references) + F.SilkS + Edge.Cuts; page 2: overview map 1.5:1; pages 3–6: quadrants at 3:1 with all 62 BOM references |
| `assembly-top.html` | Interactive map: hover a part for reference, value and MPN; pin-1 pads are outlined red |
| `assembly-bottom.pdf` | Bottom view, mirrored: THT holes and legends, no parts |
| `battery-monitor-rev-a-pos-kicad.csv` | Position file, top side, mm, KiCad page coordinates (board spans X 100..162, Y -100..-150) |
| `battery-monitor-rev-a-schematic.pdf` | Schematic, root + 5 sheets |
| `render-top.png`, `render-bottom.png`, `battery-monitor-rev-a.step` | 3D views. J101 has no model; the F101 model comes from EasyEDA/LCSC (C99547) |

**Finding parts.** 36 references are printed on the board. The other 30 are only on the assembly drawing: C103, C104, C106,
C203, C205, C301, C401, D101, H1–H4, J101, J503, R101, R102, R103, R206, R304, R305, R307, R506–R509, R512, TP102, TP103,
U101, U202. J101, J503 and the test pads are marked by their legends instead: `BAT +` / `BAT -` at the J101 pads (top and
bottom), `+` / `GND` / `SNS` above J503 pins 1–3, `+` above TP102, `GND` right of TP103. `BTN` stands left of J504, `STATUS`
and `ALERT` left of D501 and D502.

Coordinates below are in mm from the top left board corner, x to the right, y down. The KiCad files use the same axes with an
offset of (100, 100).

## 1. Before soldering

- Check the bare board with an ohmmeter: VIN_PROT (C101 +) to GND, VBAT_FUSED (F101 pad 2) to GND and +3V3 (TP102) to GND
  (TP103) must all be open. There must be no copper in the antenna strip along the top edge.
- The ESP32-S3-WROOM-1 (U201) and the Ra-02 (U401) are treated as MSL 3: 168 h floor life at <= 30 C / 60 % RH after the bag is
  opened. Bake stock that has been out of its sealed bag longer, or that has a pink humidity card, before hot air or hot plate
  reflow. Take the bake time and temperature from the storage section of the module datasheets and J-STD-033 (NOT VERIFIED
  here). Bake on a tray, not in the reel tape.
- Stencil: top side, JLCPCB's default thickness (usually 0.12 mm), standard apertures from F_Paste. It includes the exposed-pad
  windows of U201 and U101. If the HASL pads are domed, flatten them with the iron before placing fine-pitch parts.
- Tools: hot air station, fine iron and flux for 0.5 mm pitch, magnifier, and a 60–80 W iron with a large tip for J101, J503,
  J504 and the ground connections.

## 2. Order of soldering

Test after each stage.

| Stage | Parts | Notes |
|---|---|---|
| 1 Power | U101, then F101, D101, D102, C102, C103, C104, R101, R102, R103, L101, C105, C106, C107, C101 last | U101: see 2.1. F101 is a Littelfuse NANO2 (body 6.10 x 2.69 mm), no polarity; H3 is next to its pad 2 (section 3). D101 and D102: cathode band = pad 1. L101 = Bourns SRN6045-220M (Isat 1.9 A), not the Sumida CDRH6D38NP-220NC (1.3 A). C101: + pad on VIN_PROT (silk +) |
| 2 MCU | U201, then C202, C203, C204, C201, C205, U202, R201, R202 | Solder U201 with stencil paste and hot air. If you use a hot plate, leave C101 out in stage 1, fit it after U201 and test stage 1 then. The exposed pad of U201 has 12 x 0.30 mm holes, unfilled, open on the top and tented on the bottom: keep the stencil paste but add no extra, it would wick to the bottom. C202, C203 and R201 sit 2.8 mm from the module pads, C201 6.6 mm, C204 11.5 mm; their order is free |
| 3 USB | J201, U203, R205, R206, R208, R209 | J201 = GCT USB4105-GF-A on a land drawn for the HRO TYPE-C-31-M-12: see 2.3 |
| 4 Sense | U301, C301, C302, R304, R305, R307, R504, R505 | U301: see 2.2. R304 = 220k 0.1 % 0805, R305 = 10k 0.1 % 0603: do not substitute 1 % parts |
| 5 Gauge | Q501, Q503, R506, R507, R508, R509, F501, R511, R512 | F501 = 0466.250NRHF (0.25 A). R511 is a 2512 between the `BAT -` legend and J503, board (26.1, 45.5), long axis vertical, pad 1 up; its reference is left of the lower pad. F501 and R511 belong together: see 2.4 |
| 6 IO | D501 (yellow-green), D502 (red), R502, R503, R501, R510 | LED pin 1 is the cathode: to GND, the left pad next to the silk bracket. The two makers mark the cathode differently, so check with the datasheet of the bought part or a diode tester (NOT VERIFIED here). Board 1 had both LEDs reversed |
| 7 LoRa | C401, C402, R401, then U401 Ra-02 | Before soldering, check the underside of the module for exposed copper over the F.Cu tracks and keep a photo. Solder the castellations with an iron. The pad 1 column is 0.5 mm from the right edge, with C402 below pad 1. On the left L101 is 3.55 mm and C105–C107 are 1.1–1.5 mm from the module pads: come from above at an angle with a fine tip and do not reflow the capacitors. **Never transmit without the 433 MHz antenna on the Ra-02 IPEX connector** |
| 8 Connectors | J503 (XH 3P), J504 (XH 2P) | Pin 1 is the rounded-rectangle pad with the corner mark on the silk. Latch side as the silk outline. Wiring in section 4 |
| 9 Battery leads | J101 | Section 3 |

**After stage 1:** bench supply 12 V, current limit 100 mA, into J101. The leads come in stage 9, so solder two temporary wires into
the J101 holes until then. +3V3 at TP102 is 3.22–3.45 V, typically 3.32 V: 3.318 V from 510k/220k and the 1.0 V reference, with the
PFM regulation band of -1.5 %/+2.5 % (SNVSC73B) and 1 % resistors. The input current is a few mA.

**After stage 3:** keep the 12 V supply on J101, because USB VBUS does not power the board. The board should enumerate; flash a
test firmware.

**Without buttons.** The native USB-Serial/JTAG of the ESP32-S3 resets the chip and starts the download by itself. If that fails:

- **Download mode:** hold R202 pad 2 to GND (TP103 or C204 pad 2) while power is applied or EN is released. Pad 2 is the BOOT
  net (GPIO0), the pad nearer the right edge, at (48.8, 15.0). Pad 1 next to it is +3V3: do not bridge the two. R202 is 10 k,
  so the short to GND is harmless.
- **Reset:** short C204 with tweezers for about 0.1 s. Pad 1 (EN) is at (9.5, 11.3), pad 2 (GND) at (9.5, 9.7).

**After stage 4:** an I2C scan finds 0x48.

### 2.1 U101 LMR38010 (HSOIC-8 PowerPAD)

**Variant.** It must be a PFM part: LMR38010SDDAR, the MPN in the schematic, or LMR38010SQDDARQ1, the AEC-Q100 grade that the
purchase workbook orders as a drop-in. The Q1 datasheet was not checked for this. FDDAR and FSDDAR are forced PWM (SNVSC73B
section 5); they regulate as well but raise the sleep current. Which variant is on the three boards is not recorded, so read
the top marking and note it.

- The exposed pad has 5 GND vias (0.6/0.3 mm, cross pattern, board (29.1–30.9, 34.6–36.4)), open on the top inside the pad and
  tented on the bottom. The paste windows avoid them, so only a little solder runs into the barrels. The pad cannot be soldered
  from the bottom.
- Align pin 1 with the silk mark. Solder with the stencil paste and hot air from the top until the paste on all 8 pins has
  flowed and the part self-centres, then touch up the pins with the iron if needed. The paste covers about 36 % of the pad,
  which is enough; more makes the package float and lifts the pins.
- The stage 1 test shows whether it works, B10 checks the case temperature at full load.

There is no 5 V rail. The PG output is not used, and the feedback divider has no feed-forward capacitor.

### 2.2 U301 ADS1115 (VSSOP-10, 0.5 mm pitch)

Tack two opposite corner pins, check both rows (pin 1 = ADDR, marked), drag-solder with flux, clean, and look for bridges under
magnification. Pins 9/10 (SDA/SCL) and 4–7 (AIN0–AIN3) matter most. ADDR is tied to GND: address 0x48.

### 2.3 J201 USB-C

**Test-fit it on a bare board before soldering**, legs in the slots and pads on their lands. Compared with the HRO part the
signal pads are identical, VBUS/GND are shifted by 0.05 mm, and the 0.80/1.10 mm shell legs go into 1.2/1.7 mm slots.

Fill the four plated shell slots. They are tied to the GND pours on all four layers without thermal relief: preheat the board
(hot plate or hot air from below) and use the 60–80 W iron, otherwise the joint stays cold.

### 2.4 F501 and R511, fault on the voltmeter lead

Both parts limit a short at J503 pin 1. Fit exactly 0466.250NRHF and Yageo RC2512JK-074R7L (4.7 R, 2512, 1 W); a standard 1206
resistor is not acceptable.

- **6 V battery, down to 5.25 V.** The fault current is about 0.74–0.86 A, 3.0–3.4 times the F501 rating. From 3 times (0.75 A) up
  the fuse opens within 0.2 s: 3.5 W in R511 at 0.86 A, 0.7 J. Just below that only its 200 % limit applies, up to 5 s. This is the
  worst case for R511: calculated with 0.75 A and 4.7 ohm it is 2.6 W, about 13 J (14 J if the resistor is 5 % high). The part is
  rated for 31 J: 2.5 x rated voltage for 5 s, 6.25 W.
- **Hard short at 12 V and above.** F501 opens in about 0.08–0.5 ms (melting I2t 0.0022 A2s, Littelfuse 466).

## 3. Battery leads (J101, XT30 pigtail) and mounting

- J101 is two plated holes (1.6 mm drill) for 0.75 mm2 wire. **Pad 1, the rounded rectangle with `BAT +` to its left, is plus.**
  Pad 2, round, with `BAT -` to its right, is minus. The bottom side has the same legends beside the same pads.
- Strip about 3 mm, tin, insert from the top, solder from the bottom with the 60–80 W iron, fillet on both sides. Strain-relieve
  the leads with a cable tie or hot glue; the pads do not hold them.
- Check the lead polarity against the XT30 shell markings with an ohmmeter before the first connection. D101 blocks a reversed
  battery, but the divider and the voltmeter sense line still see the reversed voltage through their resistors (B4).
- **Inline fuse in the battery + lead (required).** Fit an inline blade fuse holder within 0.2 m of the + clip: MINI (ATM) or ATO
  blade, 2 A, 32 V DC (a 24 V system equalises at up to 31 V; check the DC and interrupting rating in the datasheet of the
  chosen fuse). F101 on the board is only the second protection: it interrupts 50 A at 125 V AC/DC and 300 A at 32 V DC
  (Littelfuse 451/453 datasheet, https://kosmodrom.ua/storage/pdf/FUSE0451.pdf), and a 12/24 V battery can deliver more into a
  shorted lead or input part. Holder and fuse are lines П8 and П9 of the workbook. Check that the bought fuse is marked 32 V DC
  and that the holder wire is not thinner than the battery lead (0.5–0.75 mm2); the shop pages state neither.
- The input clamp D102 SMAJ33A is rated for 10/1000 us pulses (53.3 V at 7.5 A). Stronger 8/20 us events reach 69.7 V, which is
  inside the limits of U101 (85 V absolute maximum) and the Q501 avalanche rating. A low-impedance battery behind clip leads is
  not expected to deliver such pulses.
- Mounting: 4 x 3.2 mm holes for M3 (H1–H4) at (2.5, 2.5), (59.5, 2.5), (2.5, 47.5), (59.5, 47.5). The web to the edge is 0.9 mm,
  so do not overtighten. Use nylon or plastic screws, standoffs and washers with an outer diameter of 7 mm or less. A 5.5 mm head
  or a 7 mm washer overhangs the outline by 0.25–1.0 mm, which is harmless. GND copper under solder mask starts 1.85 mm from the
  hole centre.
- **H3 (bottom left):** F101 pad 2 with the battery voltage is 3.78 mm from the hole centre, 0.28 mm outside a 7 mm washer. Nylon
  washer only, never a DIN 9021. The nearest other non-GND copper is 7.7 mm away at H1, 8.4 mm at H2 and 7.3 mm at H4; H1 and H2
  are next to the WROOM antenna, one more reason for plastic.
- Enclosure: the tallest part is C101 (case 8 x 10.2 mm; 10.0 mm in the 3D model), then J503/J504 7.0 mm plus the mated plug,
  L101 4.2 mm, J201 3.25 mm, U401 3.2 mm, U201 3.1 mm, F101 2.7 mm. The heights of L101 and J201 come from models of other parts on
  the same lands (NOT VERIFIED for SRN6045-220M and USB4105-GF-A). Keep at least 11.0 mm free above the top surface and use
  standoffs of at least 2.5 mm below (XH pin tips 1.8 mm, J101 wire joints). The front face of J201 stands 0.45 mm beyond the left
  board edge on purpose: plan the wall opening there.

## 4. External connectors

### 4.1 Voltmeter module (J503, JST XH 3P)

Pin 1 is on the left when the board is viewed from the top with the connectors at the bottom.

| J503 pin | Net | Module wire (3-wire 0.28 inch module) |
|---|---|---|
| 1 (`+`), rounded rectangle | V_GAUGE: switched by Q501 (GPIO38 GAUGE_EN), through F501 0.25 A and R511 4.7 R | red: module supply |
| 2 (`GND`) | GND | black |
| 3 (`SNS`) | GAUGE_SENSE: VBAT_FUSED through R512 10 k, live whenever the battery is connected | yellow (or white/blue): measure input |

- Check the wire colours against the label of the purchased module. Its supply range is 4–30 V.
- R512 in series with the sense input makes the module read 1–9 % low (sense input 100 k to 1 M). Set the module trimmer once
  against a DMM at J101; the ADS1115 reading is the reference. If the sense input is 100 k or lower, fit R512 = 2.2 k 1206 (B7).
- A 2-wire module: red to pin 1, black to pin 2, pin 3 empty. It shows its own supply, about 0.6–0.8 V below the battery because of
  D101, R511 and F501.
- At a 5.25 V battery Q501 still gets at least 4 V of gate drive.

### 4.2 External wake button (J504, JST XH 2P)

| J504 pin | Net | Connection |
|---|---|---|
| 1, left | BTN_PULL | +3V3 through R510 (1 kOhm) |
| 2, right | BTN_USER | GPIO5, pulled down by R501 (10 kOhm) |

- Connect a normally open pushbutton across the two pins; it has no polarity. Pressed = HIGH.
- R510 limits a short of the button wiring to GND or chassis to 3.3 mA.
- Pin 2 goes to GPIO5 without a series resistor or ESD part. Keep the lead below 0.5 m and inside the enclosure, twist the two
  wires, and use a button with a plastic actuator. For a rev-b: 1–4.7 k in series at U201 pin 5.

## 5. What the firmware must do

The firmware in `firmware/` is not ported to this board yet; `bringup/fw` is the test firmware.

| # | Requirement |
|---|---|
| F1 | ESP32-S3-WROOM-1 N16R8 (16 MB flash). **Do not initialise PSRAM**: build without SPIRAM support, no `-DBOARD_HAS_PSRAM`, default `board_build.arduino.memory_type`; GPIO35–37 are not connected. ADC2 is unusable with Wi-Fi. PlatformIO settings below the table |
| F2 | Use the pin map below |
| F3 | Remaps from the esp32dev firmware: `PIN_VOLTAGE 32` -> ADS1115 AIN0; `PIN_BUTTON 34` -> 5; `PIN_VOLTMETER 4` -> 38 (gauge only); `RESISTOR_R1/R2 30000/7500` -> 220k/10k (ratio 23.0). The ADS1115 and a one-point calibration per unit, stored in NVS, replace `V_REF`, `ADC_MAX` and `CORR_FACTOR`. The 5–15 V critical range becomes a range per nominal voltage (6/12/24 V, detected from the reading; 48 V only with the parts of section 7) |
| F4 | Battery voltage: AIN0 single-ended, FSR +/-2.048 V. 31 V gives 1.348 V at the tap; 1 LSB = 62.5 uV = 1.44 mV at the battery (2.9 mV at FSR +/-4.096 V). Report finer than 0.1 V. Config word per conversion: OS = 1, MUX = 100b (AIN0-GND; the reset value 000b is AIN0-AIN1), PGA = 010b (+/-2.048 V), MODE = 1 (single-shot). ALERT/RDY is not connected: poll OS until 1, then read register 0x00 (SBAS444E Table 8-3) |
| F5 | **The divider is always on** and has no switch: V/230 k, 0.05 mA at 12 V, 0.10 mA at 24 V, 0.13 mA at 31 V. Include it in the standby budget. It is connected ahead of D101, so the diode drop is not in the reading; its track starts at the D101 anode pad, about 4 mm of copper after F101 pad 2 |
| F6 | **GAUGE_EN lockout above 30.0 V**, the supply limit of the voltmeter module; a 24 V system equalises at 31 V. Read the ADS1115 before switching on and on every new reading while the window is open, with about 0.3 V hysteresis (on again below 29.7 V). Keep the on-window bounded (`VOLT_ON_TIME_MS`, 20 s) and signal a refused press on LED_ALERT. In the existing code this belongs in `voltageDisplayFor()` and `voltageTick()`; `voltageRead()` must not touch GAUGE_EN any more (`voltage.cpp:50-54,63` power the gauge around every sample because the prototype pin also fed the divider: delete those lines and `VOLTMETER_SETTLE_MS`). Test: B16, pending. The bring-up firmware refuses `gauge on` above 30.0 V and rechecks while the window is open; this logic has host tests and has not run at 30 V on a board. It has no hysteresis and does not use the button |
| F7 | **I2C at 400 kHz**, 4.7 k pull-ups R504/R505 on the board. Run a bus recovery at init, because GPIO8/9 can glitch low at reset |
| F8 | Ra-02: put the radio to sleep when unused (0.2 uA; after power-up it idles in standby at 1.6 mA). Start SPI at 4 MHz, 10 MHz is the maximum. Use +20 dBm only when VSWR <= 3:1 is proven on the real antenna. Avoid Wi-Fi TX and LoRa TX at the same time where possible (+3V3 peak budget about 500 mA against the 1 A regulator) |
| F9 | The firmware may stay always-on; the hardware is ready for deep sleep (U101 PFM, 40 uA Iq) |
| F10 | GPIO40 may light the yellow-green LED in USB download mode, because the ROM drives it: harmless |
| F11 | LoRa reset: keep GPIO15 as input (high-Z). For a reset drive it low for >= 100 us, return it to input, wait 5 ms (SX1276/77/78/79 datasheet rev. 4, sections 7.2.1 and 7.2.2). Never drive it high. With RadioLib pass `RADIOLIB_NC` as the reset pin and make the pulse yourself, as `bringup/fw` does |

PlatformIO (F1), platform `espressif32@6.12.0`, Arduino core 2.0.17:

```ini
board = esp32-s3-devkitc-1
board_upload.flash_size = 16MB
board_upload.maximum_size = 16777216
board_build.partitions = default_16MB.csv
board_build.flash_mode = qio
build_flags = -DARDUINO_USB_CDC_ON_BOOT=1
```

The board file alone defaults to 8 MB (`default_8MB.csv`). The build flag puts Serial on the USB-C port; without it Serial is
UART0 on GPIO43/44, which are not connected. Keep the -ci environment as `extends`; its own `build_flags` replaces the inherited one, so
write it as `${env:<base>.build_flags} -DBATTERY_MONITOR_CI`. Platform 6.12.0 keeps the IDF 4.4 call
`esp_task_wdt_init(60, true)` (`main.cpp:45`) valid. The bring-up firmware compiles with these settings.

Pin map (F2):

| Function | GPIO | Note |
|---|---|---|
| I2C | SDA 8, SCL 9 | ADS1115 at 0x48 |
| BTN_USER | 5 | J504, pressed = HIGH, long press 10 s = factory reset |
| GAUGE_EN | 38 | active high |
| LED_STATUS / LED_ALERT | 40 (yellow-green D501) / 41 (red D502) | active high |
| LoRa (FSPI) | NSS 10, MOSI 11, SCK 12, MISO 13, RST 15, DIO0 14, DIO1 21 | |
| Not connected | 1, 2, 3, 4, 6, 7, 16, 17, 18, 39, 42–48 | 3, 45 and 46 are strapping pins |

## 6. Bring-up tests

`bringup/plan/PROCEDURE.md` has the run order. Keep scope captures and readings.

| # | Test | Pass | See |
|---|---|---|---|
| B1 | +3V3 at U201 pad 2 during simultaneous Wi-Fi 802.11b TX and LoRa TX (scope AC, 20 MHz BW), at 6 V and 31 V input | never below 3.15 V at U201 pad 2 (TPS3808G33 VIT max 3.116 V, SBVS050N 6.5); target dip <= 100 mV | – |
| B2 | Standby current from 12.0 V and 24.0 V, firmware in deep sleep, GAUGE_EN low, Ra-02 asleep | about 50 uA typical (70 uA worst) **plus the always-on divider** (52 uA at 12 V, 104 uA at 24 V) | F5 |
| B3 | 20 hot-plug connections with alligator clips to a 29–29.5 V low-impedance source | F101 intact; VIN_PROT overshoot at D102 below 60 V (drain-source rating of Q501, the lowest on this net; U101: 85 V) | – |
| B4 | Reversed clips (-29.5 V) for 60 s | board unpowered, voltmeter dark, no damage; reverse current small (divider about 0.13 mA plus the R512 path if a module is connected; limit 0.25 mA). Known and accepted: ADS1115 AIN0 then sits about 0.3–0.6 V below GND, beyond the -0.3 V absolute-maximum input voltage (SBAS444E 5.1), with 65–93 uA input current at -29.5 V (71–99 uA at -31 V), far inside the 10 mA limit | – |
| B5 | ADS1115 reading against a 5.5-digit DMM at 6, 12, 24, 29.5/31 V after one-point calibration at 24.00 V | error <= 0.5 % of reading | – |
| B6 | Assert GAUGE_EN 20 times at 29.0 V into the connected voltmeter module | F501 and R511 intact, correct display | – |
| B7 | Sense input impedance of the purchased voltmeter module | decides R512 10 k or 2.2 k | 4.1 |
| B8 | LoRa RSSI noise floor at 433 MHz with no transmitter: (a) 12 V through the buck under Wi-Fi load, (b) buck idle or bench 3.3 V | difference <= 3 dB | – |
| B9 | ADS1115 AIN0 with battery input, 128 SPS, buck loaded (AIN1/AIN3 unconnected) | noise <= 1 LSB rms at FSR +/-2.048 V | – |
| B10 | U101 input ripple at the VIN pins (short ground spring) at 31 V and 0.5 A; U101 case temperature at 31 V and maximum load | ripple < 0.5 V p-p; case < 70 C at 25 C ambient | – |
| B11 | LMR38010 SW node and output ripple at 0.05 A and 0.4 A; load step | PFM stable, no audible noise, ripple < 50 mV; load step stable (3 x 22 uF after DC bias) (NOT VERIFIED) | – |
| B12 | 20 Wi-Fi TX bursts at full power plus 10 presses of the external wake button on J504 | no spurious reset | – |
| B13 | J503 after soldering, board unpowered: pin 1 (V_GAUGE) and pin 3 (GAUGE_SENSE) to pin 2 (GND); Q501 pin 1 (GAUGE_GATE) to GND | no short; gate above 1 MOhm | – |
| B14 | On-board I2C between U201 and U301 during simultaneous Wi-Fi and LoRa TX | error-free | F7 |
| B15 | USB enumeration and flashing at full speed over a 1 m cable, with the 12 V bench supply on J101 | passes | – |
| B16 | GAUGE_EN lockout: bench supply on J101 at 29.5 V, press the button on J504; then the same at 30.5 V | 29.5 V: module on; 30.5 V: GAUGE_EN stays low (J503.1 below 1 V), alert LED D502 signals the refused press | F6 |
| B17 | Gauge short at J503 pin 1-2 with a 5.25 V bench supply on J101 (current limit 2 A) | F501 opens within 5 s, R511 intact (4.7 R +/-5 % after cooling) | 2.4 |

## 7. What a 48 V version would need

Not built. The board is laid out for systems up to 24 V nominal. For 48 V:

- D102 = SMAJ58A or SMAJ64A. At full surge current these clamp above the 85 V absolute maximum of U101, so this rests on the
  assumption about surges in section 3.
- Battery fuse rated at least 80 V DC, inline and on the board. The fitted F101 (125 V) meets this.
- Q501 = a 100 V MOSFET.
- R512 = at least 0.5 W (2010/2512) or 22k.
- C102: check the effective capacitance again at 60 V.
- No 4–30 V voltmeter module: the lockout of F6 keeps it off anyway.
