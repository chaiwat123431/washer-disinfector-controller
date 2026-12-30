#pragma once

#include "core/FaultCode.h"

#include <string>

namespace wdc::sim {

constexpr int kExitPass = 0;
constexpr int kExitFail = 1;
constexpr int kExitUsage = 2;

struct SimOptions {
    FaultCode fault = FaultCode::None;
    bool demoProgram = false;
    // Simulated seconds per real second. Ignored when maxSpeed is set.
    double speed = 1.0;
    bool maxSpeed = false;
};

// Runs one cycle and returns kExitPass or kExitFail. Logs go to stderr, the
// JSON cycle record to stdout.
int runSimulation(const SimOptions& options);

// CLI fault names are the design.md names in lower case, e.g. heater_timeout.
bool parseFaultName(const std::string& name, FaultCode& fault);
std::string faultOptionNames();

}  // namespace wdc::sim
