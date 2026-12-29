#include "core/FaultCode.h"

namespace wdc {

const char* faultCodeName(FaultCode code) {
    switch (code) {
    case FaultCode::None:
        return nullptr;
    case FaultCode::EmergencyStop:
        return "EMERGENCY_STOP";
    case FaultCode::DoorOpened:
        return "DOOR_OPENED";
    case FaultCode::ControlLoopStall:
        return "CONTROL_LOOP_STALL";
    case FaultCode::SensorInvalid:
        return "SENSOR_INVALID";
    case FaultCode::SensorDisagreement:
        return "SENSOR_DISAGREEMENT";
    case FaultCode::TempOutOfRange:
        return "TEMP_OUT_OF_RANGE";
    case FaultCode::LowWaterLevel:
        return "LOW_WATER_LEVEL";
    case FaultCode::HeaterTimeout:
        return "HEATER_TIMEOUT";
    case FaultCode::A0NotReached:
        return "A0_NOT_REACHED";
    }
    return nullptr;
}

}  // namespace wdc
