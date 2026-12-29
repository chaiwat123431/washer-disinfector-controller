#pragma once

#include "core/SensorValidator.h"

namespace wdc {

// On/off control with hysteresis on the lowest reading. Always off unless the
// sensor status is Ok: with NaN both hysteresis comparisons are false, so the
// previous ON state would otherwise be kept.
bool heaterDemand(const SensorReadings& readings, double setpointC, double hysteresisC,
                  bool heaterOn);

}  // namespace wdc
