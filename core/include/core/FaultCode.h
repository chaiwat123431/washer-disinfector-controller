#pragma once

namespace wdc {

// Listed in priority order, highest first, after None.
enum class FaultCode {
    None,
    EmergencyStop,
    DoorOpened,
    ControlLoopStall,
    SensorInvalid,
    SensorDisagreement,
    TempOutOfRange,
    LowWaterLevel,
    HeaterTimeout,
    A0NotReached,
};

// Name used in docs/design.md and in the cycle record, nullptr for None.
const char* faultCodeName(FaultCode code);

}  // namespace wdc
