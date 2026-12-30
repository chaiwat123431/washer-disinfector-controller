# Cycle Record Format

Every cycle, PASS or FAIL, produces one cycle record. The controller fills a
fixed-size `CycleRecord` (`core/include/core/CycleRecord.h`) once per cycle, at
the moment it enters Complete or SafeState. `writeCycleRecordJson()` turns it
into JSON. The simulator prints that JSON as one line on stdout. The ESP32
firmware prints it as one line on the serial port, between log lines that start
with `#`.

Other programs read these records, so the format is stable. Any change that
removes, renames or changes the meaning of a field increases `schemaVersion`.
Adding a new field does not.

This is the output of an educational simulator, not a validated record from
certified medical equipment.

## Fields

| Field | Type | Unit | Description |
|---|---|---|---|
| `schemaVersion` | integer | | Format version. Currently `1`. |
| `cycleId` | string | | `<machineId>-<startEpochS>-<counter>`, see below. |
| `machineId` | string | | Machine identifier from the config, at most 31 bytes. |
| `programName` | string | | Program name from the config, at most 31 bytes. `Standard` or `Demo`. A `Demo` record is from a short demonstration program and never shows a real disinfection cycle. |
| `startEpochS` | integer or null | s | Unix time (UTC) when the cycle started. `null` when the wall clock is unknown. |
| `endEpochS` | integer or null | s | Unix time (UTC) when the record was written. `null` when the wall clock is unknown. |
| `durationMs` | integer | ms | Time from cycle start to the end of the cycle, from the monotonic clock. |
| `phases` | object | | One entry per phase, always in this order: `doorLocked`, `preWash`, `wash`, `rinse`, `thermalDisinfection`, `drying`. |
| `phases.<name>` | object or null | | `null` if the phase was never entered. |
| `phases.<name>.startMs` | integer | ms | Phase entry, since cycle start. |
| `phases.<name>.endMs` | integer | ms | Phase exit, since cycle start. For the phase where a fault happened, this is the fault time. |
| `minTemperatureC` | number or null | C | Lowest valid reading during the cycle. `null` if no reading was valid. |
| `maxTemperatureC` | number or null | C | Highest valid reading during the cycle. `null` if no reading was valid. |
| `a0` | number or null | s | A0 accumulated in ThermalDisinfection (see `docs/design.md`, DR-010). `null` only if the value is not finite. |
| `result` | string | | `"PASS"` or `"FAIL"`. |
| `faultCode` | string or null | | `null` on PASS. On FAIL, the first fault of the cycle, one of the names below. |

Temperatures and A0 are written with two decimals.

Fault code names, in priority order (details in `docs/design.md`):
`EMERGENCY_STOP`, `DOOR_OPENED`, `CONTROL_LOOP_STALL`, `SENSOR_INVALID`,
`SENSOR_DISAGREEMENT`, `TEMP_OUT_OF_RANGE`, `LOW_WATER_LEVEL`,
`HEATER_TIMEOUT`, `A0_NOT_REACHED`.

### Cycle start and end

The cycle starts when the controller accepts the Start press and enters
DoorLocked. It ends when the controller enters Complete (PASS) or SafeState
(FAIL). Cooling down and unlocking the door after that are not part of the
record.

### cycleId uniqueness

`counter` starts at 1 after every power-up and goes up by one per cycle. It is
not stored, so it restarts after a reboot. Ids are therefore only unique when
the wall clock is known: with a known clock, two cycles with the same counter
have a different `startEpochS`. With an unknown clock the id contains `0` for
the time, for example `WD-SIM-01-0-1`, and ids repeat after every reboot.

### Strings

Strings are escaped as JSON requires: `"` and `\` are escaped, and control
characters become `\n`, `\r`, `\t` or `\u00XX`. Other bytes are copied
as they are, so ids should be ASCII or UTF-8.

## Example: PASS

The real output is a single line. It is shown indented here for reading.

```json
{
  "schemaVersion": 1,
  "cycleId": "WD-SIM-01-1767225600-1",
  "machineId": "WD-SIM-01",
  "programName": "Standard",
  "startEpochS": 1767225600,
  "endEpochS": 1767226501,
  "durationMs": 900600,
  "phases": {
    "doorLocked": {
      "startMs": 0,
      "endMs": 100
    },
    "preWash": {
      "startMs": 100,
      "endMs": 120200
    },
    "wash": {
      "startMs": 120200,
      "endMs": 420300
    },
    "rinse": {
      "startMs": 420300,
      "endMs": 480400
    },
    "thermalDisinfection": {
      "startMs": 480400,
      "endMs": 780500
    },
    "drying": {
      "startMs": 780500,
      "endMs": 900600
    }
  },
  "minTemperatureC": 20.00,
  "maxTemperatureC": 92.00,
  "a0": 4754.23,
  "result": "PASS",
  "faultCode": null
}
```

## Example: FAIL

The door was opened during Wash, 200 s after the start.

```json
{
  "schemaVersion": 1,
  "cycleId": "WD-SIM-01-1767225600-2",
  "machineId": "WD-SIM-01",
  "programName": "Standard",
  "startEpochS": 1767225600,
  "endEpochS": 1767225800,
  "durationMs": 200000,
  "phases": {
    "doorLocked": {
      "startMs": 0,
      "endMs": 100
    },
    "preWash": {
      "startMs": 100,
      "endMs": 120200
    },
    "wash": {
      "startMs": 120200,
      "endMs": 200000
    },
    "rinse": null,
    "thermalDisinfection": null,
    "drying": null
  },
  "minTemperatureC": 20.00,
  "maxTemperatureC": 55.50,
  "a0": 0.00,
  "result": "FAIL",
  "faultCode": "DOOR_OPENED"
}
```
