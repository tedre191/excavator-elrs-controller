# Final review before ordering, 2026-12-20, repeated for rev 0.3 on 2026-12-22

Everything below was checked on the files as they are in this repository. No board has been built yet.

## Automatic checks

| Check | Result |
|---|---|
| ERC (schematic), all severities | 0 errors, 0 warnings, no exclusions |
| DRC (board), all severities, with schematic parity | 0 errors, 0 unconnected, 0 parity issues; 32 expected "differs from library" warnings (trimmed silkscreen) |
| Gerber zip vs a fresh export from the board | All 13 files identical (dates aside) |
| Firmware pins (`src/pins.h`) vs the schematic netlist | 33 pins, 0 differ |
| Firmware unit tests (`tests/run.sh`) | 4 146 379 checks, 0 failed |
| Firmware build (`build.sh`) | 6.6 kB flash, 0.7 kB RAM |
| Firmware on the simulated chip (`sim/run.sh`) | 31 scenarios, 235 checks, 0 failed |
| LCSC order vs the KiCad LCSC fields | All quantities match (parts on hand left out, fuse added; the list keeps other makers' equivalents, see design.md) |
| JLCPCB BOM vs the board | 131 parts, every code = KiCad field |
| JLCPCB CPL vs the board | All 131 positions and rotations = KiCad export + the listed corrections |

Rules switched off in the project: footprint filter/type mismatch, missing courtyard (every footprint has one
anyway), track not centred on via, four-way junction, single global label, simulation model. None hides a
real fault.

## Checked by hand

- **STM32G431RBT6:** all 64 pins against the LQFP64 pinout: power, VREF+ to VDDA, VBAT to 3.3 V,
  BOOT0 on PB8 with 10 k pulldown and button, NRST with 100 nF and button, USB on PA11/PA12, SWD on
  PA13/PA14, I2C1 on PA15/PB7, USART3 on PB10/PB11, current inputs on ADC channels
- **DRV8876 (x7):** pin 1 EN/PWM, 2 PH/DIR, 3 nSLEEP, 4 nFAULT, 5 VREF = 3.3 V, 6 IPROPI with 1.2 k,
  7 IMODE = GND, 8/10 outputs, 11 VM, 12-14 charge pump (100 nF, 22 nF), 16 PMODE = GND, heat pad to ground.
  Current limit 3.3 V / (1.2 k x 1000 uA/A) = 2.75 A
- **INA219:** address 0x40 (A0, A1 to ground), IN+ on the battery side of the 2 mOhm shunt, 10 Ohm +
  100 nF filter, bus voltage read at IN-
- **Power path:** XT60 -> fuse -> Q1/Q2 back to back (reverse polarity + switch), gate clamp zener with
  cathode on the source side, 1 M off / 100 k on (Vgs about -11.5 V at 12.6 V, limit 20 V), TVS cathode to +BATT
- **Supplies:** AP63205 (FB to 5 V, EN to VIN, BST 100 nF, 4.7 uH), XC6206P332MR (pin 1 GND, 2 out, 3 in) fed through SS14 diodes
  from 5 V or USB, so USB alone runs the STM32 for flashing
- **USB-C:** 5.1 k on CC1 and CC2, SRV05-4 on both data lines, with pins 1-6 and 3-4 joined by traces under it
- **Battery current, 12 A in total (simulated):** at most 23 mV lost in the +BATT plane and 16 mV in the ground plane
- **Outputs:** buzzer and lights through AO3400A with 10 k gate pulldowns, flyback diode on the buzzer,
  RGB LED common anode with 470/470/220 Ohm
- **Footprints vs makers' drawings:** USB-C, power switch, XT60, fuse holder, inductor, RGB LED, buzzer,
  buttons
- **JLCPCB placement preview:** every chip's pin 1 on the silkscreen triangle, every diode and LED the
  right way round, Q1/Q2 legs on their pads. Rechecked in JLCDFM on 2026-12-22 with the new D1, D2, U3 and U5.
  C1's "+" had been trimmed to look like a "-"; it is now a full "+" beside the positive pin

## Not covered

- Nothing has run on real hardware: the first board needs the slow bring-up in the README
- Motor stall currents are still guesses in `firmware/src/config.h`
- L1 has no 3D model at JLCPCB; it is placed by its pads (or hand-solder it)
- JLCPCB's own checks (production file and placement confirmation) still apply after upload
