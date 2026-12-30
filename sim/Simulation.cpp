#include "Simulation.h"

#include "DemoProgram.h"
#include "SimHal.h"
#include "ThermalModel.h"

#include "core/CycleController.h"
#include "core/CycleRecord.h"
#include "core/PhaseConfig.h"

#include <cctype>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <thread>

namespace wdc::sim {

namespace {

constexpr std::uint64_t kStepMs = 100;
constexpr std::uint64_t kStartPressMs = 1'000;
constexpr std::uint64_t kStallMs = 2'000;
constexpr std::uint64_t kClearCauseDelayMs = 5'000;
constexpr std::uint64_t kAcknowledgeDelayMs = 10'000;
constexpr std::uint64_t kMaxSimulatedMs = 6ULL * 3600 * 1000;
constexpr std::uint64_t kShortThermalHoldMs = 10'000;
constexpr double kStartTemperatureC = 20.0;

constexpr FaultCode kInjectableFaults[] = {
    FaultCode::EmergencyStop,  FaultCode::DoorOpened,         FaultCode::ControlLoopStall,
    FaultCode::SensorInvalid,  FaultCode::SensorDisagreement, FaultCode::TempOutOfRange,
    FaultCode::LowWaterLevel,  FaultCode::HeaterTimeout,      FaultCode::A0NotReached,
};

struct Injection {
    State phase;
    std::uint64_t afterMs;
};

// Where each fault is injected: the phase and the time after entering it.
Injection injectionFor(FaultCode fault) {
    switch (fault) {
    case FaultCode::EmergencyStop:
        return {State::Wash, 30'000};
    case FaultCode::DoorOpened:
        return {State::Rinse, 20'000};
    case FaultCode::ControlLoopStall:
        return {State::ThermalDisinfection, 60'000};
    case FaultCode::SensorInvalid:
        return {State::Wash, 60'000};
    case FaultCode::SensorDisagreement:
        return {State::ThermalDisinfection, 30'000};
    case FaultCode::TempOutOfRange:
        return {State::Rinse, 10'000};
    case FaultCode::LowWaterLevel:
        return {State::Wash, 45'000};
    case FaultCode::HeaterTimeout:
        return {State::PreWash, 0};
    case FaultCode::A0NotReached:
    case FaultCode::None:
        break;
    }
    return {State::Idle, 0};
}

std::string lowerCase(const char* text) {
    std::string result(text);
    for (char& c : result) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return result;
}

std::uint64_t timeScaleFor(const SimOptions& options) {
    return options.demoProgram ? kDemoTimeScale : 1;
}

CycleConfig makeConfig(const SimOptions& options) {
    CycleConfig config = options.demoProgram ? demoConfig() : CycleConfig{};
    if (options.fault == FaultCode::A0NotReached) {
        config.thermalDisinfection.holdTimeMs = kShortThermalHoldMs / timeScaleFor(options);
    }
    return config;
}

class Simulation {
public:
    explicit Simulation(const SimOptions& options)
        : options_(options),
          timeScale_(timeScaleFor(options)),
          config_(makeConfig(options)),
          model_(kStartTemperatureC),
          clock_(static_cast<std::int64_t>(std::time(nullptr))),
          sensorA_(model_),
          sensorB_(model_),
          controller_(config_, CycleHal{sensorA_, sensorB_, water_, door_, doorLock_, heater_,
                                        pump_, startButton_, emergencyStop_, clock_}) {}

    int run();

private:
    void step();
    void injectFault();
    void clearFaultCause();
    bool publishRecord();
    void pace();
    void log(const char* format, ...);

    SimOptions options_;
    std::uint64_t timeScale_;
    CycleConfig config_;
    ThermalModel model_;
    SimClock clock_;
    SimTemperatureSensor sensorA_;
    SimTemperatureSensor sensorB_;
    SimWaterLevelSensor water_;
    SimDoorSensor door_;
    SimDoorLock doorLock_;
    SimHeater heater_;
    SimPump pump_;
    SimButton startButton_;
    SimButton emergencyStop_;
    CycleController controller_;

    std::chrono::steady_clock::time_point realStart_ = std::chrono::steady_clock::now();
    std::uint64_t pendingExtraMs_ = 0;
    std::uint64_t acknowledgeAtMs_ = 0;
};

int Simulation::run() {
    const Injection injection = injectionFor(options_.fault);
    bool injected = options_.fault == FaultCode::None || options_.fault == FaultCode::A0NotReached;
    if (options_.fault == FaultCode::A0NotReached) {
        log("config: ThermalDisinfection hold time shortened to %.0f s",
            static_cast<double>(config_.thermalDisinfection.holdTimeMs) / 1000.0);
    }

    if (options_.demoProgram) {
        log("Demo program: for demonstration only, not a real disinfection cycle");
    }

    State state = controller_.state();
    bool doorLocked = doorLock_.locked;
    std::uint64_t stateEnteredMs = 0;
    bool haveRecord = false;
    bool passed = false;
    std::uint64_t recordAtMs = 0;
    bool causeCleared = false;

    while (clock_.monotonicMs() < kMaxSimulatedMs) {
        if (!injected && state == injection.phase &&
            clock_.monotonicMs() - stateEnteredMs >= injection.afterMs / timeScale_) {
            injectFault();
            injected = true;
        }

        step();
        const std::uint64_t nowMs = clock_.monotonicMs();

        if (controller_.state() != state) {
            log("%s -> %s  T=%.1f C  A0=%.0f", stateName(state), stateName(controller_.state()),
                model_.temperatureC(), controller_.a0());
            state = controller_.state();
            stateEnteredMs = nowMs;
        }
        if (doorLock_.locked != doorLocked) {
            doorLocked = doorLock_.locked;
            log("door %s  T=%.1f C", doorLocked ? "locked" : "unlocked", model_.temperatureC());
        }

        if (!haveRecord && controller_.recordCount() > 0) {
            if (!publishRecord()) {
                return kExitFail;
            }
            haveRecord = true;
            passed = controller_.lastRecord().result == CycleResult::Pass;
            recordAtMs = nowMs;
            if (!passed) {
                acknowledgeAtMs_ = nowMs + kAcknowledgeDelayMs;
            }
        }
        if (haveRecord && !passed && !causeCleared && nowMs >= recordAtMs + kClearCauseDelayMs) {
            clearFaultCause();
            causeCleared = true;
        }
        if (haveRecord && state == State::Idle && !doorLock_.locked) {
            return passed ? kExitPass : kExitFail;
        }

        pace();
    }

    log("simulation did not finish within %.0f h", kMaxSimulatedMs / 3'600'000.0);
    return kExitFail;
}

// Physics first, with the heater state from the previous update, then one
// controller update at the new time.
void Simulation::step() {
    const std::uint64_t stepMs = kStepMs + pendingExtraMs_;
    pendingExtraMs_ = 0;
    const std::uint64_t nextMs = clock_.monotonicMs() + stepMs;

    startButton_.pressed = nextMs == kStartPressMs || nextMs == acknowledgeAtMs_;

    clock_.advanceMs(stepMs);
    if (startButton_.pressed) {
        log(nextMs == kStartPressMs ? "operator: presses Start" : "operator: presses Reset");
    }
    model_.step(static_cast<double>(stepMs * timeScale_) / 1000.0, heater_.producesHeat());
    controller_.update();
}

void Simulation::injectFault() {
    switch (options_.fault) {
    case FaultCode::EmergencyStop:
        emergencyStop_.pressed = true;
        log("inject: emergency stop pressed");
        break;
    case FaultCode::DoorOpened:
        door_.closed = false;
        log("inject: door opened");
        break;
    case FaultCode::ControlLoopStall:
        pendingExtraMs_ = kStallMs;
        log("inject: control loop stalls for %.1f s", kStallMs / 1000.0);
        break;
    case FaultCode::SensorInvalid:
        sensorA_.failed = true;
        log("inject: temperature sensor A gives no reading");
        break;
    case FaultCode::SensorDisagreement:
        sensorB_.offsetC = 3.0;
        log("inject: temperature sensor B reads 3.0 C too high");
        break;
    case FaultCode::TempOutOfRange:
        model_.setExternalHeatCPerS(1.5);
        log("inject: hot water inlet heats the chamber");
        break;
    case FaultCode::LowWaterLevel:
        water_.levelOk = false;
        log("inject: water level low");
        break;
    case FaultCode::HeaterTimeout:
        heater_.broken = true;
        log("inject: heater element broken");
        break;
    case FaultCode::A0NotReached:
    case FaultCode::None:
        break;
    }
}

// What an operator can fix before acknowledging. A broken sensor or heater
// stays broken.
void Simulation::clearFaultCause() {
    emergencyStop_.pressed = false;
    door_.closed = true;
    water_.levelOk = true;
    model_.setExternalHeatCPerS(0.0);
    log("operator: clears the cause (e-stop released, door closed, water restored)");
}

bool Simulation::publishRecord() {
    char buffer[1024];
    const JsonResult json = writeCycleRecordJson(controller_.lastRecord(), buffer, sizeof buffer);
    if (!json.ok) {
        log("error: cycle record does not fit into %zu bytes", sizeof buffer);
        return false;
    }
    std::fwrite(buffer, 1, json.length, stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);

    const CycleRecord& record = controller_.lastRecord();
    const char* fault = faultCodeName(record.faultCode);
    log("cycle record written: %s%s%s", record.result == CycleResult::Pass ? "PASS" : "FAIL",
        fault != nullptr ? " " : "", fault != nullptr ? fault : "");
    return true;
}

// Real time only paces the output. Simulated time always moves in fixed steps,
// so the result does not depend on the speed.
void Simulation::pace() {
    if (options_.maxSpeed) {
        return;
    }
    const double realMs = static_cast<double>(clock_.monotonicMs()) / options_.speed;
    std::this_thread::sleep_until(realStart_ + std::chrono::duration<double, std::milli>(realMs));
}

void Simulation::log(const char* format, ...) {
    std::fprintf(stderr, "[%9.1f s] ", static_cast<double>(clock_.monotonicMs()) / 1000.0);
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
}

}  // namespace

int runSimulation(const SimOptions& options) {
    Simulation simulation(options);
    return simulation.run();
}

bool parseFaultName(const std::string& name, FaultCode& fault) {
    for (FaultCode candidate : kInjectableFaults) {
        if (name == lowerCase(faultCodeName(candidate))) {
            fault = candidate;
            return true;
        }
    }
    return false;
}

std::string faultOptionNames() {
    std::string names;
    for (FaultCode candidate : kInjectableFaults) {
        names += "  " + lowerCase(faultCodeName(candidate)) + "\n";
    }
    return names;
}

}  // namespace wdc::sim
