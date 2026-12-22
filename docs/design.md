# ELRS motor controller: design notes

Status: schematic complete, ERC 0 errors and 0 warnings. All 7 motors share
hardware/motor_channel.kicad_sch. The board is placed and routed, DRC 0; no board has been built. The pin map was
checked against ST datasheet DS12589 rev 6. Firmware is written and is tested on a simulated chip, not on a real one.

## Requirements

- 7 brushed DC motors, under 2 A stall each at 12 V, forward and reverse
- 1 micro servo, 3.7 g, 5 V
- Hand assembled: leaded parts and 0805 or larger where possible; hot air
  available for the motor drivers (to be bought)
- 3S LiPo input (about 9 to 12.6 V)
- External ELRS receiver over CRSF
- Battery voltage and total current sent back as CRSF telemetry
- Per-motor current sensing for jam detection

## Channel map

The board controls a [ProfessorBoots](https://professorboots.com) 3D printed excavator. Channels come from the EdgeTX
"Excavator" model (model00.yml).

| RC channel | Function | Output | Signals |
|---|---|---|---|
| CH1 | Bucket | Motor 1, J101 | BUCKET_* |
| CH2 | Stick | Motor 2, J201 | STICK_* |
| CH3 | Thumb | Motor 3, J301 | THUMB_* |
| CH4 | Boom | Motor 4, J401 and J402 | BOOM_* |
| CH5 | Coupler (switch SD) | Servo | COUPLER |
| CH6 | Swing | Motor 5, J501 | SWING_* |
| CH7 | Right track | Motor 6, J601 | RTRACK_* |
| CH8 | Left track | Motor 7, J701 | LTRACK_* |

Boom: two actuators wired in parallel on driver 4. Rated draw is at most 1.4 A for the
pair. If both stalled at 2 A, the driver would hold the total to 2.75 A.
Bench test, 2026-12-22, 12 V: both actuators stalled together drew at most 1.2 A.

## Linear actuators

AliExpress item 1005013600412493, model AL08. Seller's figures: 12 V, 0.2-0.7 A rated, 5 W,
9.5 mm/s, 96 N, built-in limit switches. Stall current is not listed.

- At the end of travel the limit switch cuts the motor, so current falls to about zero
- A jam in mid-stroke shows up as high current instead

## Track and swing motors

JSX100-370 worm gear motor, 12 V, 65 RPM, 6 mm shaft. Seller figures: 0.2 A rated; 1 A and
1 kg.cm stalled (stall figures are from 62 RPM listings of the same model). No datasheet found.

- The worm gear is self-locking, so it holds position unpowered and stops abruptly: ramp speed down

## Main parts

| Block | Choice | Notes |
|---|---|---|
| MCU | STM32G431RBT6 (LQFP64) | Bench board: NUCLEO-G431RB |
| Motor drivers | 7x DRV8876 | PH/EN mode: 1 PWM + 1 direction pin each. Underside thermal pad: needs hot air or a hotplate |
| Battery sensing | INA219 (SOIC-8) + 2 mOhm, 1 %, 2 W shunt | I2C 0x40, PGA /2, Kelvin sense traces. Chosen over INA226 for easier soldering |
| Logic supply | AP63205WU 5 V 2 A buck, then XC6206P332MR LDO (200 mA) | Also powers the receiver |
| Servo supply | Shares the 5 V buck | Micro servo only; filter and bulk capacitor at its connector |
| Programming | SWD header, optional USB-C | USB 5 V (VBUS) and the buck are diode-ORed into the 3.3 V LDO only |

## Part numbers

LCSC stock and single-unit prices seen on 2026-12-19. They change, so recheck when ordering.

| Ref | Part | LCSC | Stock | Price |
|---|---|---|---|---|
| U4 | STM32G431RBT6 | C431633 | 1,884 | $4.01 |
| U101-U701 | DRV8876PWPR | C575551 | 17,689 | $0.74 |
| U1 | INA219AIDR | C138706 | 7,196 | $1.03 |
| U2 | AP63205WU-7 | C2071056 | 18,311 | $0.47 |
| U3 | XC6206P332MR-G (Torex) | C5446 | 960,225 | $0.13 |
| U5 | SRV05-4 (hand build: USBLC6-2SC6, C7519) | C7420376 | 488,676 | $0.08 |
| Q1, Q2 | AOD403 (AOS) | C28969 | 26,737 | $0.46 |
| D1 | BZT52B15 (hand build: BZT52C15, C173427) | C22395570 | 99,982 | $0.02 |
| D2 | SMBJ15A, hongjiacheng (hand build: Littelfuse, C83846) | C19077569 | 37,041 | $0.05 |
| D3, D4, D9 | SS14 | C2480 | 2,226,950 | $0.02 |
| L1 | CKNR6045Z-4R7MC, 4.7 uH, 3.6 A | C55096172 | 22,060 | $0.05 |
| R2 | 2 mOhm 1 % 2 W 2512, WSL25122L000FEA18 | C844691 | 28,598 | $0.18 |
| FB1 | MPZ2012S601AT000 | C21519 | 147,880 | $0.03 |
| J1 | XT60PB-M (upright) | C19268037 | 24,985 | $0.25 |
| J2 | hanxia HX-TYPE-C 16P 180 LC-B H10.0 (upright, through-hole) | C49261584 | 1,345 | $0.34 |
| J4 | B4B-XH-A | C144395 | 355,030 | $0.05 |
| Motor plugs | B2B-XH-A | C158012 | 282,520 | $0.04 |
| F1 | Keystone 3568 clip | C5249699 | 9,921 | $1.67 |
| SW3 | SOFNG SS-12D00-G3 slide switch | C22355741 | 10,113 | $0.05 |
| BZ1 | YUEXIN TMB12A05, 5 V active buzzer, 12 x 9.5 mm | C781860 | 6,010 | $0.25 |
| Q3, Q4 | AO3400A | C20917 | 736,055 | $0.08 |
| J6 | B3B-XH-A | C144394 | 288,990 | $0.05 |
| C1 | 470 uF 35 V 10x13 mm, ERG35V470M10X13 (ESR not checked) | C47344180 | 56,100 | $0.12 |
| C27 | 220 uF 35 V 8x11.5 mm, Rubycon 35YXJ220M8X11.5, 130 mOhm | C88851 | 122,715 | $0.10 |
| C24 | 220 uF 16 V 6.3x11 mm, 16ZLH220MEFC6.3X11 | C338177 | 42,900 | $0.07 |
| 10 uF 1206 | CL31A106KAHNNNE | C9807 | 1,188,910 | $0.04 |
| 22 uF 1206 | CL31A226KPHNNNE | C5672 | 97,385 | $0.06 |
| 100 nF 0805 | CL21B104KBCNNNC | C1711 | 1,209,400 | $0.01 |
| 10 uF 25 V 0805 (C105-C705) | CL21A106KAYNNNE | C15850 | 1,588,620 | $0.02 |
| 100 nF 0603 (C28) | CC0603KRX7R9BB104 | C14663 | 807,500 | $0.01 |
| 1 uF 0805 | CL21B105KAFNNNE | C116352 | 293,250 | $0.02 |
| 1.2 k 1 % 0805 (R101-R701) | 0805W8F1201T5E | C17379 | 1,103,648 | $0.01 |

All parts picked on 2026-12-20; the full list with codes is in bom/lcsc-order-1-board.csv, quantities for
one board (upload it on LCSC's BOM tool and set the multiplier to the number of boards). It is generated from the board, so every part is covered. Also added then: SW1, SW2 Omron
B3F-1020 (C722171, joined legs match the footprint), 10 A fuse Littelfuse 0297010.WXNV (C151094), 10 nF C1710,
22 nF C1729, UNI-ROYAL 0805 resistors, KENTO KT-0805G green LEDs (C2297), hanxia pin headers.
Since v0.2.0 the order lists (full and through-hole) also have the JST XH sockets (J4, J6, J101-J701), pin
headers (J3, J5, J7), power switch SW3 and buttons SW1, SW2, plus the cable side of the XH plugs: XHP-2 x8
(C144401), XHP-3 (C144402), XHP-4 (C144403) and 23 SXH-001T-P0.6 crimp terminals (C140573). The 10 nF
capacitors for the motor terminals are in bom/lcsc-optional-motor-caps.csv.
Substitutes for these parts must match the footprints: JST XH top-entry (B2B/B3B/B4B-XH-A, 2.5 mm pitch), 2.54 mm headers,
a slide switch with 3 pins 2.5 mm apart (SS-12D00 type), and 6 x 6 mm through-hole buttons with legs
6.5 x 4.5 mm apart. On the buttons, the legs 6.5 mm apart must be the ones joined inside: check with a meter.

Every part in the schematic and board carries LCSC, MPN and Manufacturer fields (hidden), matching the order
file (with the five same-size LCSC-stocked equivalents listed below). The 10 A fuse that goes in F1 is not a schematic part,
so it is only in the order file.

JLCPCB assembly files (optional, top side, 131 SMD parts): manufacturing/jlcpcb-assembly/excavator-cpl.csv and
excavator-bom-jlcpcb.csv. The assembly BOM uses five JLCPCB basic parts to avoid extended-part fees: 100 nF
C49678, 22 uF 25 V C12891, ferrite C1017 (Sunlord GZ2012D601TF), 10 uF 50 V 1206 C13585 and 1 uF 50 V 0805
C28323. Since rev 0.2 the schematic and board fields carry these same parts. LCSC itself does not stock C49678
or C1017, so the hand-build LCSC order keeps same-size equivalents: C1711, C5672, C21519, C9807, C116352.
The CPL rotations are corrected for JLCPCB's part models (checked against their placement preview on
2026-12-20, full render rechecked part by part): Q3, Q4, U3 +180 degrees; U1, U2, U4, U5 and U101-U701 -90 degrees from KiCad's export. A fresh
KiCad export needs the same corrections. Positions are KiCad's footprint origins, all on the package centres
except Q1, Q2 (TO-252), which the CPL moves 1.6 mm toward the leads (Mid Y -62.8 instead of KiCad's -61.2).
KiCad's origin is 0.85 mm toward the tab from the package centre. Rev 0.1 and 0.2 corrected only that (-62.05), but in
JLCDFM's viewer (2026-12-22) the model still sat about 1 mm high, its tab 0.4 mm past the pad. At -61.2 Q2's
leads missed their pads ("pin without pad"). -62.8 is close to centred in that viewer (-63.0 is exact) and still leaves
about two thirds of each foot on its pad if JLCPCB places by the real package centre instead.
AOS drawing PO-00009: 10.03 mm from tab to lead tips, feet 1.52 mm long.

Since rev 0.3 the silkscreen shows no part numbers for U101-U701 or the small resistors and capacitors (R2 keeps its
number). Look those up in KiCad.

Silkscreen on the board is trimmed around vias and pads, and all silkscreen is at least 0.16 mm wide. So DRC
reports 32 "footprint differs from library" warnings (connectors, electrolytics, test points, fiducials, U2, U4, D4, SW3).
These are expected. Do not run "Update footprints from library" on those parts, or the trims are lost.
On 2026-12-22 five more parts moved off JLCPCB's extended-part fee: R101-R701 to a basic 1.2 k (was 1.1 k), U3 to a basic XC6206P332MR
(was AP2127K-3.3), and D1, D2 and U5 to "promotional extended" parts, which carry no fee. No fee-free part fits the rest: inductor, shunt, RGB LED,
Q1/Q2 and U2, plus the main chips. U5 is now an SRV05-4 (was USBLC6-2SC6). It does not join pins 1-6 and 3-4 inside,
so two short traces under the chip do that. Either chip works on this board; the hand-build list keeps the USBLC6-2SC6.

Gerbers for JLCPCB: manufacturing/excavator-gerbers-jlcpcb.zip (exported 2026-12-22 with kicad-cli: Protel
extensions, no X2, mask subtracted from silkscreen, separate PTH/NPTH Excellon drill files in mm). 4 layers,
1.6 mm, 85.6 x 99.6 mm, smallest hole 0.30 mm, smallest track 0.20 mm. Re-export after any board change.

Footprints checked against the makers' drawings on 2026-12-20: USB-C (pins 2.0 mm long, so they come through
the 1.6 mm board), power switch, XT60 (7.2 mm pitch, upright), fuse holder, inductor pads, RGB LED pinout,
buzzer and buttons.

## Motor driver choice

DRV8876PWPR was chosen over DRV8874PWPR: in stock, about $0.74 instead of $5.78, and the
motors draw little enough. Pinout and mode settings are the same, but the IPROPI resistor and
the thermal pad differ (3.3 x 3.3 mm, TI PWP0016A), so the two need different footprints.

| | DRV8874 | DRV8876 |
|---|---|---|
| On resistance, high + low side | 0.2 Ohm | 0.7 Ohm |
| Peak output current | 6 A | 3.5 A |
| IPROPI gain | 455 uA/A | 1000 uA/A |
| IPROPI resistor for a 3 A limit | 2.4 k | 1.1 k |
| Temperature rise at 0.7 A / 1.4 A / 2 A | 4 / 17 / 35 C | 15 / 61 / 124 C |

Rise = I2R x about 44 C/W (TI's DRV8876 figure, used for both; typical resistance at 25 C). Real rise is
higher when hot. At a sustained 2 A the DRV8876 gets close to thermal shutdown.

## Board outline

![Board outline on the holder](board-outline.png)

Measured from excavator-holder-fitted.stl. Coordinates are the STL's, in mm. The battery box
stays; the ESC dividers and receiver walls go.

- L shape: (-6.5,-1) (69.5,-1) (79,-10.5) (79,-100.5) (28.5,-100.5) (28.5,-53) (-6.5,-53)
- In hardware/excavator.kicad_pcb: KiCad x = STL x + 106.5, KiCad y = 49 - STL y
- Mounting holes H1-H5 are 3.2 mm (M3), locked, and exist only on the board
- Centres are 5 mm from the board edges (H4 4.6 mm, next to the receiver plug). A 6.5 mm circle around each is free of tracks, vias and ground copper on both outer layers, for the screw head (no washer) and the standoff. KiCad enforces it with rule areas
- Overall 85.5 x 99.5 mm, 6721 mm2. Component courtyards total 3131 mm2, about 47 %
- Holder screws to the excavator stay at (64.5,-23.5) and (40,-97.5). They do not hold the board:
  a 7 mm hole and a 7 mm wide edge notch give access to them with the board fitted
- Board standoffs, M3, H1-H5: (-1.5,-6), (-1.5,-48), (74,-14.5), (74.45,-95.9), (33.5,-89)
- The 30 x 21 mm end of the holder has a zip tie cradle for a RadioMaster XR2 Nano (listed as 16 x 12 x 6 mm):
  solder pads towards the board, antenna at the far end pointing up. Wrap it in heat shrink, put a thin strip of foam
  tape under it, and run a 2.5 mm zip tie through the tunnel, between antenna and button. 20 mm free above it
- Old ESC dividers were 36 mm tall, receiver walls 12 mm: put tall parts in the ESC area

![New holder](holder.png)

![Holder with board, receiver and battery](holder-assembled.png)

Also [from above](holder-assembled-top.png) and the [receiver](holder-receiver.png). Battery: More Volts 3S1P 5000 mAh,
78 x 44.3 x 41.8 mm. Its lead leaves at the open end of the bay and joins an extension with a right-angle XT60

## Fit in the excavator

![Shell open](fit-open.png)

![Cut through the shell](fit-section.png)

Also [see-through](fit-xray.png). The ProfessorBoots Body and Lower Body STLs, placed by the holder screw holes
and the hinge holes, with the final board, holder, battery, receiver and leads. Cab, boom and motors are not
in the model. Heights below were measured with 5 mm standoffs.

- Nearest shell wall to the board edge: 2.0 mm, next to USB-C
- Free height above the XT60: 23 mm, for the mating plug and its wires
- Free height above USB-C: 19 mm. Open the shell to program
- Free height above the motor plugs: 27 to 32 mm
- Taller standoffs take the same amount off every height

## Parts placement

![Top side](board-top.png)

2026-12-20: all 157 parts on the top side, board routed. Back side: artwork and a wiring card.

![Back side](board-back.png)

- Plugs wrap around the open corner, where the cables come out. Upper side: battery, bucket,
  stick, thumb, boom 1, boom 2, servo. Leg side: swing, right track, left track
- Each driver sits behind its connector, with the same part layout for all seven
- Battery plug is upright, XT60PB-M: body 16 mm tall, 4.3 mm legs, rated 20 A. Positive is the
  square end, on the left. Allow extra height for the mating plug and its wires
- The XT60 lies along the x axis below the fuse, + on the left, so the long sides are free to grip
- The seven 10 nF current filters sit next to the STM32 in one column,
  C102 to C702 from top to bottom, each with its own ground via.
  Their 1 k resistors stay at the drivers
- C27 sits between the track drivers and the STM32, on an extended tab of the +BATT plane
- Fuse, Q1, shunt and C1 run left to right along the top; the STM32 sits in the leg
- USB-C and the receiver connector are by the bottom edge, next to the free receiver bay
- USB-C stands upright, 10 mm tall, so the cable plugs in from above and clears the bay wall.
  All its pins go through the board: solder from the back, pins 1.0 mm apart
- The USB-C footprint was drawn from the maker's drawing (KiCad has none). The 3D models of it and the power switch, also from the makers' drawings, are in hardware/lib/excavator.3dshapes.
  Rechecked against the drawing on 2026-12-20: pin positions, holes and pin length all fit
- Power switch is in the top left corner, handle left = on. Buzzer top right, lights plug on the right
  edge, expansion header under the STM32, test points next to the 7 mm access hole
- The switch footprint was drawn from the maker's drawing, rechecked against it on 2026-12-20
- References of the small parts around the drivers are on the F.Fab layer only, for lack of room

## Layers and routing rules

![Copper layers, drawn from the Gerbers](../manufacturing/gerber-preview/0-overview.png)

4 layers, 1.6 mm, JLCPCB stackup JLC04161H-7628 (1 oz outer, 0.5 oz inner). Check the stackup
against the fab's current one before ordering.

| Layer | Use |
|---|---|
| F.Cu | Parts, battery path copper, motor outputs, signals; ground elsewhere |
| In1.Cu | Unbroken ground plane; a rule blocks tracks here |
| In2.Cu | Battery voltage under the drivers, 3.3 V under the STM32, 5 V top right and down the right side, ground at the right edge |
| B.Cu | Signals, ground elsewhere; a second BATT_IN area under the first |

| Net class | Nets | Track | Via (pad/drill) |
|---|---|---|---|
| Battery input | BATT_IN, BATT_FUSED, VBAT_PROT, VBAT_SW | 3.0 mm | 0.8/0.4 |
| Motor power | +BATT, motor outputs (1.0 mm on the OUT_B side, the widest that fits), LIGHTS_OUT | 1.2 mm | 0.8/0.4 |
| 5V supply | +5V, LDO_IN, SW | 0.8 mm | 0.8/0.4 |
| 3V3 supply | +3V3, VBUS, VDDA | 0.3 mm | 0.6/0.3 |
| USB | USB data | 0.2 mm, 0.2 mm gap | 0.6/0.3 |
| Default | everything else | 0.2 mm | 0.6/0.3 |

- Custom rules are in hardware/excavator.kicad_dru
- Each driver's VM pin and capacitors join In2 through 4 vias. Driver 4 has two of them further right, to clear the signal bundle
- R3 and R4 (current sense) each have their own thin track from the R2 pad, not from the pour
- All seven motor channels use one routing pattern, turned 90 degrees in the leg
- PWM, direction and current signals run as one parallel bundle on B.Cu; all corners are 45 degrees
- VSSA goes straight to the ground pad of C19, the VDDA capacitor
- Pads hemmed in by tracks (GND of Cx05, Rx01, Cx02, U3, U5, C16, R8, R10, TP4) join the pour solidly, so they need a hotter iron
- The bundle crosses the gap between the battery and 3.3 V areas on In2. Fine for 20 kHz PWM; a return path to keep in mind if a faster signal is added
- Neck motor tracks down to 0.4 mm only at the driver pins, then widen straight away

## Power path

XT60 -> 10 A mini blade fuse -> Q1 (reverse polarity) -> Q2 (power switch) -> shunt -> motor drivers and buck

- SW3 carries only a tiny gate current. On pulls both gates to ground through R1 (100 k)
- R21 (1 M) turns both MOSFETs off when the switch opens; C26 (100 nF) makes the turn-on gradual
- Switch off before plugging in the battery, to avoid the spark. Still unplug it for storage

- Bulk: C1 470 uF, 35 V at the input, C27 220 uF, 35 V by the swing and track drivers, both through-hole
- TVS: SMBJ15A (24.4 V clamp; the INA219 inputs must stay under 26 V)
- Each driver: 10 uF 0805 at the VM pin (Cx05), plus 10 uF 1206 (Cx06) about 8 mm away. TI asks for 0.1 uF at
  the pin plus bulk. Since rev 0.3 one 10 uF 0805 does the 0.1 uF's job in the same spot: about the same package
  inductance, more capacitance. Ceramics lose capacitance under voltage, so count on a few uF each at 12.6 V
- USB: 100 nF (C28, 0603) at pin 5 of the protection chip U5, with its own ground via
- Size the main copper path for 14 A (all motors stalled)
- 3.3 V load is about 20 mA, or 70 mA with 50 mA on the expansion header (estimates). U3 is rated 200 mA, but SOT-23 may
  only lose 250 mW, so keep the total under about 150 mA. Its input limit is 6 V (7 V absolute): 5 V sources only
- Motor current limit 2.75 A: 1.2 k IPROPI resistor, 3.3 V VREF

## Motor channel

- PMODE to GND (PH/EN mode): PWM = speed, DIR = direction, PWM low = brake
- IMODE to GND: fixed off-time current limit, automatic retry after overcurrent
- ISENSE: 1.2 V per amp, through 1 k + 10 nF to the ADC
- Motor connector: JST XH 2-pin
- Part numbering follows the motor: U101, C101... for motor 1, U201... for motor 2
- Project symbol and footprint (TI PWP0016A) are in hardware/lib

## Pin map

| Function | Peripheral | Pins |
|---|---|---|
| PWM: bucket, stick | TIM1 CH1, CH2 | PA8, PA9 |
| PWM: thumb | TIM15 CH2 | PB15 |
| PWM: boom, swing, right track, left track | TIM8 CH1-4 | PC6, PC7, PC8, PC9 |
| Coupler servo (50 Hz) | TIM4 CH4 | PB9 |
| CRSF TX / RX | USART3, 420000 baud | PB10 / PB11 |
| INA219 SCL / SDA | I2C1 | PA15 / PB7 |
| Current: bucket, stick, thumb, boom, swing, right, left | ADC1 IN6, 7, 8, 9, 1, 2, 3 | PC0, PC1, PC2, PC3, PA0, PA1, PA2 |
| USB D- / D+ | USB | PA11 / PA12 |
| SWDIO / SWCLK | SWD | PA13 / PA14 |
| Direction: bucket, stick, thumb, boom, swing, right, left | GPIO | PB2, PB1, PB0, PC5, PB12, PB13, PB14 |
| MOT_nSLEEP | GPIO, 10 k pulldown | PC4 |
| MOT_nFAULT | GPIO, 10 k pullup | PA7 |
| RGB status LED: red, green, blue (low = on) | GPIO | PC12, PC11, PD2 |
| Buzzer (high = on) | GPIO | PB5 |
| Work lights (high = on) | GPIO or TIM2 CH2 for dimming | PB3 |
| Expansion header | ADC or GPIO (no full UART or SPI) | PA3, PA4, PA5, PA6 |
| BOOT0 button / reset button | | PB8 / PG10 |

Some pins were swapped on 2026-12-20 so the tracks do not cross. nFAULT lost its timer break input:
the drivers protect themselves, and the firmware polls the line.

PA10 is left free on purpose: the ROM bootloader listens on it (USART1 RX).
No crystal: CRSF uses the internal 16 MHz oscillator, USB uses HSI48 with clock recovery.

## Status LEDs

| LED | Shows | Resistor |
|---|---|---|
| D7 BATT | Battery connected, fuse good, polarity right | R17, 10 k |
| D8 5V | 5 V buck running; stays dark on USB power alone | R18, 1 k |
| D5 3V3 | 3.3 V present, from battery or USB | R7, 1 k |
| D6 STATUS | RGB, set by the firmware | R11 470 (red), R19 470 (green), R20 220 (blue) |

- D6 is XINGLIGHT XL-5050RGBC, LCSC C2843868. Its pinout differs from KiCad's LED_RGB symbol, so
  it has its own symbol in hardware/lib. Pin 1 is at the cut corner
- Solder D6 at 300 C for 3 s per pad at most (datasheet limit)
- The three pins have no hardware PWM: 7 plain colors, or more with software dimming
## Connectors

| Ref | Use | Pins |
|---|---|---|
| J1 | Battery, XT60 | 1 = negative, 2 = positive |
| J2 | USB-C, upright, programming | |
| J3 | SWD, 2.54 mm header | 3V3, SWDIO, GND, SWCLK, NRST |
| J4 | ELRS receiver, JST XH 4-pin | receiver RX, receiver TX, 5V, GND. Same order as the XR2 Nano pads, so the wires run straight |
| J5 | Coupler servo (bucket lock / quick attach), 2.54 mm header, marked COUPLER | signal, 5V, GND |
| J6 | Work lights, JST XH 3-pin, 1 A at most | battery +, lights -, 5V |
| J7 | Expansion, 2.54 mm header, 3.3 V levels | 3V3, PA3, PA4, PA5, PA6, GND |
| TP1-TP4 | Test points | BATT, 5V, 3V3, GND |
| TP5-TP10 | Signal test pads, 1 mm (rev 0.3) | FLT = MOT_nFAULT, SLP = MOT_nSLEEP, SDA, SCL, TX = CRSF_TX, RX = CRSF_RX (STM32 side) |
| FID1-FID3 | Fiducials for assembly, 1 mm dot, 2 mm mask opening. On the board only, not in the schematic | |

Lights: wire minus to pin 2, and plus to pin 1 (battery voltage) or pin 3 (5 V), never both.

## Firmware rules

- Stop all motors when CRSF packets stop
- Hardware pulldown on driver sleep, so motors stay off during boot
- Ramp direction changes over about 100-200 ms
- Send CRSF battery frame 0x08: voltage, current, mAh used, % remaining
- Status LED (D6), highest priority first when several apply:

| Color | Meaning | Pins low |
|---|---|---|
| Red | Motor driver fault (MOT_nFAULT low) | PC12 |
| Purple | A motor was stopped because it jammed | PC12, PD2 |
| Blinking blue | Waiting for the receiver, motors stopped | PD2 |
| Yellow | Battery low (stays until the next power-up), or battery sensor silent | PC12, PC11 |
| Blinking yellow | Battery empty or missing, motors stopped | PC12, PC11 |
| Green | Receiver linked, all normal | PC11 |

- Firmware is in firmware/; see its README for behavior and what is untested

## Open items

- [x] 2 A stall applies at 12 V; motors are brushed and need reverse
- [x] Servo is a 3.7 g, 5 V micro servo
- [ ] Measure actuator stall current, then set the firmware jam cutoff per motor
- [x] Pin map checked against ST's datasheet tables 12 and 13
- [x] Q1 pin order is gate, drain, source (AOS datasheet); status is full production
- [x] JST XH is rated 3 A with AWG 22 wire, so use AWG 22 for the motor leads
- [x] Motor driver: DRV8876
- [x] Pick the remaining small parts when ordering (bom/, 2026-12-20)
- [x] Margins kept above JLCPCB limits: text 1.0 mm tall with 0.15 mm strokes, vias 0.6/0.3 mm or larger, USB-C pads 0.8/0.45 mm (maker says 0.4 holes; enlarged so the pins still fit if JLCPCB drills 0.08 mm small), gaps 0.2 mm, copper 0.5 mm or more from the edge
- [x] Board outline and mounting holes are in the PCB file
- [x] The holder's two existing screws fasten it to the excavator and must not move
- [x] First parts placement is in the PCB file
- [x] 4 layers, copper areas and routing rules are set
- [ ] Solder 10 nF across each motor's terminals (not 100 nF, which heats the drivers at fast PWM)
- [x] Route the board
- [x] Holder: two plain support posts under the XT60, clear of its two pins, so unplugging does not flex the board
- [ ] Print the new holder: mechanical/excavator-holder-pcb.stl, made by mechanical/make_holder.py.
  M3 screws go straight into the plastic, no washers or inserts: standoffs 6.5 mm wide, 5 mm tall, pilot hole 2.7 mm
  (try it on a test print first). Use M3 x 6, hole 5 mm deep. M3 x 8 would need 7 mm, which goes right through the 2 mm floor
- [x] Clear height above the holder: measured in the 3D models, see "Fit in the excavator"
