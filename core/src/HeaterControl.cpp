#include "core/HeaterControl.h"

namespace wdc {

bool heaterDemand(const SensorReadings& readings, double setpointC, double hysteresisC,
                  bool heaterOn) {
    if (readings.status != SensorStatus::Ok) {
        return false;
    }
    if (readings.lowestC < setpointC - hysteresisC) {
        return true;
    }
    if (readings.lowestC >= setpointC) {
        return false;
    }
    return heaterOn;
}

}  // namespace wdc
