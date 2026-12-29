#pragma once

#include "core/CycleRecord.h"
#include "core/SensorValidator.h"

#include <cstdint>
#include <limits>

namespace wdc {

struct PhaseConfig {
    double minTempC;
    double maxTempC;
    std::uint64_t holdTimeMs;
    std::uint64_t maxTimeToReachMs;  // 0 when not used
    bool heaterControlled;
    double heaterSetpointC;
    bool pumpOn;
};

constexpr double kNoMinimumC = -std::numeric_limits<double>::infinity();

// Defaults match the phase table in docs/design.md.
struct CycleConfig {
    //                              min          max    hold      reach     heater  setpoint  pump
    PhaseConfig preWash{            5.0,         45.0,  120'000,  60'000,   false,  0.0,      true};
    PhaseConfig wash{               50.0,        60.0,  300'000,  600'000,  true,   55.0,     true};
    PhaseConfig rinse{              5.0,         60.0,  60'000,   300'000,  false,  0.0,      true};
    PhaseConfig thermalDisinfection{90.0,        95.0,  300'000,  900'000,  true,   92.0,     true};
    PhaseConfig drying{             kNoMinimumC, 95.0,  120'000,  0,        false,  0.0,      false};

    double heaterHysteresisC = 1.0;
    double a0MinTemperatureC = 65.0;
    double a0Target = 3000.0;
    std::uint64_t maxUpdateIntervalMs = 1'000;
    std::uint64_t maxA0SampleGapMs = 1'000;
    double doorUnlockBelowC = 50.0;
    SensorConfig sensors;

    char machineId[kRecordTextCapacity] = "WD-SIM-01";
    char programName[kRecordTextCapacity] = "Standard";
};

}  // namespace wdc
