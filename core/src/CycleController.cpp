#include "core/CycleController.h"

#include "core/HeaterControl.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace wdc {

namespace {

// Index into CycleRecord::phases, -1 for states that are not recorded.
int recordPhaseIndex(State state) {
    switch (state) {
    case State::DoorLocked:
        return 0;
    case State::PreWash:
        return 1;
    case State::Wash:
        return 2;
    case State::Rinse:
        return 3;
    case State::ThermalDisinfection:
        return 4;
    case State::Drying:
        return 5;
    case State::Idle:
    case State::Complete:
    case State::SafeState:
        return -1;
    }
    return -1;
}

}  // namespace

const char* stateName(State state) {
    switch (state) {
    case State::Idle:
        return "Idle";
    case State::DoorLocked:
        return "DoorLocked";
    case State::PreWash:
        return "PreWash";
    case State::Wash:
        return "Wash";
    case State::Rinse:
        return "Rinse";
    case State::ThermalDisinfection:
        return "ThermalDisinfection";
    case State::Drying:
        return "Drying";
    case State::Complete:
        return "Complete";
    case State::SafeState:
        return "SafeState";
    }
    return "Unknown";
}

CycleController::CycleController(const CycleConfig& config, const CycleHal& hal)
    : config_(config),
      hal_(hal),
      validator_(config.sensors),
      a0_(config.a0MinTemperatureC) {}

void CycleController::update() {
    readInputs();
    const FaultCode fault = detectFault();
    if (fault != FaultCode::None) {
        enterSafeState(fault);
    } else {
        runPhaseLogic();
    }
    writeOutputs();
}

State CycleController::state() const {
    return state_;
}

double CycleController::lowestTemperatureC() const {
    return readings_.lowestC;
}

double CycleController::highestTemperatureC() const {
    return readings_.highestC;
}

double CycleController::a0() const {
    return a0_.value();
}

FaultCode CycleController::faultCode() const {
    return faultCode_;
}

const CycleRecord& CycleController::lastRecord() const {
    return lastRecord_;
}

std::uint32_t CycleController::recordCount() const {
    return recordCount_;
}

void CycleController::readInputs() {
    nowMs_ = hal_.clock.monotonicMs();
    elapsedMs_ = hasUpdated_ ? nowMs_ - lastUpdateMs_ : 0;
    lastUpdateMs_ = nowMs_;
    hasUpdated_ = true;

    readings_ = validator_.validate(hal_.temperatureA.readCelsius(),
                                    hal_.temperatureB.readCelsius());
    doorClosed_ = hal_.door.isClosed();
    waterLevelOk_ = hal_.waterLevel.isLevelOk();
    emergencyStopPressed_ = hal_.emergencyStop.isPressed();

    const bool startPressedNow = hal_.startButton.isPressed();
    startPressed_ = startPressedNow && !startWasPressed_;
    startWasPressed_ = startPressedNow;

    // Part of the input stage so that the fault checks see this update's values.
    if (const PhaseConfig* phase = phaseConfigFor(state_)) {
        updateRangeReached(*phase);
    }
    if (state_ == State::ThermalDisinfection) {
        accumulateA0();
    }
    if (isRunning()) {
        trackTemperatures();
    }
}

void CycleController::runPhaseLogic() {
    switch (state_) {
    case State::Idle:
        if (startAllowed()) {
            enterState(State::DoorLocked);
        }
        break;
    case State::DoorLocked:
        // An open door is already caught as DOOR_OPENED by the fault checks.
        enterState(State::PreWash);
        break;
    case State::PreWash:
        if (holdTimeElapsed(config_.preWash)) {
            enterState(State::Wash);
        }
        break;
    case State::Wash:
        if (holdTimeElapsed(config_.wash)) {
            enterState(State::Rinse);
        }
        break;
    case State::Rinse:
        if (holdTimeElapsed(config_.rinse)) {
            enterState(State::ThermalDisinfection);
        }
        break;
    case State::ThermalDisinfection:
        if (holdTimeElapsed(config_.thermalDisinfection) && a0_.value() >= config_.a0Target) {
            enterState(State::Drying);
        }
        break;
    case State::Drying:
        if (holdTimeElapsed(config_.drying)) {
            enterState(State::Complete);
        }
        break;
    case State::Complete:
        if (chamberCoolEnoughToUnlock()) {
            enterState(State::Idle);
        }
        break;
    case State::SafeState:
        if (startPressed_) {
            acknowledged_ = true;
        }
        if (acknowledged_ && !emergencyStopPressed_ && chamberCoolEnoughToUnlock()) {
            enterState(State::Idle);
        }
        break;
    }
}

void CycleController::writeOutputs() {
    const PhaseConfig* phase = phaseConfigFor(state_);
    heaterOn_ = phase != nullptr && phase->heaterControlled &&
                heaterDemand(readings_, phase->heaterSetpointC, config_.heaterHysteresisC,
                             heaterOn_);
    const bool pumpOn = phase != nullptr && phase->pumpOn;
    const bool doorLocked = !doorMayUnlock();

    hal_.heater.setOn(heaterOn_);
    hal_.pump.setOn(pumpOn);
    if (doorLocked) {
        hal_.doorLock.lock();
    } else {
        hal_.doorLock.unlock();
    }
}

FaultCode CycleController::detectFault() const {
    if (!isRunning()) {
        return FaultCode::None;
    }
    // Priority order from the fault table in docs/design.md.
    if (emergencyStopPressed_) {
        return FaultCode::EmergencyStop;
    }
    if (!doorClosed_) {
        return FaultCode::DoorOpened;
    }
    if (elapsedMs_ > config_.maxUpdateIntervalMs) {
        return FaultCode::ControlLoopStall;
    }
    if (readings_.status == SensorStatus::Invalid) {
        return FaultCode::SensorInvalid;
    }
    if (readings_.status == SensorStatus::Disagreement) {
        return FaultCode::SensorDisagreement;
    }

    const PhaseConfig* phase = phaseConfigFor(state_);
    if (phase == nullptr) {
        return FaultCode::None;
    }
    if (temperatureOutOfRange(*phase)) {
        return FaultCode::TempOutOfRange;
    }
    // The pump would run dry.
    if (phase->pumpOn && !waterLevelOk_) {
        return FaultCode::LowWaterLevel;
    }
    if (heaterTimedOut(*phase)) {
        return FaultCode::HeaterTimeout;
    }
    if (state_ == State::ThermalDisinfection && holdTimeElapsed(*phase) &&
        a0_.value() < config_.a0Target) {
        return FaultCode::A0NotReached;
    }
    return FaultCode::None;
}

void CycleController::enterSafeState(FaultCode code) {
    if (faultCode_ == FaultCode::None) {
        faultCode_ = code;
    }
    acknowledged_ = false;
    enterState(State::SafeState);
}

void CycleController::enterState(State next) {
    const State previous = state_;
    state_ = next;
    stateEnteredMs_ = nowMs_;
    rangeReached_ = false;
    heaterOn_ = false;
    if (next == State::DoorLocked) {
        a0_.reset();
        faultCode_ = FaultCode::None;
        beginRecord();
    }
    updateRecordPhases(previous, next);
    if (next == State::Complete) {
        finishRecord(CycleResult::Pass);
    } else if (next == State::SafeState) {
        finishRecord(CycleResult::Fail);
    }
}

void CycleController::beginRecord() {
    ++cycleCounter_;
    cycleStartMs_ = nowMs_;
    currentRecord_ = CycleRecord{};
    std::memcpy(currentRecord_.machineId, config_.machineId, kRecordTextCapacity);
    std::memcpy(currentRecord_.programName, config_.programName, kRecordTextCapacity);
    currentRecord_.machineId[kRecordTextCapacity - 1] = '\0';
    currentRecord_.programName[kRecordTextCapacity - 1] = '\0';
    currentRecord_.startEpochS = hal_.clock.epochSeconds();
    std::snprintf(currentRecord_.cycleId, kCycleIdCapacity, "%s-%lld-%u",
                  currentRecord_.machineId,
                  static_cast<long long>(currentRecord_.startEpochS),
                  static_cast<unsigned>(cycleCounter_));
}

void CycleController::updateRecordPhases(State previous, State next) {
    const std::uint64_t sinceStartMs = nowMs_ - cycleStartMs_;
    const int previousIndex = recordPhaseIndex(previous);
    if (previousIndex >= 0) {
        currentRecord_.phases[static_cast<std::size_t>(previousIndex)].endMs = sinceStartMs;
    }
    const int nextIndex = recordPhaseIndex(next);
    if (nextIndex >= 0) {
        PhaseTimes& phase = currentRecord_.phases[static_cast<std::size_t>(nextIndex)];
        phase.entered = true;
        phase.startMs = sinceStartMs;
    }
}

void CycleController::trackTemperatures() {
    if (readings_.validCount == 0) {
        return;
    }
    double& minC = currentRecord_.minTemperatureC;
    double& maxC = currentRecord_.maxTemperatureC;
    if (std::isnan(minC) || readings_.lowestC < minC) {
        minC = readings_.lowestC;
    }
    if (std::isnan(maxC) || readings_.highestC > maxC) {
        maxC = readings_.highestC;
    }
}

void CycleController::finishRecord(CycleResult result) {
    currentRecord_.endEpochS = hal_.clock.epochSeconds();
    currentRecord_.durationMs = nowMs_ - cycleStartMs_;
    currentRecord_.a0 = a0_.value();
    currentRecord_.result = result;
    currentRecord_.faultCode = faultCode_;
    lastRecord_ = currentRecord_;
    ++recordCount_;
}

void CycleController::updateRangeReached(const PhaseConfig& phase) {
    if (rangeReached_ || readings_.validCount == 0) {
        return;
    }
    if (readings_.lowestC >= phase.minTempC && readings_.highestC <= phase.maxTempC) {
        rangeReached_ = true;
        holdStartMs_ = nowMs_;
    }
}

bool CycleController::holdTimeElapsed(const PhaseConfig& phase) const {
    return rangeReached_ && nowMs_ - holdStartMs_ >= phase.holdTimeMs;
}

void CycleController::accumulateA0() {
    // An interval without measurements must not add A0.
    if (elapsedMs_ > config_.maxA0SampleGapMs) {
        return;
    }
    a0_.addSample(readings_.lowestC, static_cast<double>(elapsedMs_) / 1000.0);
}

bool CycleController::temperatureOutOfRange(const PhaseConfig& phase) const {
    return readings_.highestC > phase.maxTempC ||
           (rangeReached_ && readings_.lowestC < phase.minTempC);
}

bool CycleController::heaterTimedOut(const PhaseConfig& phase) const {
    return phase.maxTimeToReachMs > 0 && !rangeReached_ &&
           nowMs_ - stateEnteredMs_ > phase.maxTimeToReachMs;
}

bool CycleController::startAllowed() const {
    const PhaseConfig& preWash = config_.preWash;
    return startPressed_ && doorClosed_ && !emergencyStopPressed_ &&
           readings_.status == SensorStatus::Ok && readings_.lowestC >= preWash.minTempC &&
           readings_.highestC <= preWash.maxTempC;
}

bool CycleController::chamberCoolEnoughToUnlock() const {
    return readings_.validCount > 0 && readings_.highestC < config_.doorUnlockBelowC;
}

bool CycleController::doorMayUnlock() const {
    // Also applies in Idle: after a power loss the chamber may still be hot.
    // SafeState keeps the door locked until the fault is acknowledged.
    const bool stateAllowsUnlock = state_ == State::Idle || state_ == State::Complete;
    return stateAllowsUnlock && chamberCoolEnoughToUnlock();
}

bool CycleController::isRunning() const {
    return state_ == State::DoorLocked || phaseConfigFor(state_) != nullptr;
}

const PhaseConfig* CycleController::phaseConfigFor(State state) const {
    switch (state) {
    case State::PreWash:
        return &config_.preWash;
    case State::Wash:
        return &config_.wash;
    case State::Rinse:
        return &config_.rinse;
    case State::ThermalDisinfection:
        return &config_.thermalDisinfection;
    case State::Drying:
        return &config_.drying;
    case State::Idle:
    case State::DoorLocked:
    case State::Complete:
    case State::SafeState:
        return nullptr;
    }
    return nullptr;
}

}  // namespace wdc
