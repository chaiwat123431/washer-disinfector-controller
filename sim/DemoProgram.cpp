#include "DemoProgram.h"

#include <cstdio>

namespace wdc::sim {

CycleConfig demoConfig() {
    // Starts from Standard so that the temperature limits and safety rules
    // cannot drift apart.
    CycleConfig config;
    for (PhaseConfig* phase : {&config.preWash, &config.wash, &config.rinse,
                               &config.thermalDisinfection, &config.drying}) {
        phase->holdTimeMs /= kDemoTimeScale;
        phase->maxTimeToReachMs /= kDemoTimeScale;
    }
    config.a0Target /= kDemoTimeScale;
    std::snprintf(config.programName, sizeof config.programName, "Demo");
    return config;
}

}  // namespace wdc::sim
