# Design Decisions

Short records of the main design decisions and the reasons behind them.

This project is an educational simulator inspired by ISO 15883 concepts. It is
not certified medical software.

## DR-001: CMake with C++17 and strict warnings

**Decision:** Build with CMake, C++17 without compiler extensions, and
`-Wall -Wextra -Wpedantic` (`/W4` on MSVC).

**Why:** CMake works on the PC simulator, in CI and alongside the ESP32
toolchain. C++17 is supported by the ESP32 Arduino toolchain and gives
`constexpr`, `std::array` and `enum class` without needing dynamic allocation.
Turning off extensions keeps the code portable. Strict warnings catch suspicious
code early, which matters for control software.

**How:** The flags live in an `INTERFACE` target called `project_warnings` and
are linked only to our own targets, so third-party code such as GoogleTest is
built with its own settings.

**Alternatives:** Plain Makefiles (less portable), PlatformIO only (does not
suit the PC simulator and tests; it builds only the firmware, see DR-022),
`-Werror` everywhere (a new local compiler version could break the build; it is
enabled in CI only, see DR-011).

## DR-002: GoogleTest via FetchContent

**Decision:** Use GoogleTest, fetched at configure time with `FetchContent` and
pinned to tag `v1.15.2`.

**Why:** GoogleTest is widely used, has good mocking support and works well with
CTest. `FetchContent` needs no manual install or git submodule, and pinning a
tag gives every machine the same version. GoogleTest is declared as `SYSTEM`
so warnings from its headers do not show up in our builds.

**Alternatives:** Catch2 or doctest (lighter, but less common in industrial
C++), a git submodule (more manual steps), a system-installed package (version
differs between machines).

**Trade-off:** The first configure needs network access.

## Cycle state machine

Values marked **(S)** are simulator assumptions chosen for this project. They
do not come from a standard.

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Running : Start accepted

    state Running {
        [*] --> DoorLocked
        DoorLocked --> PreWash : door still closed
        PreWash --> Wash : hold time done
        Wash --> Rinse : hold time done
        Rinse --> ThermalDisinfection : hold time done
        ThermalDisinfection --> Drying : hold time done and A0 target reached
        Drying --> [*] : drying time done
    }

    Running --> Complete : PASS
    Running --> SafeState : any fault (FAIL)
    Complete --> Idle : chamber cool, door unlocked
    SafeState --> Idle : acknowledged, chamber cool, e-stop released
```

`Running` only groups the active states in the diagram. In code, each of them is
its own value of the state enum.

### Transitions

| From | To | Condition |
|---|---|---|
| Idle | DoorLocked | New Start press in Idle, door closed, e-stop released, both sensors valid, in agreement and within the PreWash range. The door lock is then commanded. |
| Idle | Idle | Start pressed but any start condition is false. The start is refused. This is not a fault. |
| DoorLocked | PreWash | Next update, door still closed. (S) The HAL has no lock feedback and the chamber is assumed to fill instantly. |
| PreWash | Wash | Temperature stayed in range for the hold time. |
| Wash | Rinse | Temperature stayed in range for the hold time. |
| Rinse | ThermalDisinfection | Temperature stayed in range for the hold time. |
| ThermalDisinfection | Drying | Hold time done and A0 >= target. |
| Drying | Complete | Drying time done. Result PASS, the cycle record is printed. |
| Complete | Idle | Door temperature below 50 C (S). The door is unlocked. |
| DoorLocked to Drying | SafeState | Any fault, see the fault table. |
| SafeState | Idle | Acknowledge received, door temperature below 50 C (S) and e-stop released. The door is unlocked. |

The hold timer starts at the first update of a phase in which the temperature
is inside the phase range, so it starts one update after phase entry if the
temperature is already in range.

The door lock rule (DR-008) applies in every state, so the door can also stay
locked in Idle.

## Phase configuration

All phases share one config struct. Setpoint and hysteresis are only used when
the heater is controlled.

| Phase | Temperature range | Hold time | Max time to reach range | Heater | Pump |
|---|---|---|---|---|---|
| PreWash | 5 (S) to 45 C [2] | 120 s (S) | 60 s (S) | Off | On |
| Wash | 50 to 60 C (S) | 300 s (S) | 600 s (S) | Setpoint 55 C (S) | On |
| Rinse | 5 to 60 C (S) | 60 s (S) | 300 s (S) | Off | On |
| ThermalDisinfection | 90 to 95 C [2] | 300 s (S), A0 >= 3000 [1] | 900 s (S) | Setpoint 92 C (S) | On |
| Drying | no minimum, max 95 C (S) | 120 s (S) | not used | Off | Off |

- Heater control is on/off with 1 C hysteresis (S) on the lowest reading: on
  below setpoint - 1 C, off at or above the setpoint.
- The heater is always off unless the sensor status is Ok. With a NaN reading
  both hysteresis comparisons are false, so without this rule the previous ON
  state would be kept. SENSOR_INVALID also covers this case, but the heater
  rule does not rely on it.
- Range checks are conservative: minTemp is checked with the lowest reading,
  maxTemp with the highest.
- With the 92 C setpoint and the 2 C disagreement limit, the highest reading
  stays below the 95 C maximum in normal operation.
- Drying relies on flash evaporation of residual moisture from the hot load [2],
  so the heater stays off.

## Faults

| Priority | Fault code | Detected when | Checked in |
|---|---|---|---|
| 1 | EMERGENCY_STOP | E-stop button pressed | DoorLocked to Drying |
| 2 | DOOR_OPENED | Door sensor reports open | DoorLocked to Drying |
| 3 | CONTROL_LOOP_STALL | More than 1 s (S) passed since the previous update | DoorLocked to Drying |
| 4 | SENSOR_INVALID | A sensor read fails or is outside -10 to 150 C (S) | DoorLocked to Drying |
| 5 | SENSOR_DISAGREEMENT | Both sensors valid and differ by more than 2 C (S) | DoorLocked to Drying |
| 6 | TEMP_OUT_OF_RANGE | Highest reading above maxTemp at any time, or lowest reading below minTemp after the range was reached. A reading exactly at a limit is in range. | PreWash to Drying |
| 7 | LOW_WATER_LEVEL | Water level sensor reports low | PreWash to ThermalDisinfection |
| 8 | HEATER_TIMEOUT | Range not reached and more than the max time to reach has passed since phase entry | PreWash to ThermalDisinfection |
| 9 | A0_NOT_REACHED | ThermalDisinfection hold time done with A0 below target | ThermalDisinfection |

In SafeState the heater and pump are off, the result is FAIL and the door stays
locked until the fault is acknowledged, the chamber is below 50 C (S) and the
e-stop is released.

## DR-003: State machine with enum class and switch

**Decision:** The cycle is an `enum class` of states and a `switch` in
`update()`. `update()` runs every 100 ms in a fixed order: read inputs, check
faults, run phase logic, write outputs.

**Why:** It is easy to read, has no dynamic allocation and every transition is in
one place. The fixed order means outputs are always written from a fault check
done in the same update.

**Alternatives:** State pattern with one class per state (more files and
indirection for eight states), a transition table (harder to read when
conditions differ per state).

## DR-004: One entry point to the safe state

**Decision:** Every fault goes through one `enterSafeState(FaultCode)` function.

**Why:** Heater off, pump off, FAIL result and door lock are set in one place,
so no fault path can forget one of them.

## DR-005: Fault priority and first fault kept

**Decision:** If several faults are detected in the same update, the one with
the highest priority in the fault table is recorded. Once a fault is recorded,
later faults never overwrite it.

**Why:** The cycle record must show one clear and repeatable cause. The order
puts operator and door safety first, then sensor trust, because a temperature
fault is meaningless when the sensors are invalid or disagree.

## DR-006: Start conditions and acknowledge

**Decision:** A start needs a new Start press in Idle and all start conditions
from the transition table. A refused start stays in Idle and is not a fault. In
SafeState, a Start/Reset press is remembered as the acknowledge, even while the
chamber is still hot. Only a new press made after entering SafeState counts: a
button held since before the fault, or pressed in the same update that found
the fault, is not an acknowledge. The acknowledge never starts a cycle. A new
cycle always needs a new, separate press in Idle.

**Why:** Checking the sensors and the PreWash range before starting avoids a
cycle that would fault at once, for example with a chamber still at 48 C. A
separate press stops one button press from both acknowledging a fault and
starting a new cycle.

## DR-007: Which sensor reading is used

**Decision:**
- Lowest reading for A0, heater control and minTemp checks.
- Highest reading for door unlock and maxTemp checks.
- Outside a running cycle (Idle, Complete, SafeState), if only one sensor is
  valid, its reading is used for the door. If none is valid, the door stays
  locked.

**Why:** Each choice takes the safer side. A0 is not overestimated, the door
does not open on a hot chamber, and a missing reading never unlocks the door.

## DR-008: Door unlock temperature

**Decision:** The door unlocks below 50 C (S), after a FAIL and also after a
PASS. The rule applies in every state, including Idle: in Idle and Complete,
the door is unlocked only when the door temperature (DR-007) is below 50 C. In
SafeState the door also needs the fault to be acknowledged and the e-stop to be
released, so it unlocks only when the controller returns to Idle.

**Why:** Hot water and a hot load can burn the operator. After a power loss the
controller restarts in Idle with a possibly hot chamber, so Idle must not
unlock the door by default. Being cool is not enough after a fault: nobody
should take out a failed load without acknowledging it. 50 C is a simulator
assumption, not a value from a standard.

## DR-009: Monotonic clock for control

**Decision:** Hold times, timeouts and A0 use a monotonic clock. Wall clock time
is used only for the cycle record.

**Why:** A wall clock can jump (NTP sync, manual change). A jump must never
shorten a hold time or add A0.

## DR-010: A0 calculation

**Decision:**

```
A0 = sum of 10^((T - 80) / z) * dt
```

- `T` is the lowest valid reading in C, `dt` is the update period in seconds,
  `z` = 10 C [1].
- A0 is only counted when `T` is at or above 65 C [1]. Below 65 C the z and D
  values of thermophilic organisms may change a lot, and below 55 C some
  organisms can still multiply [1].
- A0 is counted only in ThermalDisinfection, including the heat-up part above
  65 C (S).
- The default target is A0 = 3000. It equals 5 minutes at 90 C and is the
  higher level used against heat-resistant viruses such as hepatitis B [1].
  The source notes that this interpretation comes from a commentary by the
  Robert Koch Institute, and that the standard itself specifies no application
  for 3000.
- A0 is defined as the effect of 1 second at 80 C for an organism with
  z = 10 C [2].
- `A0Calculator` takes the minimum temperature in its constructor and ignores
  samples below it, non-finite values (NaN means no reading) and zero or
  negative elapsed time. The caller picks the reading and the phase.
- Time without measurements does not count. If more than 1 s (S) passed since
  the previous update, that interval adds nothing to A0. Otherwise a stalled
  control loop would credit a whole gap with the temperature measured at its
  end. An interval of exactly 1 s still counts. Such an interval is also a
  CONTROL_LOOP_STALL fault (DR-018); this rule stays as a second protection, so
  the A0 in the cycle record never includes the stalled interval.

**A0_NOT_REACHED is an independent final check.** With the default config it
cannot happen: in the 90 to 95 C band, 300 s always gives A0 >= 3000, and a drop
below 90 C after the range is reached triggers TEMP_OUT_OF_RANGE first. A
control loop stall that would complete the hold time without adding A0 is now
caught earlier as CONTROL_LOOP_STALL, which has a higher priority. So
A0_NOT_REACHED only happens with a wrong configuration, for example a hold time
that is too short. This is tested with a 10 s hold time.

**Sources:** The ISO 15883-1 text was not read directly (it is not freely
available). Both sources below describe the A0 concept defined there.

1. Röhm-Rodowald E., Jakimiak B., Chojecka A., Wiercińska O., Ziemba B.,
   Kanclerski K. "Recommendations for thermal disinfection based on the A0
   concept according to EN ISO 15883". Przegląd Epidemiologiczny, 2013, 67:
   687-690. National Institute of Public Health, Poland. Formula, 65 C limit and
   A0 3000 on page 688.
   https://www.przeglepidemiol.pzh.gov.pl/pdf-180287-100860?filename=Recommendations+for.pdf
2. NHS England. "Health Technical Memorandum 01-01: Management and
   decontamination of surgical instruments (medical devices) used in acute
   care. Part D: Washer-disinfectors", 2016. A0 definition in paragraph 1.16,
   90 to 95 C band in the table after 1.16, initial stage not above 45 C in
   paragraph 3.14, flash drying in paragraph 1.18.
   https://www.england.nhs.uk/wp-content/uploads/2021/05/HTM0101PartD.pdf

## DR-011: Continuous integration with GitHub Actions

**Decision:** Two Ubuntu jobs run on every pull request and on pushes to main.
`firmware` builds the ESP32 firmware and the generated Wokwi files (DR-022).
`build-and-test` does configure, build, then `ctest --output-on-failure`. It
configures with `-DWDC_WARNINGS_AS_ERRORS=ON`, which adds `-Werror` (`/WX` on MSVC) to the
`project_warnings` target only. The workflow token has read-only permissions.

**Why:** Every change is built and tested on a clean machine before merge.
Warnings as errors in CI keep the code warning free without blocking local
work. Because the flag sits on `project_warnings`, GoogleTest is not affected.
Read-only permissions limit what a compromised step could do.

**Alternatives:** `CMAKE_COMPILE_WARNING_AS_ERROR` (applies to every target,
including GoogleTest), a build matrix with several compilers and operating
systems (more CI time than this project needs now).

## DR-012: core as a static library

**Decision:** `core/` is a CMake static library with public headers in
`core/include/core/` and sources in `core/src/`. Code includes headers as
`"core/A0Calculator.h"`. All code lives in the `wdc` namespace.

**Why:** The simulator and the tests link the same compiled code. The firmware
build compiles the same sources with the Arduino toolchain. The `core/` prefix in includes shows where a header comes from and avoids
name clashes with `hal/`. The library links `project_warnings` privately, so
the warning flags apply when compiling core but are not forced on users of it.

**Alternatives:** Compiling the core sources into each executable (duplicated
build setup), a header-only core (longer compile times as the controller grows).

## DR-013: HAL interfaces

**Decision:** `hal/` is a header-only CMake library of abstract classes in the
`wdc` namespace:

| Interface | Methods | Notes |
|---|---|---|
| ITemperatureSensor | `double readCelsius()` | NaN means no reading. SensorValidator decides validity. |
| IWaterLevelSensor | `bool isLevelOk()` | A broken sensor that reads false leads to a fault, not to running dry. |
| IDoorSensor | `bool isClosed()` | |
| IDoorLock | `lock()`, `unlock()` | No lock feedback (S), see the transition table. |
| IHeater | `setOn(bool)` | |
| IPump | `setOn(bool)` | |
| IButton | `bool isPressed()` | Used for both Start/Reset and emergency stop. Press edges are detected by the controller. |
| IClock | `std::uint64_t monotonicMs()`, `std::int64_t epochSeconds()` | Monotonic time for control. Epoch seconds for the cycle record only, 0 when unknown. |

**Why:**
- The controller depends only on these interfaces. The simulator, the ESP32
  firmware and the tests each provide their own implementation.
- Methods are not `const` because reading real hardware can change driver
  state.
- `epochSeconds()` is signed to match the usual `time_t` convention.
- A real emergency stop is a latching, normally closed circuit. Here it is
  simplified to a button (S).

**Tests:** Hand-written fakes in `tests/fakes/FakeHal.h` expose public fields
that tests set and read directly. No mocking framework is used, because state
based fakes keep the tests short and readable.

**Alternatives:** gMock (more power than needed, tests check calls instead of
behaviour), templates instead of virtual functions (no runtime cost, but harder
to read and slower to compile; one virtual call per input every 100 ms is
negligible).

## DR-014: SensorValidator

**Decision:** `SensorValidator` takes the two temperature readings and returns
a `SensorReadings` struct: status, number of valid readings, and the lowest and
highest valid reading (NaN when none is valid). Its limits come from
`SensorConfig`.

| Setting | Default |
|---|---|
| Plausible range | -10 to 150 C (S), limits included |
| Maximum difference | 2 C (S), a difference exactly at the limit is OK |

| Status | When |
|---|---|
| Ok | Both readings valid and the difference is within the limit |
| Invalid | At least one reading is NaN, infinite or outside the plausible range |
| Disagreement | Both readings valid but the difference is above the limit |

**Why:** One small, pure function decides what a reading means, so the
controller only works with the result. Lowest and highest are still filled in
when the status is Invalid or Disagreement, because the door rule in SafeState
and Complete needs any valid reading (DR-007). The validator only classifies
readings. The controller decides which status becomes which fault.

**Alternatives:** Validating inside the HAL (each platform would repeat the
logic), returning only a status (the controller would have to repeat the
min/max logic).

## DR-015: CycleController and PhaseConfig

**Implementation status:** all faults in the fault table are detected
(DR-016, DR-017).

**Decision:**
- `CycleConfig` holds one `PhaseConfig` per phase with every value from the
  phase table, plus heater hysteresis, A0 settings, the 1 s A0 sample gap, the
  door unlock temperature and `SensorConfig`. The default values are written as
  a table in `PhaseConfig.h` so they can be compared with this document.
- `CycleController` takes the config and a `CycleHal` struct of references to
  the HAL objects. It owns no heap memory.
- `update()` runs in this order: read inputs, (fault checks, later), phase
  logic, write outputs.
- `writeOutputs()` is the only place that sets the heater, pump and door lock,
  and it derives them from the state, the phase config and the readings.
- The Start button is edge detected. The previous button state starts as
  "pressed", so a button held at power-up is not a press. A refused start is
  not remembered.
- Getters for state, lowest and highest temperature, and A0 are `const` for the
  display.

**Why:** A struct of references keeps the constructor readable with ten HAL
objects, and references cannot be null. Writing outputs in one place from the
state means no transition can leave the heater on by mistake.

**Alternatives:** Ten constructor parameters (easy to mix up two of the same
type), setting outputs inside each transition (easy to forget one).

## DR-016: Safe state

**Decision:**
- `FaultCode` is an `enum class`, listed in priority order after `None`.
- `update()` runs `detectFault()` after reading inputs. The input stage also
  updates the "range reached" flag and A0, so the fault checks see this
  update's values. `detectFault()` checks only in DoorLocked to Drying and
  returns the highest priority fault. If there is one,
  `enterSafeState(code)` is called and the phase logic is skipped in that
  update, so `writeOutputs()` sets safe outputs in the same update.
- `enterSafeState()` is the only way into SafeState. It stores the code only if
  none is stored yet, clears the acknowledge and enters SafeState. The code is
  kept, and readable with `faultCode()`, until the next cycle starts.
- In SafeState, a new Start/Reset press sets the acknowledge. SafeState returns
  to Idle when it is acknowledged, the chamber is cool and the e-stop is
  released.

**Why:** Skipping the phase logic means a fault can never be followed by a
transition in the same update, for example from Wash to Rinse. One entry
function keeps the first fault code and the safe outputs consistent for every
fault.

## DR-017: Fault detection

**Decision:**
- `detectFault()` checks the faults one after another in the order of the
  fault table and returns the first one found.
- Where a fault applies comes from the phase config, not from a list of states:
  LOW_WATER_LEVEL in phases with the pump on (the pump would run dry),
  HEATER_TIMEOUT in phases with a max time to reach above 0.
- The heater decision is a separate pure function, `heaterDemand()` in
  `HeaterControl.h`, so the "off unless Ok" rule can be tested directly. In the
  controller, SENSOR_INVALID always enters SafeState first, so the rule cannot
  be observed through the controller alone.

**Pairs that cannot happen together:** two neighbours in the priority list can
never occur in the same update, so their order is not tested:
- SENSOR_INVALID and SENSOR_DISAGREEMENT: disagreement needs both readings
  valid.
- HEATER_TIMEOUT and A0_NOT_REACHED: the timeout needs the range not reached,
  A0_NOT_REACHED needs the hold time done, which needs the range reached.

**Faults that cannot be reached in practice with the default config:**
- HEATER_TIMEOUT in PreWash: a start needs the temperature inside the PreWash
  range, so the range is reached at the first PreWash update unless the
  temperature leaves the range within about 200 ms. Above the range,
  TEMP_OUT_OF_RANGE comes first.
- HEATER_TIMEOUT in Rinse: Wash ends between 50 and 60 C, inside the Rinse
  range of 5 to 60 C, so the same argument applies.
- A0_NOT_REACHED: only through a wrong configuration (DR-010).

These checks stay, because they protect against a changed configuration and
against sensor values that jump.

## DR-018: Control loop stall

**Decision:** CONTROL_LOOP_STALL is raised in DoorLocked to Drying when more
than 1 s (S) passed since the previous update. Its priority is right after
DOOR_OPENED. An interval of exactly 1 s is not a fault. The A0 gap rule
(DR-010) is kept as a second protection.

**Why:** During a stall nothing is measured. Hold times would keep running on
the monotonic clock and could complete a phase without any measurement, and
A0 would be credited for a gap. The stall fault stops the cycle instead of
trusting time without data. It comes before the sensor and temperature faults
because their values were not observed during the gap.

**Limit of a software check:** The fault is only detected when the loop runs
again. During the stall itself the software cannot switch the heater off. A
real machine needs a hardware watchdog that cuts the outputs when the software
stops, and an independent thermal cutout that removes heater power on
overtemperature without any software. The firmware uses the ESP32 task watchdog
(DR-022), which only covers part of this. There is no thermal cutout.

## DR-019: Cycle record

**Decision:**
- `CycleRecord` is fixed-size data: fixed `char` arrays for text and a
  `std::array` of phase times. It is filled while the cycle runs and copied to
  `lastRecord()` once, when Complete or SafeState is entered. `recordCount()`
  tells a caller that a new record is ready.
- The record has `schemaVersion` 1. Phase times are milliseconds since cycle
  start from the monotonic clock. Start and end wall time are kept only for
  the record and are `null` when the clock is unknown.
- `cycleId` is the machine id, the start epoch and a counter. The counter
  restarts after a reboot, so ids are only unique when the wall clock is known.
- `writeCycleRecordJson()` writes into a buffer given by the caller. If the
  buffer is too small it returns an error and leaves an empty string, so a
  truncated record can never be used by mistake. Strings are escaped, and
  non-finite numbers become `null`.
- The format is documented in `docs/cycle-record.md`.

**Why:** No dynamic allocation, so the same code runs on the ESP32. Writing the
record at the moment the result is decided means later events (cooling, the
acknowledge) cannot change it. Monotonic phase times stay correct when the wall
clock jumps.

**Alternatives:** A JSON library such as ArduinoJson (an extra dependency for
one flat object), building a `std::string` (dynamic allocation), printing
directly from the controller (the core would depend on an output stream).

## DR-020: PC simulator

**Decision:** `sim/` builds the `simulator` executable:
`simulator [--program <standard|demo>] [--fault <name>] [--speed <factor|max>] [--help]`.

- **HAL:** simple PC classes in `SimHal.h`. The clock starts at the real wall
  clock time, so the record has real start and end times.
- **Thermal model (S):** water starts at 20 C, the heater adds 0.5 C/s, and
  natural cooling is 0.002 per second times the difference to 20 C ambient. It
  only needs to drive the controller through realistic phases, not to match a
  real machine.
- **Time:** simulated time always advances in fixed 100 ms steps: physics first,
  with the heater state of the previous update, then one controller update.
  `--speed` only decides how long to sleep between steps (simulated seconds per
  real second, default 1). `max` does not sleep. The result does not depend on
  the speed.
- **Program:** Standard by default. `demo` runs the Demo program (DR-021).
- **Operator:** presses Start after 1 s. After a FAIL, the operator clears what
  can be cleared 5 s later (releases the e-stop, closes the door, restores
  water, stops the hot water inlet), presses Reset after 10 s, and the run ends
  when the door unlocks. A broken sensor or heater stays broken.
- **Output:** logs go to stderr, only the JSON cycle record goes to stdout, on
  one line. Exit code 0 for PASS, 1 for FAIL (also if the run does not finish
  within 6 simulated hours), 2 for wrong arguments.

**Fault injection (S):** fault names on the command line are the design.md
names in lower case.

| Fault | Injection |
|---|---|
| emergency_stop | E-stop pressed 30 s into Wash |
| door_opened | Door opened 20 s into Rinse |
| control_loop_stall | One 2 s step without an update, 60 s into ThermalDisinfection |
| sensor_invalid | Sensor A gives no reading, 60 s into Wash |
| sensor_disagreement | Sensor B reads 3 C too high, 30 s into ThermalDisinfection |
| temp_out_of_range | Hot water inlet heats the chamber by 1.5 C/s, 10 s into Rinse |
| low_water_level | Water level low 45 s into Wash |
| heater_timeout | Heater element broken from the start of PreWash; Wash cannot reach 50 C |
| a0_not_reached | No injection: the ThermalDisinfection hold time is shortened to 10 s |

With the Demo program, the injection times and the shortened hold time are
divided by 10 as well.

**Tests:** CTest runs `tests/check_simulator.py` for the normal cycle and for
every fault, with both programs. It checks the exit code, that stdout is exactly
one line of valid JSON, the result and fault code, and that the log shows the door unlocking. A
separate case checks that wrong arguments give exit code 2 and no stdout. These
tests need Python 3 and are skipped with a warning if it is not found.

**Why:** Fixed steps make every run reproducible, which is what lets CTest
check each fault. The simulator is PC-only code, so it may use `std::string`
and the C++ standard library freely; the no-allocation rule applies to `core/`.

## DR-021: Demo program

**The Demo program is for demonstration only. It is not a real disinfection
cycle.** Its A0 target of 300 is far below the default target of 3000.

**Decision:** `demoConfig()` in `sim/DemoProgram.h` takes the Standard config
and divides every hold time, every max time to reach and the A0 target by 10
(S). The thermal model runs 10 times faster (S). Nothing else changes except
the program name.

| | Standard | Demo |
|---|---|---|
| PreWash / Wash / Rinse hold time | 120 / 300 / 60 s | 12 / 30 / 6 s |
| ThermalDisinfection hold time | 300 s | 30 s |
| Drying time | 120 s | 12 s |
| A0 target | 3000 | 300 |
| Start to Complete with the thermal model | about 18 min | about 1 min 47 s |

After Complete, the chamber needs about 30 s more to cool below 50 C before the
door unlocks.

**Why:** A cycle of 18 minutes is too long to show to somebody. Deriving Demo
from Standard means the temperature limits, sensor limits, stall limit and door
rule are the same values, not copies that could drift apart. With one factor for
everything, Demo behaves like Standard played faster: 30 s at 90 C gives exactly
A0 300, as 300 s gives 3000. A0 itself is calculated from real time, not from
the faster model time.

**Tests:** One test compares every limit with Standard. Others run the
controller with the thermal model to PASS, also with update intervals of 130 and
250 ms, because a slow Wokwi simulation can stretch them.

**Alternatives:** A second full table of values (limits could drift apart),
running the whole clock faster (the 1 s stall limit would then mean 0.1 s).

## DR-022: ESP32 firmware

**Decision:** `firmware/` runs the Demo program on an ESP32 in the Wokwi
simulator. `core/` and `hal/` are used unchanged. The firmware adds an ESP32 HAL,
the LCD, the network time and `main.cpp`.

**Chamber and sensors:**
- The temperature comes from the `ThermalModel` in `sim/`, driven by the heater
  output of the controller, so a cycle runs by itself after Start.
- Each potentiometer adds an error of up to +/- 28 C (S) to one sensor. About
  5 % of travel on each side of the centre is a dead zone that means zero.
- A mouse can only turn one knob at a time, so the first one would always cause
  SENSOR_DISAGREEMENT. New offsets are therefore applied to both sensors
  together, after neither knob has moved for 3 s (S). One knob turned gives
  SENSOR_DISAGREEMENT, both turned to the same end gives TEMP_OUT_OF_RANGE.
- 28 C is enough to pass the 45 C limit in PreWash from 20 C, and keeps the
  lowest reading above the plausible minimum of -10 C.
- Both sensors wrong by the same amount before Start is not detected if the
  start conditions still hold. Two equal sensors cannot reveal a common error;
  a real machine needs calibration and independent checks.

**Startup:** `setup()` first switches the heater and pump off and locks the door.
The pin level is set before the pin becomes an output. Until the software runs,
the pins float, so real hardware needs pull resistors that select the safe level.

**Loop:** There is no `delay()` in the loop. Each pass runs a control update if
100 ms have passed, and otherwise writes at most one changed character to the
LCD. A character takes over a millisecond on the 100 kHz I2C bus and a full
screen over 100 ms, so writing the screen at once would delay the control. The
buttons are read on every pass and remembered until the next update, so a short
click on the emergency stop is not missed. The serial buffer holds a whole
record, so printing does not wait either.

**Inputs:** Door and water switches connect to GND in their good position, with
pull-ups. A broken wire reads as door open or water low. The emergency stop
button connects to GND when pressed (S), so a broken wire there is not detected.
A real one is normally closed and latching (DR-013).

**Task watchdog:** The ESP32 task watchdog resets the chip if no control update
has finished for 3 s (S). It is fed only after `controller.update()`, not on
every loop pass, so a loop that still runs but no longer controls is also caught.
It works together with CONTROL_LOOP_STALL (DR-018): the fault handles a loop that
was late and came back, the watchdog handles a loop that never comes back. After
the reset, `setup()` sets the safe outputs, the controller starts in Idle and the
log says that the watchdog restarted it.

Limits: the outputs keep their last state for up to 3 s, the interrupted cycle
leaves no record, and the watchdog is inside the chip it supervises. It does not
replace an external hardware watchdog or a thermal cutout. The simulated chamber
also starts again at 20 C, while a real one would still be hot.

**Wall clock:** The firmware joins the open Wokwi WiFi and starts NTP when it is
connected. Nothing waits for it. Until NTP answers, the time is unknown and the
times in the record are `null`.

**Serial output:** 115200 baud. Lines starting with `#` are logs. The JSON record
is one line starting with `{`. Boot messages of the chip can also appear.

**Build:** PlatformIO, C++17, platform version pinned to Arduino core 4, the
major version that the wokwi.com editor refers to. `platformio.ini` is in the
repo root because it builds `core/` and parts of `sim/` as well.

**Wokwi files:** The web editor does not allow `/` in file names.
`firmware/tools/make_wokwi_files.py` copies all needed files into one flat folder
and changes the includes. CI also builds the generated files, with the default
C++ standard of the core. The same files build and run on wokwi.com.

**Tests:** The knob logic has no Arduino dependency and is unit tested, also
together with the controller and the thermal model. CI only checks that the rest
of the firmware compiles. Its behaviour is checked by hand on wokwi.com. Tested
there: a PASS, DOOR_OPENED, SENSOR_DISAGREEMENT, TEMP_OUT_OF_RANGE,
EMERGENCY_STOP, LOW_WATER_LEVEL, WiFi and NTP. Not tested there: the watchdog
reset and the other four faults, which are tested on the PC only. The firmware
has not run on real hardware.

**Alternatives:** A FreeRTOS task for the LCD (needs locking for shared data),
ESP-IDF without Arduino (more code for the same demo), one potentiometer as the
temperature itself (the user would have to follow the whole cycle by hand),
copying files to Wokwi by hand (the copy would get out of date).

**Sources:** Wokwi documentation, https://docs.wokwi.com (ESP32, ESP32 WiFi,
Libraries, diagram.json).
