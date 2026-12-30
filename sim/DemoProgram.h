#pragma once

#include "core/PhaseConfig.h"

namespace wdc::sim {

// Demo times are Standard times divided by this factor, and the thermal model
// has to run faster by the same factor.
constexpr int kDemoTimeScale = 10;

// Short program for demonstration only. It is not a real disinfection cycle.
CycleConfig demoConfig();

}  // namespace wdc::sim
