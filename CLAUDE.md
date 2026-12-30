# Washer-Disinfector Cycle Controller

## Context
I'm Chai, a computer science student. I'm building this portfolio project to
learn embedded control software for medical washer-disinfectors. I have basic
C++ and I'm strong in Java and Python.

- I must be able to explain every design decision myself. Before each major
  step, explain the choice in plain words (why, alternatives, trade-offs).
- Keep `docs/design.md` updated with short decision records.
- Keep the code clean, readable and not over-engineered.
- This is an educational simulator inspired by ISO 15883 concepts, not
  certified medical software. Never claim compliance.

## What it does
Runs a washer-disinfector cycle as a state machine, reads simulated sensors,
detects faults and always falls back to a safe state. It runs on PC (simulator
with fault injection), on an ESP32 in Wokwi, and in unit tests with fakes.

### Cycle
Idle -> DoorLocked -> PreWash (below 45 C) -> Wash (about 55 C) -> Rinse ->
ThermalDisinfection (about 90 C, accumulate A0) -> Drying -> Complete

- Each phase has minTemp, maxTemp, hold time and max time to reach its
  temperature range, all in one config struct.
- A0 = sum of 10^((T - 80) / 10) * dt, dt in seconds. Default target: 3000.
  Cite a credible source for it in design.md (not Wikipedia).

### Faults
Door opened during a cycle, control loop stall, invalid temperature sensor
reading, temperature out of range, disagreement between the two temperature
sensors, heater timeout, low water level, A0 not reached, emergency stop. Fault
codes, detection rules and priority are in `docs/design.md`.

Safe state: heater off, pump off, cycle marked FAIL with a fault code, door
locked until the fault is acknowledged and the chamber is cool. Faults require
an explicit acknowledge.

### Cycle record
Every cycle, pass or fail, prints a JSON record: cycle id, machine id, program
name, start/end time, per-phase timestamps, min/max temperature, A0, result,
fault code. Another project will read these records, so keep the format stable
and documented in `docs/cycle-record.md`.

## Architecture
- `core/`: pure C++17. No Arduino or OS dependencies, no exceptions, no dynamic
  allocation in the control loop. CycleController, A0Calculator,
  SensorValidator, PhaseConfig, CycleRecord, FaultCode.
- `hal/`: ITemperatureSensor, IWaterLevelSensor, IDoorSensor, IDoorLock,
  IHeater, IPump, IClock, IButton (used for Start/Reset and emergency stop).
- `sim/`: PC implementation, simple thermal model and CLI, for example
  `./simulator --fault heater_timeout --speed 60`.
- `firmware/`: ESP32 (Arduino) for Wokwi with LCD, LEDs, slide switches for door
  and water level, emergency stop button and Start/Reset button. It runs the
  short Demo program (demonstration only, not a real disinfection cycle).
  - The chamber temperature comes from the ThermalModel in `sim/`, driven by the
    controller's heater output, so a cycle runs by itself after Start.
  - Two potentiometers add an offset to one sensor each, with a dead zone around
    the centre meaning zero. One turned: disagreement. Both turned: out of range.
- `tests/`: GoogleTest via FetchContent, with fake HAL and fake clock.

## Design decisions
- State machine: enum class + switch. update() runs every 100 ms in this order:
  read inputs, check faults, run phase logic, write outputs.
- Every fault goes through one enterSafeState() function.
- Use the lowest sensor reading for A0 and the highest for door unlock.
- If no temperature reading is valid, the door stays locked.
- Door unlock below 50 C (simulator assumption), also after a PASS.
- Monotonic clock for control. Wall clock only for the cycle record.

## Git workflow
- Never commit directly to main, except the initial commit.
- One branch and one PR per step, created from an up-to-date main.
- Branch names: type/short-description, lowercase, hyphens, 2-4 words.
  Types: feat, fix, docs, test, chore, ci.
- Never use "day 1" or "step 2" in branch, commit or PR titles.
- Conventional commit messages. Build and tests must pass before every commit.
- Merge only when build, tests and CI checks pass. Squash merge, then delete
  the branch.

## Working rules
- Everything in the repo is in English.
- Never mention a company or job posting in code, docs, commits or PRs.
- Comments must be natural and rare: explain why, not what.
