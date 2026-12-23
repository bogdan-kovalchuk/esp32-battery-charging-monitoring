# Battery monitor rev-a: production package

Voltage monitor for 6–24 V batteries with an ESP32-S3-WROOM-1, an ADS1115 and a Ra-02 LoRa module. The board has 4 layers,
62 x 50 mm, 1.6 mm thick, HASL finish, and 66 footprints, all on the top side. It is meant for hand assembly.

Reports go over Wi-Fi; the LoRa module is there for later use. The board measures the battery voltage only: it has no current
measurement and no NTC input.

**A 2 A inline fuse in the battery + lead is required.** A 12/24 V battery can deliver more into a
short than the fuse on the board can interrupt. Section 3 of `03-documentation/ASSEMBLY-NOTES.md` says which fuse and where.

## Ordering

Upload `01-gerbers-for-order/battery-monitor-rev-a-gerbers.zip` to JLCPCB as a standard 4-layer board with a top stencil.
`01-gerbers-for-order/README-FABRICATION.md` has the settings for the quote page, the expected charges, the design facts and the
answers to questions the fab may ask.

JLCPCB offers no PCB assembly for delivery to Ukraine and LCSC takes no orders from Ukraine. The parts are therefore bought in
Ukraine or on AliExpress and soldered by hand.

## Contents

| Path | Content |
|---|---|
| `01-gerbers-for-order/gerbers/` | The ZIP unpacked: 10 Gerber layers, job file, PTH and NPTH Excellon |
| `01-gerbers-for-order/drill/` | Drill maps (PDF) and drill report: PTH 99 (smallest 0.30 mm), NPTH 6 |
| `01-gerbers-for-order/netlist-ipc356/` | IPC-D-356 netlist for the fab's electrical test |
| `01-gerbers-for-order/alt-drill-G85/` | Fallback if the fab asks for it: the J201 slots as G85 oval holes, otherwise the same ZIP |
| `02-components/battery-monitor-rev-a-bom.csv` | BOM exported from the schematic, see below |
| `02-components/battery-monitor-rev-a-components.xlsx` | Purchase workbook in Ukrainian, see below |
| `03-documentation/ASSEMBLY-NOTES.md` | Soldering order with a test per stage, battery leads and mounting, connector wiring, what the firmware must do, bring-up tests |
| `03-documentation/assembly-top.pdf`, `assembly-top.html` | Top assembly drawing with a 3:1 quadrant map; interactive map |
| `03-documentation/assembly-bottom.pdf` | Bottom view, mirrored. Legends only, no parts on this side |
| `03-documentation/battery-monitor-rev-a-pos-kicad.csv` | Position file, top side, mm (59 parts) |
| `03-documentation/battery-monitor-rev-a-schematic.pdf` | Schematic, root + 5 sheets |
| `03-documentation/render-top.png`, `render-bottom.png`, `battery-monitor-rev-a.step` | 3D renders and STEP model |
| `manifest.sha256` | SHA-256 of every file in this folder |

The BOM is grouped by value, footprint and MPN: 40 groups, 62 references, no DNP. 59 parts are soldered; J101 is a pair of wire
pads, TP102 and TP103 are test pads. The `Note` column is the schematic field of the same name.

The workbook follows the MPNs of the schematic, except U101: it orders LMR38010SQDDARQ1, see 2.1 of the assembly notes. It
calculates with formulas. `Плата` has one line per BOM group; the number of boards is set in `Інструкція`!C5 (default 5). `Список покупок` groups the parts by shop, `Кошики` has the totals per shop, `Набори` the 0603
E24 resistor book, `Поза платою` what is needed outside the board (voltmeter module, XH housings and contacts, nylon M3
hardware, inline fuse and holder) and `Пропозиції` every offer and search link. Most lines are from IMRAD; U101, U301, F501, L101,
R305 and U202 are from VD MAIS; U201 and U401 came from existing stock. Stock and prices were checked on 2026-10-25: 9137.32 UAH for 5 boards
without delivery, of which 808.56 UAH for the lines outside the board. Check them again on the order date.
The remark at H1–H4 in the workbook gives 4.45 mm from H3 to F101 pad 2; 3.78 mm is right.

## Revisions

A board revision is named by the first digits of the SHA-256 of `battery-monitor-rev-a.kicad_pcb`. The bottom
silkscreen still shows `2026-10-23  4L`; the board was changed after that date.

| Date | Board | Change |
|---|---|---|
| 2026-10-20 | `1e59116f` | First package of the 62 x 50 mm 4-layer board. An earlier layout with RESET, BOOT and USER buttons, a UART header and two spare headers was reworked on 2026-10-18: SW201, SW202, SW501, J202, J501, J502, R207, R211, R309 and R310 are gone, J504 takes an external button |
| 2026-10-22 | `81057c2e` | Vias moved out of SMD pads, C402 moved to U401, silkscreen text at least 1.0/0.15 mm |
| 2026-10-23 | `22731ea4`, `f26090a2` | New silkscreen legends and assembly drawing |
| 2026-10-25 | `98f3c7e2`, `0eb3bae2` | Parts changed to what is in stock in Ukraine. F101 is now a NANO2 0451002.MRL (was 0466002.NRHF, 1206) and R511 a 2512 RC2512JK-074R7L (was a 1206 ERJ-P08J4R7V), both with a new footprint; one GND via added. Same land, other part: D101 B1100-13-F (was SS110), D501 LTST-C191KGKT, D502 KP-1608SURCK, J201 USB4105-GF-A, L101 SRN6045-220M |
| 2026-10-26 | `cf1b4365` | The 12 thermal-pad holes of U201 go from 0.20 to 0.30 mm, because 0.20 mm costs extra at JLCPCB. Finish HASL instead of ENIG. PTH drill, drill report and maps, IPC-D-356, STEP and the ZIP rebuilt. The fabrication files, renders and STEP in this package are from this board |
| 2026-12-22 | `12b7c9ed` | Texts only: schematic notes, component fields, footprint descriptions, two footprints now called `Ra-02_Castellated` and `KF126-5.0-2P`. Schematic PDF, assembly drawings, BOM and position file exported again, workbook notes updated. Gerbers and drill files exported from this board differ in date lines only |
| 2026-12-24 | `12b7c9ed` | Schematic redrawn for readability, its PDF exported again, documents edited. Circuit, board, BOM and fabrication files unchanged |

All files are exported with KiCad 10.0.6. DRC with schematic parity gives 0 errors, 0 unconnected items and 0 parity issues. The 7
remaining warnings are `lib_footprint_mismatch` on U201, J201, U401, L101, TP102, TP103 and R511, whose silkscreen or holes
differ from the library on purpose: never run "Update footprints from library" on them. Project-local copies of these footprints
are an item for a rev-b.

Do not rename or edit the Gerber files, the job file refers to them by name. After any change of the board export the whole
package again.

## Errata

These component fields are wrong. The first three are the `Note` column of the BOM, the last two a hidden schematic field. They
are left as they are because they are also stored in the board file. No part, value or connection is affected.

| Part | Field says | Correct |
|---|---|---|
| R511 | partial-short case 1.8 W for <= 5 s = 8.9 J | up to 2.6 W for <= 5 s, about 13 J (calculated with 0.75 A and 4.7 ohm), still well below the 31 J the part is rated for. The field assumes a partial short of about 0.6 A. The worst case is just below 0.75 A, 3 x the F501 rating, where the fuse may still take up to 5 s; at a 5.25 V battery even a dead short can be that low |
| F501 | cold 0.710 ohm, melting I2t 0.0010 A2s, 300 % <= 0.2 s (Littelfuse 466 Rev. 12/19/13) | cold 0.691 ohm, melting I2t 0.0022 A2s (Littelfuse 466 Rev. 12/17/18); 200 % <= 5 s is right |
| L101 | Isat 1.9 A, above the LMR38010 1.6 A typ limit | above the typical limit, but only equal to its 1.9 A maximum (SNVSC73B 7.5) |
| U301 | `UA_Source`, a hidden field: 374.63 UAH at Digi-Key via VD MAIS | that price is without VAT, 449.56 UAH with VAT |
| R304 | `UA_Source`: 200 V | the `Note` of the same part says 150 V. Not checked against the datasheet; the divider sees 31 V |
