#pragma once

#include "core/A0Calculator.h"
#include "core/CycleRecord.h"
#include "core/FaultCode.h"
#include "core/PhaseConfig.h"
#include "core/SensorValidator.h"
#include "hal/IButton.h"
#include "hal/IClock.h"
#include "hal/IDoorLock.h"
#include "hal/IDoorSensor.h"
#include "hal/IHeater.h"
#include "hal/IPump.h"
#include "hal/ITemperatureSensor.h"
#include "hal/IWaterLevelSensor.h"

#include <cstdint>

namespace wdc {

enum class State {
    Idle,
    DoorLocked,
    PreWash,
    Wash,
    Rinse,
    ThermalDisinfection,
    Drying,
    Complete,
    SafeState,
};

const char* stateName(State state);

struct CycleHal {
    ITemperatureSensor& temperatureA;
    ITemperatureSensor& temperatureB;
    IWaterLevelSensor& waterLevel;
    IDoorSensor& door;
    IDoorLock& doorLock;
    IHeater& heater;
    IPump& pump;
    IButton& startButton;
    IButton& emergencyStop;
    IClock& clock;
};

class CycleController {
public:
    CycleController(const CycleConfig& config, const CycleHal& hal);

    void update();

    State state() const;
    double lowestTemperatureC() const;
    double highestTemperatureC() const;
    double a0() const;
    FaultCode faultCode() const;

    // The record of the last finished cycle. recordCount() goes up by one each
    // time a cycle ends, so a caller can tell when a new record is ready.
    const CycleRecord& lastRecord() const;
    std::uint32_t recordCount() const;

private:
    void readInputs();
    void runPhaseLogic();
    void writeOutputs();

    FaultCode detectFault() const;
    void enterSafeState(FaultCode code);
    void enterState(State next);
    void beginRecord();
    void updateRecordPhases(State previous, State next);
    void trackTemperatures();
    void finishRecord(CycleResult result);
    void updateRangeReached(const PhaseConfig& phase);
    bool holdTimeElapsed(const PhaseConfig& phase) const;
    void accumulateA0();
    bool startAllowed() const;
    bool temperatureOutOfRange(const PhaseConfig& phase) const;
    bool heaterTimedOut(const PhaseConfig& phase) const;
    bool chamberCoolEnoughToUnlock() const;
    bool doorMayUnlock() const;
    bool isRunning() const;
    const PhaseConfig* phaseConfigFor(State state) const;

    CycleConfig config_;
    CycleHal hal_;
    SensorValidator validator_;
    A0Calculator a0_;

    State state_ = State::Idle;
    FaultCode faultCode_ = FaultCode::None;
    bool acknowledged_ = false;

    SensorReadings readings_;
    bool doorClosed_ = false;
    bool waterLevelOk_ = false;
    bool emergencyStopPressed_ = false;
    bool startPressed_ = false;
    // Starts true so that a button held at power-up is not taken as a press.
    bool startWasPressed_ = true;

    std::uint64_t nowMs_ = 0;
    std::uint64_t lastUpdateMs_ = 0;
    std::uint64_t elapsedMs_ = 0;
    bool hasUpdated_ = false;

    std::uint64_t stateEnteredMs_ = 0;
    bool rangeReached_ = false;
    std::uint64_t holdStartMs_ = 0;
    bool heaterOn_ = false;

    CycleRecord currentRecord_;
    CycleRecord lastRecord_;
    std::uint64_t cycleStartMs_ = 0;
    std::uint32_t cycleCounter_ = 0;
    std::uint32_t recordCount_ = 0;
};

}  // namespace wdc
