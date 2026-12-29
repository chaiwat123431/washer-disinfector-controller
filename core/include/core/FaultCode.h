#pragma once

namespace wdc {

// Listed in priority order, highest first, after None.
enum class FaultCode {
    None,
    EmergencyStop,
    DoorOpened,
    SensorInvalid,
    SensorDisagreement,
    TempOutOfRange,
    LowWaterLevel,
    HeaterTimeout,
    A0NotReached,
};

}  // namespace wdc
