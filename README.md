# Washer-Disinfector Cycle Controller

[![CI](https://github.com/chaiwat123431/washer-disinfector-controller/actions/workflows/ci.yml/badge.svg)](https://github.com/chaiwat123431/washer-disinfector-controller/actions/workflows/ci.yml)

Control software for a simulated medical washer-disinfector, written in C++17.
It runs the cycle as a state machine, checks two temperature sensors, detects
nine faults, and goes to a safe state when one occurs. The same controller code
runs in a PC simulator, in unit tests and on a simulated ESP32.

> This is a student project inspired by ISO 15883 concepts. It is not certified
> medical software and must not be used to disinfect anything.

![Demo cycle in the ThermalDisinfection phase](docs/images/wokwi-thermal-disinfection.jpg)

## Try the demo

**[Open the demo in Wokwi](https://wokwi.com/projects/484881907009888257)**
(runs in the browser, nothing to install)

1. Start the simulation and wait until the display shows `Idle`.
2. Press the green Start button. A full cycle takes about 1 min 47 s of simulated
   time and ends with `PASS (demo only)`.
3. Start again and cause a fault while the cycle runs:

| Do this | Fault |
|---|---|
| Move the door switch to the right | `DOOR_OPENED` |
| Move the water switch to the right while the pump is on | `LOW_WATER_LEVEL` |
| Press the red button | `EMERGENCY_STOP` |
| Turn one sensor knob to its right end, wait 3 s | `SENSOR_DISAGREEMENT` |
| In Wash, above 50 C: turn both knobs to their right ends, less than 3 s apart, wait 3 s | `TEMP_OUT_OF_RANGE` |

To recover, undo the cause and press Start / Reset to acknowledge. The door
unlocks when the chamber is below 50 C. A new cycle needs another press and a
chamber at 45 C or less.

Every cycle prints a [JSON record](docs/cycle-record.md) in the serial monitor.

The demo program is for demonstration only: its times and its A0 target are 10
times smaller than in the standard program. The temperature limits and safety
rules are the same.

| Door opened | Sensors disagree |
|---|---|
| ![SafeState with DOOR_OPENED](docs/images/wokwi-door-opened.jpg) | ![SafeState with SENSOR_DISAGREEMENT](docs/images/wokwi-sensor-disagreement.jpg) |

In both cases the heater and pump are off and the door stays locked.

## State machine

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Running : Start accepted

    state Running {
        [*] --> DoorLocked
        DoorLocked --> PreWash
        PreWash --> Wash
        Wash --> Rinse
        Rinse --> ThermalDisinfection
        ThermalDisinfection --> Drying : hold time done and A0 reached
        Drying --> [*]
    }

    Running --> Complete : PASS
    Running --> SafeState : any fault (FAIL)
    Complete --> Idle : chamber cool
    SafeState --> Idle : acknowledged, chamber cool, e-stop released
```

A0 measures the heat a load has received, as equivalent seconds at 80 C. The
standard program needs A0 3000, which equals 5 minutes at 90 C.

## Main safety decisions

- **One way into the safe state.** Every fault calls the same function: heater
  off, pump off, door locked, cycle marked FAIL. The first fault is kept.
- **The safer sensor reading is used.** The lowest reading counts for A0, the
  highest for unlocking the door. Without a valid reading the door stays locked.
- **A fault needs an acknowledge.** The acknowledge never starts a new cycle.
- **Time without measurements is not trusted.** If the control loop stalls for
  more than 1 s, the cycle fails and the gap adds nothing to A0.
- **Control uses a monotonic clock.** A clock correction cannot shorten a phase.

The reasons, alternatives and sources are in [docs/design.md](docs/design.md).

## Build, test and run on a PC

You need Git, CMake 3.25 or newer, a C++17 compiler and Python 3. The first
configure downloads GoogleTest.

```sh
git clone https://github.com/chaiwat123431/washer-disinfector-controller.git
cd washer-disinfector-controller
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Run the simulator:

```sh
./build/sim/simulator --program demo --speed 10
./build/sim/simulator --fault heater_timeout --speed max
./build/sim/simulator --help
```

The log goes to stderr and the JSON record to stdout. The exit code is 0 for
PASS and 1 for FAIL, so the second command ends with 1.

### Build the firmware

This is only needed to change the firmware. The first build downloads the ESP32
toolchain and takes several minutes.

```sh
python3 -m venv .venv
.venv/bin/pip install platformio==6.2.0
.venv/bin/pio run -e esp32
```

`python3 firmware/tools/make_wokwi_files.py` writes the files for the Wokwi web
editor to `build/wokwi`.

## What was tested where

| Where | What |
|---|---|
| PC, automated | 190 tests: 169 unit tests, and 21 runs of the simulator that cover a PASS and all nine faults with both programs |
| CI on every pull request | The 190 tests, and that the firmware compiles |
| Wokwi, by hand | A PASS, the five faults in the table above, WiFi and network time |
| Not tested in Wokwi | The watchdog reset, and `CONTROL_LOOP_STALL`, `SENSOR_INVALID`, `HEATER_TIMEOUT` and `A0_NOT_REACHED`, which are tested on the PC only |
| Not tested at all | Real hardware |

## Project structure

| Folder | Content |
|---|---|
| `core/` | The controller in pure C++17: no Arduino code, no dynamic allocation |
| `hal/` | Interfaces for sensors, outputs, buttons and the clock |
| `sim/` | PC simulator, thermal model and demo program |
| `firmware/` | ESP32 code, Wokwi circuit and file generator |
| `tests/` | GoogleTest unit tests, fakes and simulator checks |
| `docs/` | Design decisions and cycle record format |

## Limitations

- The chamber is a simple thermal model, also on the ESP32. No real temperature
  is measured.
- Values marked (S) in the design document are assumptions for this simulator,
  not values from a standard.
- The same error on both sensors can stay undetected.
- There is no door lock feedback, and the emergency stop is a simple button
  instead of a latching, normally closed circuit.
- The watchdog is inside the chip it supervises. A real machine also needs an
  external watchdog and an independent thermal cutout.
