# ELRS motor controller for a 3D-printed excavator

A single board that drives a 3D-printed RC excavator ([ProfessorBoots](https://professorboots.com) design) from an ExpressLRS receiver:
seven brushed motors with forward and reverse, a coupler servo, battery telemetry back to the radio,
status lights and work lights. It replaces the separate ESCs and 8-channel receiver in the original build.

![Board render](docs/board-3d.png)

| In the excavator | Holder with battery and receiver |
|---|---|
| ![Board inside the excavator, shell open](docs/fit-open.png) | ![Holder with board, battery and receiver](docs/holder-assembled.png) |
| ![Cut through the shell](docs/fit-section.png) | ![See-through shell](docs/fit-xray.png) |

> **Status:** designed, reviewed and ready to order, but **no board has been built yet** and the firmware has
> only run on a simulated chip. Build the first one slowly (see [Bring-up](#bring-up)).

**Revisions**

- **Rev 0.3** (the files in this repo, not yet built): small changes that make the board easier to assemble and debug.
  No change to features or pins. The firmware's current scale changed to match R101 to R701.
  - Each motor driver now has 10 uF right at its power pin (C105 to C705, was 100 nF; the nearest 10 uF used to be about 8 mm away).
  - C28, 100 nF, added at the USB protection chip U5.
  - Test points for the shared motor fault and sleep lines (FLT, SLP), the I2C bus (SDA, SCL) and the receiver
    link (RX, TX, named from the STM32's side).
  - Three fiducials (alignment dots for the assembly machine).
  - Cleaner silkscreen: part numbers of the motor drivers and small resistors and capacitors are gone (see the KiCad
    files for those), and labels have more room. The servo header is now marked COUPLER (bucket lock / quick attach).
    A few short traces tidied, no circuit change.
  - Cheaper assembly parts: R101 to R701 are 1.2 k (was 1.1 k), so the motor current limit is 2.75 A (was 3 A). D1 and D2
    are equivalent parts without JLCPCB's extended-part fee. U5 is an SRV05-4 (was USBLC6-2SC6), with two short traces
    under it that carry the USB data lines. U3 is an XC6206 (was AP2127K).
  - Placement file: Q1 and Q2 moved 0.75 mm toward their leads. In JLCDFM's viewer they sat too high on their pads.
  - Passed JLCDFM's board and assembly checks on 2026-12-22, apart from known flags that don't apply to this board.
- **Rev 0.2** (never built): R2, the 2 mΩ current shunt, moved 0.8 mm right and 1.0 mm up. That gives it
  2.2 mm to Q2 and 2.5 mm to R3/R4 (was 1.4 / 1.5 mm). JLCPCB's assembly check flagged R2 on rev 0.1 for "insufficient
  spacing between components" and left it off. No circuit change.
  Footprints fixed after a [JLCDFM](https://jlcdfm.com/) assembly check, where the parts' metal ends missed their pads:
  R2 now uses Vishay's WSL2512 land pattern (the old pads missed the long low-ohm terminations), Q1/Q2 lead pads
  are 0.8 mm longer, and L1, D6 and FB1 have slightly larger pads. Schematic part numbers now match the JLCPCB
  assembly BOM. From JLCDFM's board check: the 14 paired power vias are 0.2 mm apart (was 0.1 mm), silkscreen is
  0.16 mm everywhere (was 0.12 mm), and silkscreen lines stop short of vias and pads.
- **Rev 0.1** ([release v0.1.0](https://github.com/tedre191/excavator-elrs-controller/releases/tag/v0.1.0)): never
  built. The order was cancelled because R2's pads didn't fit the part. Use rev 0.3 instead.

## Features

- **7 brushed DC motors**, TI DRV8876 drivers, 2.75 A current limit each, per-motor current sensing and
  jam cut-off (bucket, stick, thumb, boom, swing, right track, left track)
- **Boom** runs two actuators from one channel (two plugs on driver 4)
- **Coupler servo**, 5 V
- **ExpressLRS / CRSF** receiver on a JST XH plug (pin order and holder made for a RadioMaster XR2 Nano)
- **Battery telemetry** over CRSF: voltage, current, mAh used, percent left (INA219 + 2 mOhm shunt)
- **3S LiPo** in through an upright XT60, 10 A blade fuse, reverse-polarity protection, slide power switch,
  surge protector
- **STM32G431RB**, flashed over USB-C (built-in bootloader) or SWD
- Status LEDs for battery, 5 V and 3.3 V, an RGB status LED, buzzer, work-light output, expansion header
- 4-layer board, 85.6 x 99.6 mm, shaped to fit the excavator's electronics tray, with a 3D-printed holder

## Repository layout

| Folder | Contents |
|---|---|
| [`hardware/`](hardware) | KiCad 10 project: schematic (5 sheets), board, project library (symbols, footprints, 3D models) |
| [`firmware/`](firmware) | Bare-metal C firmware, unit tests and a chip simulator. See [firmware/README.md](firmware/README.md) |
| [`mechanical/`](mechanical) | Holder STL and the script that generates it |
| [`manufacturing/`](manufacturing) | JLCPCB Gerbers (zip), assembly BOM and placement file, [pictures drawn from the Gerbers](manufacturing/gerber-preview/0-overview.png) |
| [`bom/`](bom) | LCSC parts order for hand assembly |
| [`docs/`](docs) | [Design notes](docs/design.md), [final review](docs/review.md), renders and pictures |

## Ordering

1. **Boards:** upload `manufacturing/excavator-gerbers-jlcpcb.zip` to JLCPCB. 4 layers, 1.6 mm, FR-4,
   lead-free HASL or ENIG. Turn on "Confirm Production file".
2. **Parts, hand assembly:** upload `bom/lcsc-order-1-board.csv` to LCSC's BOM tool and set the multiplier
   to the number of boards. It has every part on the board, plus the cable side of the JST XH plugs
   (housings and crimp terminals; you need an XH crimp tool). Remove lines for anything you already have.
3. **Or JLCPCB assembly** of the 131 top-side SMD parts: upload
   `manufacturing/jlcpcb-assembly/excavator-bom-jlcpcb.csv` and `excavator-cpl.csv`. Rotations are already
   corrected for JLCPCB's part models. Turn on "Confirm Parts Placement" and check every pin-1 dot sits on
   the silkscreen triangle. You then only need the through-hole parts from LCSC:
   `bom/lcsc-order-through-hole-1-board.csv` (same multiplier trick).

Also needed: M3 x 6 screws, a right-angle XT60 extension, an ELRS receiver, AWG 22 motor leads with
JST XH plugs, and a 10 nF capacitor across each motor's terminals.

## Firmware

Builds with `arm-none-eabi-gcc` (WSL/Linux): `cd firmware && sh build.sh`. Flash `build/excavator.bin`
with STM32CubeProgrammer over USB (hold BOOT, tap RESET) or with an ST-LINK on the SWD header.
Behavior, radio settings and tests are in [firmware/README.md](firmware/README.md).

## Bring-up

1. Inspect for bridges, especially the motor drivers and the STM32.
2. Motors unplugged. Power through the fuse and check the test points: BATT, 5 V, 3.3 V.
   FLT should read about 3.3 V; low means a motor driver reports a fault.
3. Flash the firmware. The RGB LED blinks blue while waiting for the receiver.
4. Connect the receiver, bind, check telemetry on the radio.
5. Connect one motor, check direction and the jam cut-off, then the rest.

## Regenerating outputs

From `hardware/`, with KiCad 10's `kicad-cli`:

```sh
kicad-cli sch erc --severity-all excavator.kicad_sch
kicad-cli pcb drc --schematic-parity --severity-all excavator.kicad_pcb
kicad-cli pcb export gerbers -o ../manufacturing/gerbers/ -l "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts" --subtract-soldermask --no-x2 --check-zones excavator.kicad_pcb
kicad-cli pcb export drill -o ../manufacturing/gerbers/ --format excellon --excellon-units mm --excellon-zeros-format decimal --excellon-oval-format alternate --excellon-separate-th excavator.kicad_pcb
```

Then zip the 13 Gerber and `.drl` files (not the `-drl_map` and `.gbrjob` files) into
`manufacturing/excavator-gerbers-jlcpcb.zip`. The loose `manufacturing/gerbers/` folder is not tracked.

A fresh placement export needs the rotation and offset corrections listed in
[docs/design.md](docs/design.md) before it goes to JLCPCB.

## Credits

- Excavator: the 3D Printed RC Excavator by [ProfessorBoots](https://professorboots.com) ([original code on GitHub](https://github.com/ProfBoots/Mini_Excavator)).
  This project only replaces its electronics; the excavator's own files are not included here.
  Get them, and the build guide, from ProfessorBoots.
- `firmware/lib/` holds unchanged files from Arm CMSIS and ST's cmsis-device-g4, under their own licenses.

## License

- Hardware (`hardware/`, `mechanical/`, `manufacturing/`, `bom/`, `docs/`): [CERN-OHL-P-2.0](LICENSES/CERN-OHL-P-2.0.txt)
- Firmware (`firmware/`, except `firmware/lib/`): [MIT](LICENSES/MIT.txt)
- `firmware/lib/`: Arm's and ST's own licenses, included there

See [LICENSE](LICENSE).
