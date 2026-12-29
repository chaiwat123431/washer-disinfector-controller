#pragma once

#include "core/FaultCode.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace wdc {

// Including the terminating zero.
constexpr std::size_t kRecordTextCapacity = 32;
constexpr std::size_t kCycleIdCapacity = 72;

// Order of CycleRecord::phases: DoorLocked, PreWash, Wash, Rinse,
// ThermalDisinfection, Drying.
constexpr std::size_t kRecordPhaseCount = 6;

enum class CycleResult {
    Pass,
    Fail,
};

struct PhaseTimes {
    bool entered = false;
    // Milliseconds since cycle start, from the monotonic clock.
    std::uint64_t startMs = 0;
    std::uint64_t endMs = 0;
};

struct CycleRecord {
    static constexpr int kSchemaVersion = 1;

    char cycleId[kCycleIdCapacity] = {};
    char machineId[kRecordTextCapacity] = {};
    char programName[kRecordTextCapacity] = {};
    // Unix time in seconds, 0 when the wall clock is unknown.
    std::int64_t startEpochS = 0;
    std::int64_t endEpochS = 0;
    std::uint64_t durationMs = 0;
    std::array<PhaseTimes, kRecordPhaseCount> phases{};
    // NaN when no valid reading was seen.
    double minTemperatureC = std::numeric_limits<double>::quiet_NaN();
    double maxTemperatureC = std::numeric_limits<double>::quiet_NaN();
    double a0 = 0.0;
    CycleResult result = CycleResult::Fail;
    FaultCode faultCode = FaultCode::None;
};

struct JsonResult {
    bool ok;
    // Without the terminating zero. 0 when ok is false.
    std::size_t length;
};

// Writes the record as one line of JSON, see docs/cycle-record.md. If the
// buffer is too small, nothing usable is written and ok is false.
JsonResult writeCycleRecordJson(const CycleRecord& record, char* buffer, std::size_t bufferSize);

}  // namespace wdc
