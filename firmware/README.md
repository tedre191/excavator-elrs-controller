# Excavator firmware

For the STM32G431RBT6 on the ELRS motor controller board.

**State, 2026-12-20:** builds for the STM32 and passes all tests on a simulated chip. It has never run
on a real one. Do the first power-up with the motors unplugged.

## Build and flash

In Ubuntu (WSL), from this folder: `sh build.sh`. Needs `gcc-arm-none-eabi` and
`libnewlib-arm-none-eabi`. The result is `build/excavator.bin`, `.hex` and `.elf`.

- SWD: ST-LINK on the SWD header, with STM32CubeProgrammer
- USB: hold BOOT, tap RESET, flash to 0x08000000 with STM32CubeProgrammer, then press RESET

## Files

Start with `main.c`, then `control.c`.

| File | What it does |
|---|---|
| `src/config.h` | Every number to tune: jam currents, battery limits, ramp, motor direction |
| `src/main.c` | Start-up and the 1 ms loop |
| `src/control.c` | All decisions: may a motor run, how fast, what the LED and buzzer say |
| `src/crsf.c` | The ELRS receiver's protocol |
| `src/receiver.c` | Serial port to the receiver |
| `src/motors.c` | PWM, direction and sleep for the seven drivers |
| `src/motor_current.c` | Current of each motor |
| `src/battery_sensor.c` | Battery voltage and current from the INA219 |
| `src/board.c` | Clocks, watchdog, time, LED, buzzer, lights, servo, crash handling |
| `src/pins.h` | Which pin does what |
| `lib/` | Unchanged files from ST's cmsis-device-g4 v1.2.6 and cmsis-core v5.9.0_20250520, with licenses |
| `stm32g431rb.ld` | Memory layout |

`crsf.c` is our own because the libraries we looked at did not fit: AlfredoCRSF needs Arduino and is GPL,
CRSFforArduino is archived and AGPL, and terseCRSF's author calls it not thoroughly tested.

## Testing

All from this folder, in Ubuntu (WSL):

| Command | What it does |
|---|---|
| `sh tests/run.sh` | Tests `control.c` and `crsf.c` as ordinary PC code, in a second |
| `sh sim/run.sh` | Runs the real `excavator.bin` on a simulated STM32 and board, 21 scenarios and 10 runs of random trouble, a few minutes |
| `sh sim/live.sh` | The same simulation with a page to drive it: http://localhost:8765 |

`tests/check_pins.py` compares pins.h with the board. After changing pins in KiCad, also run
`sim/make_pins.py`. The simulator needs Unicorn once:
`python3 -m venv ~/.venvs/fwsim && ~/.venvs/fwsim/bin/pip install unicorn`

The simulated chip was written from ST's documents. If those were misread, a test can pass and the
real chip still fail. It knows nothing about electrical noise, real motor currents or heat.
In the live page the arm is only a sketch, and its speeds are invented. The program also runs as if the
chip were 4 times slower there, so the PC can keep up; the tests use normal timing.

## Behavior

- Motors stay off until the radio link is up and each stick has been at neutral once. The same
  applies after every signal loss and driver fault
- Signal lost for 300 ms, or 0 % link quality: motors stop and the drivers sleep. The coupler servo
  holds its position, so an attachment is not dropped
- Jam: current over the limit for 0.5 s stops that motor. It can back out at once; neutral clears it
- Battery under 10.5 V for 2 s warns. Under 9.9 V for 3 s stops the motors. Both last until the next
  power-up, because a tired battery recovers as soon as it rests
- No battery, only USB power: motors stay off, LED blinks yellow
- If the INA219 goes quiet the machine still drives, with a yellow light but no battery cutoff
- A driver fault stops all motors for 1 s, because the fault line is shared
- Watchdog, about 100 ms. A crash also puts the drivers to sleep
- Telemetry 5 times a second: voltage, current, mAh used, percent left
- Lights follow CH9, which the EdgeTX model does not have yet

Deadband is 8 %, because the EdgeTX model adds output offsets of up to 4 %. Setting those offsets to
0 in the radio would be cleaner.

## Radio settings

In the ELRS menu choose packet rate 100 Hz Full and switch mode 8ch. Then swing and both tracks
(CH6 to CH8) and the lights (CH9) get fine steps. In Hybrid mode CH6 to CH8 have only 6 positions, so
those motors would jump between a few speeds. The mode can only be changed while the receiver is off.
CH5, the coupler, is always just on or off. ELRS also treats CH5 as its "armed" switch.
Source: https://www.expresslrs.org/software/switch-config/

## Still to do

1. Check the register setup on a NUCLEO-G431RB before the board arrives
2. Measure stall currents, then set the `JAM_LIMIT_MA_` values. The present values are guesses
3. Check each motor's direction, then set the `REVERSE_` values
