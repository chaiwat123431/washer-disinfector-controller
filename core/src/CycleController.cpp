#include "core/CycleController.h"

namespace wdc {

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

void CycleController::readInputs() {
    nowMs_ = hal_.clock.monotonicMs();
    elapsedMs_ = hasUpdated_ ? nowMs_ - lastUpdateMs_ : 0;
    lastUpdateMs_ = nowMs_;
    hasUpdated_ = true;

    readings_ = validator_.validate(hal_.temperatureA.readCelsius(),
                                    hal_.temperatureB.readCelsius());
    doorClosed_ = hal_.door.isClosed();
    emergencyStopPressed_ = hal_.emergencyStop.isPressed();

    const bool startPressedNow = hal_.startButton.isPressed();
    startPressed_ = startPressedNow && !startWasPressed_;
    startWasPressed_ = startPressedNow;
}

void CycleController::runPhaseLogic() {
    if (const PhaseConfig* phase = phaseConfigFor(state_)) {
        updateRangeReached(*phase);
    }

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
        accumulateA0();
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
    heaterOn_ = phase != nullptr && phase->heaterControlled && heaterDemand(*phase);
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
    state_ = next;
    rangeReached_ = false;
    heaterOn_ = false;
    if (next == State::DoorLocked) {
        a0_.reset();
        faultCode_ = FaultCode::None;
    }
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

bool CycleController::heaterDemand(const PhaseConfig& phase) const {
    if (readings_.validCount == 0) {
        return false;
    }
    if (readings_.lowestC < phase.heaterSetpointC - config_.heaterHysteresisC) {
        return true;
    }
    if (readings_.lowestC >= phase.heaterSetpointC) {
        return false;
    }
    return heaterOn_;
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
