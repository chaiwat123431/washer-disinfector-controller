#include "core/CycleController.h"

#include "fakes/FakeHal.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace wdc {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr std::uint64_t kUpdatePeriodMs = 100;

// A temperature inside each phase range, so the cycle can run without a
// thermal model.
double typicalTemperatureC(State state) {
    switch (state) {
    case State::PreWash:
        return 30.0;
    case State::Wash:
        return 55.0;
    case State::Rinse:
        return 40.0;
    case State::ThermalDisinfection:
        return 92.0;
    case State::Drying:
        return 80.0;
    case State::Idle:
    case State::DoorLocked:
    case State::Complete:
    case State::SafeState:
        return 20.0;
    }
    return 20.0;
}

class CycleControllerTest : public ::testing::Test {
protected:
    void SetUp() override {
        setTemperature(20.0);
        createController();
        step();
    }

    void createController() {
        controller.emplace(config, CycleHal{temperatureA, temperatureB, waterLevel, door,
                                            doorLock, heater, pump, startButton,
                                            emergencyStop, clock});
    }

    void setTemperature(double temperatureC) {
        temperatureA.temperatureC = temperatureC;
        temperatureB.temperatureC = temperatureC;
    }

    void step(std::uint64_t elapsedMs = kUpdatePeriodMs) {
        clock.advanceMs(elapsedMs);
        controller->update();
    }

    void runFor(std::uint64_t durationMs) {
        for (std::uint64_t i = 0; i < durationMs / kUpdatePeriodMs; ++i) {
            step();
        }
    }

    void pressStart() {
        startButton.pressed = true;
        step();
        startButton.pressed = false;
    }

    // Returns right after the update that entered the target state.
    void advanceTo(State target) {
        if (controller->state() == State::Idle && target != State::Idle) {
            pressStart();
        }
        for (int i = 0; i < 20'000 && controller->state() != target; ++i) {
            setTemperature(typicalTemperatureC(controller->state()));
            step();
        }
        ASSERT_EQ(controller->state(), target);
    }

    void expectOutputs(bool heaterOn, bool pumpOn, bool doorLocked) {
        EXPECT_EQ(heater.on, heaterOn);
        EXPECT_EQ(pump.on, pumpOn);
        EXPECT_EQ(doorLock.locked, doorLocked);
    }

    void expectSafeState(FaultCode code) {
        EXPECT_EQ(controller->state(), State::SafeState);
        EXPECT_EQ(controller->faultCode(), code);
        expectOutputs(false, false, true);
    }

    const PhaseConfig& phaseConfig(State state) const {
        switch (state) {
        case State::PreWash:
            return config.preWash;
        case State::Wash:
            return config.wash;
        case State::Rinse:
            return config.rinse;
        case State::ThermalDisinfection:
            return config.thermalDisinfection;
        default:
            return config.drying;
        }
    }

    void pressAcknowledge() {
        startButton.pressed = true;
        step();
        startButton.pressed = false;
        step();
    }

    FakeTemperatureSensor temperatureA;
    FakeTemperatureSensor temperatureB;
    FakeWaterLevelSensor waterLevel;
    FakeDoorSensor door;
    FakeDoorLock doorLock;
    FakeHeater heater;
    FakePump pump;
    FakeButton startButton;
    FakeButton emergencyStop;
    FakeClock clock;
    CycleConfig config;
    std::optional<CycleController> controller;
};

// Normal transitions

TEST_F(CycleControllerTest, AcceptedStartLocksDoor) {
    pressStart();

    EXPECT_EQ(controller->state(), State::DoorLocked);
    EXPECT_TRUE(doorLock.locked);
}

TEST_F(CycleControllerTest, DoorLockedMovesToPreWashOnNextUpdate) {
    pressStart();

    step();

    EXPECT_EQ(controller->state(), State::PreWash);
}

TEST_F(CycleControllerTest, PreWashMovesToWashAfterHoldTime) {
    advanceTo(State::PreWash);
    setTemperature(30.0);

    runFor(120'000);
    EXPECT_EQ(controller->state(), State::PreWash);

    step();
    EXPECT_EQ(controller->state(), State::Wash);
}

TEST_F(CycleControllerTest, WashHoldTimeStartsWhenRangeIsReached) {
    advanceTo(State::Wash);
    setTemperature(45.0);
    runFor(300'000);
    EXPECT_EQ(controller->state(), State::Wash);

    setTemperature(55.0);
    step();
    runFor(299'900);
    EXPECT_EQ(controller->state(), State::Wash);

    step();
    EXPECT_EQ(controller->state(), State::Rinse);
}

TEST_F(CycleControllerTest, RinseMovesToThermalDisinfectionAfterHoldTime) {
    advanceTo(State::Rinse);
    setTemperature(40.0);

    runFor(60'000);
    EXPECT_EQ(controller->state(), State::Rinse);

    step();
    EXPECT_EQ(controller->state(), State::ThermalDisinfection);
}

TEST_F(CycleControllerTest, ThermalDisinfectionMovesToDryingAfterHoldTimeAndA0) {
    advanceTo(State::ThermalDisinfection);
    setTemperature(92.0);

    runFor(300'000);
    EXPECT_EQ(controller->state(), State::ThermalDisinfection);
    EXPECT_GE(controller->a0(), config.a0Target);

    step();
    EXPECT_EQ(controller->state(), State::Drying);
}

TEST_F(CycleControllerTest, DryingMovesToCompleteAfterHoldTime) {
    advanceTo(State::Drying);
    setTemperature(80.0);

    runFor(120'000);
    EXPECT_EQ(controller->state(), State::Drying);

    step();
    EXPECT_EQ(controller->state(), State::Complete);
}

TEST_F(CycleControllerTest, CompleteKeepsDoorLockedUntilChamberIsCool) {
    advanceTo(State::Complete);
    setTemperature(80.0);
    step();
    EXPECT_EQ(controller->state(), State::Complete);
    expectOutputs(false, false, true);

    setTemperature(50.0);
    step();
    EXPECT_EQ(controller->state(), State::Complete);
    EXPECT_TRUE(doorLock.locked);

    setTemperature(49.9);
    step();
    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_FALSE(doorLock.locked);
}

// Refused starts

TEST_F(CycleControllerTest, StartRefusedWhenDoorOpen) {
    door.closed = false;

    pressStart();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, StartRefusedWhenEmergencyStopPressed) {
    emergencyStop.pressed = true;

    pressStart();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, StartRefusedWhenOneSensorInvalid) {
    temperatureA.temperatureC = kNaN;

    pressStart();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, StartRefusedWhenSensorsDisagree) {
    temperatureA.temperatureC = 20.0;
    temperatureB.temperatureC = 25.0;

    pressStart();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, StartRefusedWhenChamberAbovePreWashRange) {
    setTemperature(48.0);

    pressStart();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, StartRefusedWhenChamberBelowPreWashRange) {
    setTemperature(4.0);

    pressStart();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, ButtonHeldAtPowerUpDoesNotStart) {
    startButton.pressed = true;
    createController();

    step();
    step();
    EXPECT_EQ(controller->state(), State::Idle);

    startButton.pressed = false;
    step();
    pressStart();
    EXPECT_EQ(controller->state(), State::DoorLocked);
}

TEST_F(CycleControllerTest, HeldButtonDoesNotStartWhenConditionsBecomeTrue) {
    door.closed = false;
    startButton.pressed = true;
    step();
    EXPECT_EQ(controller->state(), State::Idle);

    door.closed = true;
    step();

    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, RefusedStartIsNotRemembered) {
    door.closed = false;
    pressStart();

    door.closed = true;
    step();

    EXPECT_EQ(controller->state(), State::Idle);
}

// Outputs

TEST_F(CycleControllerTest, OutputsInEachState) {
    expectOutputs(false, false, false);

    pressStart();
    EXPECT_EQ(controller->state(), State::DoorLocked);
    expectOutputs(false, false, true);

    advanceTo(State::PreWash);
    setTemperature(30.0);
    step();
    expectOutputs(false, true, true);

    advanceTo(State::Wash);
    setTemperature(53.0);
    step();
    expectOutputs(true, true, true);

    advanceTo(State::Rinse);
    setTemperature(40.0);
    step();
    expectOutputs(false, true, true);

    advanceTo(State::ThermalDisinfection);
    setTemperature(85.0);
    step();
    expectOutputs(true, true, true);

    advanceTo(State::Drying);
    setTemperature(80.0);
    step();
    expectOutputs(false, false, true);

    advanceTo(State::Complete);
    expectOutputs(false, false, true);
}

TEST_F(CycleControllerTest, HeaterUsesHysteresisBelowSetpoint) {
    advanceTo(State::Wash);

    setTemperature(53.9);
    step();
    EXPECT_TRUE(heater.on);

    setTemperature(54.5);
    step();
    EXPECT_TRUE(heater.on);

    setTemperature(55.0);
    step();
    EXPECT_FALSE(heater.on);

    setTemperature(54.5);
    step();
    EXPECT_FALSE(heater.on);

    setTemperature(53.99);
    step();
    EXPECT_TRUE(heater.on);
}

TEST_F(CycleControllerTest, HeaterUsesLowestReading) {
    advanceTo(State::Wash);
    temperatureA.temperatureC = 53.5;
    temperatureB.temperatureC = 55.0;

    step();

    EXPECT_TRUE(heater.on);
}

// Door rule outside a cycle

TEST_F(CycleControllerTest, IdleAfterPowerUpKeepsDoorLockedWhileHot) {
    setTemperature(70.0);
    createController();
    step();
    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_TRUE(doorLock.locked);

    setTemperature(50.0);
    step();
    EXPECT_TRUE(doorLock.locked);

    setTemperature(49.9);
    step();
    EXPECT_FALSE(doorLock.locked);
}

TEST_F(CycleControllerTest, IdleUsesTheOnlyValidReadingForDoor) {
    temperatureA.temperatureC = kNaN;
    temperatureB.temperatureC = 60.0;
    step();
    EXPECT_TRUE(doorLock.locked);

    temperatureB.temperatureC = 30.0;
    step();
    EXPECT_FALSE(doorLock.locked);
}

TEST_F(CycleControllerTest, IdleKeepsDoorLockedWithoutValidReading) {
    setTemperature(kNaN);

    step();

    EXPECT_TRUE(doorLock.locked);
}

// A0

TEST_F(CycleControllerTest, StallAddsNoA0) {
    advanceTo(State::ThermalDisinfection);
    setTemperature(90.0);
    step();
    const double a0Before = controller->a0();

    step(1'001);

    expectSafeState(FaultCode::ControlLoopStall);
    EXPECT_DOUBLE_EQ(controller->a0(), a0Before);
}

TEST_F(CycleControllerTest, IntervalOfExactlyOneSecondAddsA0) {
    advanceTo(State::ThermalDisinfection);
    setTemperature(90.0);
    step();
    const double a0Before = controller->a0();

    step(1'000);

    EXPECT_NEAR(controller->a0(), a0Before + 10.0, 1e-9);
}

TEST_F(CycleControllerTest, A0IsCountedOnlyInThermalDisinfection) {
    advanceTo(State::Drying);
    const double a0AtDrying = controller->a0();

    setTemperature(92.0);
    runFor(10'000);

    EXPECT_DOUBLE_EQ(controller->a0(), a0AtDrying);
}

// Full cycle

TEST_F(CycleControllerTest, FullCycleFromStartToIdle) {
    const std::uint64_t startMs = clock.nowMs;
    pressStart();

    std::vector<std::pair<State, std::uint64_t>> entries{{State::DoorLocked, 0}};
    for (int i = 0; i < 20'000 && controller->state() != State::Idle; ++i) {
        const State before = controller->state();
        setTemperature(typicalTemperatureC(before));
        step();
        if (controller->state() != before) {
            entries.emplace_back(controller->state(), clock.nowMs - startMs - kUpdatePeriodMs);
        }
    }

    // Each phase lasts its hold time plus one update to see the range.
    const std::vector<std::pair<State, std::uint64_t>> expected{
        {State::DoorLocked, 0},
        {State::PreWash, 100},
        {State::Wash, 120'200},
        {State::Rinse, 420'300},
        {State::ThermalDisinfection, 480'400},
        {State::Drying, 780'500},
        {State::Complete, 900'600},
        {State::Idle, 900'700},
    };
    EXPECT_EQ(entries, expected);
    EXPECT_GE(controller->a0(), config.a0Target);
    expectOutputs(false, false, false);
}

// Safe state

class CycleControllerRunningStateTest : public CycleControllerTest,
                                        public ::testing::WithParamInterface<State> {};

INSTANTIATE_TEST_SUITE_P(RunningStates, CycleControllerRunningStateTest,
                         ::testing::Values(State::DoorLocked, State::PreWash, State::Wash,
                                           State::Rinse, State::ThermalDisinfection,
                                           State::Drying));

TEST_P(CycleControllerRunningStateTest, EmergencyStopEntersSafeState) {
    advanceTo(GetParam());
    emergencyStop.pressed = true;

    step();

    expectSafeState(FaultCode::EmergencyStop);
}

TEST_P(CycleControllerRunningStateTest, DoorOpenedEntersSafeState) {
    advanceTo(GetParam());
    door.closed = false;

    step();

    expectSafeState(FaultCode::DoorOpened);
}

TEST_F(CycleControllerTest, NoFaultInIdle) {
    emergencyStop.pressed = true;
    door.closed = false;

    step();

    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, NoFaultInComplete) {
    advanceTo(State::Complete);
    emergencyStop.pressed = true;
    door.closed = false;
    setTemperature(80.0);

    step();

    EXPECT_EQ(controller->state(), State::Complete);
    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, EmergencyStopHasPriorityOverDoorOpened) {
    advanceTo(State::Wash);
    emergencyStop.pressed = true;
    door.closed = false;

    step();

    expectSafeState(FaultCode::EmergencyStop);
}

TEST_F(CycleControllerTest, FaultSkipsPhaseLogicInSameUpdate) {
    advanceTo(State::Wash);
    setTemperature(55.0);
    runFor(300'000);
    ASSERT_EQ(controller->state(), State::Wash);

    // Without the fault, this update would move to Rinse.
    emergencyStop.pressed = true;
    step();

    expectSafeState(FaultCode::EmergencyStop);
}

TEST_F(CycleControllerTest, FirstFaultIsNeverOverwritten) {
    advanceTo(State::Wash);
    door.closed = false;
    step();
    ASSERT_EQ(controller->faultCode(), FaultCode::DoorOpened);

    emergencyStop.pressed = true;
    step();

    expectSafeState(FaultCode::DoorOpened);
}

TEST_F(CycleControllerTest, SafeStateKeepsDoorLockedWhenCoolButNotAcknowledged) {
    pressStart();
    door.closed = false;
    step();
    door.closed = true;

    runFor(10'000);

    expectSafeState(FaultCode::DoorOpened);
}

TEST_F(CycleControllerTest, AcknowledgeWhileHotIsRememberedUntilCool) {
    advanceTo(State::ThermalDisinfection);
    setTemperature(92.0);
    emergencyStop.pressed = true;
    step();
    emergencyStop.pressed = false;

    pressAcknowledge();
    EXPECT_EQ(controller->state(), State::SafeState);
    EXPECT_TRUE(doorLock.locked);

    setTemperature(50.0);
    step();
    EXPECT_EQ(controller->state(), State::SafeState);
    EXPECT_TRUE(doorLock.locked);

    setTemperature(49.9);
    step();
    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_FALSE(doorLock.locked);
}

TEST_F(CycleControllerTest, SafeStateWaitsForEmergencyStopRelease) {
    pressStart();
    emergencyStop.pressed = true;
    step();

    pressAcknowledge();
    EXPECT_EQ(controller->state(), State::SafeState);
    EXPECT_TRUE(doorLock.locked);

    emergencyStop.pressed = false;
    step();
    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_FALSE(doorLock.locked);
}

TEST_F(CycleControllerTest, PressHeldSinceBeforeFaultIsNotAcknowledge) {
    advanceTo(State::Wash);
    startButton.pressed = true;
    step();
    door.closed = false;
    step();
    door.closed = true;
    setTemperature(20.0);
    runFor(1'000);
    EXPECT_EQ(controller->state(), State::SafeState);

    startButton.pressed = false;
    step();
    EXPECT_EQ(controller->state(), State::SafeState);

    pressAcknowledge();
    EXPECT_EQ(controller->state(), State::Idle);
}

TEST_F(CycleControllerTest, PressInTheFaultUpdateIsNotAcknowledge) {
    advanceTo(State::Wash);
    door.closed = false;
    startButton.pressed = true;
    step();
    startButton.pressed = false;
    door.closed = true;
    setTemperature(20.0);

    runFor(1'000);

    EXPECT_EQ(controller->state(), State::SafeState);
}

TEST_F(CycleControllerTest, AcknowledgeNeverStartsACycle) {
    pressStart();
    door.closed = false;
    step();
    door.closed = true;

    startButton.pressed = true;
    step();
    EXPECT_EQ(controller->state(), State::Idle);
    step();
    EXPECT_EQ(controller->state(), State::Idle);

    startButton.pressed = false;
    step();
    pressStart();
    EXPECT_EQ(controller->state(), State::DoorLocked);
}

TEST_F(CycleControllerTest, NewCycleCompletesAfterAFault) {
    advanceTo(State::Rinse);
    emergencyStop.pressed = true;
    step();
    emergencyStop.pressed = false;
    setTemperature(20.0);
    pressAcknowledge();
    ASSERT_EQ(controller->state(), State::Idle);

    advanceTo(State::Complete);

    EXPECT_EQ(controller->faultCode(), FaultCode::None);
    EXPECT_GE(controller->a0(), config.a0Target);
}

TEST_F(CycleControllerTest, SecondFaultNeedsItsOwnAcknowledge) {
    pressStart();
    door.closed = false;
    step();
    door.closed = true;
    pressAcknowledge();
    ASSERT_EQ(controller->state(), State::Idle);

    pressStart();
    door.closed = false;
    step();
    door.closed = true;
    runFor(1'000);

    expectSafeState(FaultCode::DoorOpened);
}

// Fault detection

TEST_P(CycleControllerRunningStateTest, InvalidSensorEntersSafeState) {
    advanceTo(GetParam());
    temperatureA.temperatureC = kNaN;

    step();

    expectSafeState(FaultCode::SensorInvalid);
}

TEST_P(CycleControllerRunningStateTest, SensorDisagreementEntersSafeState) {
    advanceTo(GetParam());
    temperatureB.temperatureC = temperatureA.temperatureC + 2.01;

    step();

    expectSafeState(FaultCode::SensorDisagreement);
}

class CycleControllerPhaseTest : public CycleControllerTest,
                                 public ::testing::WithParamInterface<State> {};

INSTANTIATE_TEST_SUITE_P(Phases, CycleControllerPhaseTest,
                         ::testing::Values(State::PreWash, State::Wash, State::Rinse,
                                           State::ThermalDisinfection, State::Drying));

TEST_P(CycleControllerPhaseTest, TemperatureAboveMaximumEntersSafeState) {
    advanceTo(GetParam());
    setTemperature(phaseConfig(GetParam()).maxTempC + 0.01);

    step();

    expectSafeState(FaultCode::TempOutOfRange);
}

TEST_P(CycleControllerPhaseTest, TemperatureAtMaximumIsNoFault) {
    advanceTo(GetParam());
    setTemperature(phaseConfig(GetParam()).maxTempC);

    step();

    EXPECT_EQ(controller->faultCode(), FaultCode::None);
    EXPECT_EQ(controller->state(), GetParam());
}

class CycleControllerWaterPhaseTest : public CycleControllerTest,
                                      public ::testing::WithParamInterface<State> {};

INSTANTIATE_TEST_SUITE_P(PhasesWithPump, CycleControllerWaterPhaseTest,
                         ::testing::Values(State::PreWash, State::Wash, State::Rinse,
                                           State::ThermalDisinfection));

TEST_P(CycleControllerWaterPhaseTest, LowWaterLevelEntersSafeState) {
    advanceTo(GetParam());
    waterLevel.levelOk = false;

    step();

    expectSafeState(FaultCode::LowWaterLevel);
}

// A temperature below each phase range that is not a fault before the range
// has been reached.
double belowRangeC(State state) {
    switch (state) {
    case State::Wash:
        return 45.0;
    case State::ThermalDisinfection:
        return 85.0;
    default:
        return 4.0;
    }
}

TEST_P(CycleControllerWaterPhaseTest, HeaterTimeoutAfterMaxTimeToReach) {
    advanceTo(GetParam());
    setTemperature(belowRangeC(GetParam()));

    runFor(phaseConfig(GetParam()).maxTimeToReachMs);
    EXPECT_EQ(controller->state(), GetParam());
    EXPECT_EQ(controller->faultCode(), FaultCode::None);

    step();
    expectSafeState(FaultCode::HeaterTimeout);
}

TEST_F(CycleControllerTest, TemperatureBelowMinimumAfterRangeReachedIsFault) {
    advanceTo(State::Wash);
    setTemperature(55.0);
    step();

    setTemperature(50.0);
    step();
    EXPECT_EQ(controller->faultCode(), FaultCode::None);

    setTemperature(49.99);
    step();
    expectSafeState(FaultCode::TempOutOfRange);
}

TEST_F(CycleControllerTest, SensorDifferenceAtLimitIsNoFault) {
    advanceTo(State::Wash);
    temperatureA.temperatureC = 54.0;
    temperatureB.temperatureC = 56.0;

    step();

    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, PlausibleRangeLimitIsNoFault) {
    advanceTo(State::Drying);
    setTemperature(-10.0);
    step();
    EXPECT_EQ(controller->faultCode(), FaultCode::None);

    temperatureA.temperatureC = -10.1;
    step();
    expectSafeState(FaultCode::SensorInvalid);
}

TEST_F(CycleControllerTest, NoTemperatureFaultInDoorLocked) {
    pressStart();
    setTemperature(96.0);

    step();

    EXPECT_EQ(controller->faultCode(), FaultCode::None);
    EXPECT_EQ(controller->state(), State::PreWash);
}

TEST_F(CycleControllerTest, NoLowWaterFaultInDoorLockedOrDrying) {
    pressStart();
    waterLevel.levelOk = false;
    step();
    EXPECT_EQ(controller->faultCode(), FaultCode::None);

    waterLevel.levelOk = true;
    advanceTo(State::Drying);
    waterLevel.levelOk = false;
    runFor(10'000);
    EXPECT_EQ(controller->state(), State::Drying);
    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, NoSensorOrWaterFaultInIdle) {
    temperatureA.temperatureC = kNaN;
    waterLevel.levelOk = false;
    step();
    EXPECT_EQ(controller->state(), State::Idle);

    temperatureA.temperatureC = 20.0;
    temperatureB.temperatureC = 30.0;
    step();
    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, NoSensorOrTemperatureFaultInComplete) {
    advanceTo(State::Complete);
    setTemperature(120.0);
    waterLevel.levelOk = false;
    step();
    EXPECT_EQ(controller->state(), State::Complete);

    temperatureA.temperatureC = kNaN;
    step();
    EXPECT_EQ(controller->state(), State::Complete);
    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, A0NotReachedWithShortHoldTime) {
    config.thermalDisinfection.holdTimeMs = 10'000;
    createController();
    step();
    advanceTo(State::ThermalDisinfection);
    setTemperature(92.0);

    runFor(10'000);
    EXPECT_EQ(controller->state(), State::ThermalDisinfection);

    step();
    expectSafeState(FaultCode::A0NotReached);
    EXPECT_LT(controller->a0(), config.a0Target);
}

TEST_F(CycleControllerTest, StallOverTheEndOfHoldTimeIsStallNotA0NotReached) {
    advanceTo(State::ThermalDisinfection);
    setTemperature(92.0);
    step();
    const double a0Before = controller->a0();

    step(300'000);

    expectSafeState(FaultCode::ControlLoopStall);
    EXPECT_DOUBLE_EQ(controller->a0(), a0Before);
}

// Neighbouring faults in the priority list

TEST_F(CycleControllerTest, DoorOpenedHasPriorityOverControlLoopStall) {
    advanceTo(State::Wash);
    door.closed = false;

    step(1'001);

    expectSafeState(FaultCode::DoorOpened);
}

TEST_F(CycleControllerTest, ControlLoopStallHasPriorityOverSensorInvalid) {
    advanceTo(State::Wash);
    temperatureA.temperatureC = kNaN;

    step(1'001);

    expectSafeState(FaultCode::ControlLoopStall);
}

TEST_F(CycleControllerTest, SensorDisagreementHasPriorityOverTemperatureOutOfRange) {
    advanceTo(State::Wash);
    temperatureA.temperatureC = 58.0;
    temperatureB.temperatureC = 61.0;

    step();

    expectSafeState(FaultCode::SensorDisagreement);
}

TEST_F(CycleControllerTest, TemperatureOutOfRangeHasPriorityOverLowWater) {
    advanceTo(State::Wash);
    setTemperature(61.0);
    waterLevel.levelOk = false;

    step();

    expectSafeState(FaultCode::TempOutOfRange);
}

TEST_F(CycleControllerTest, LowWaterHasPriorityOverHeaterTimeout) {
    advanceTo(State::Wash);
    setTemperature(45.0);
    runFor(config.wash.maxTimeToReachMs);
    waterLevel.levelOk = false;

    step();

    expectSafeState(FaultCode::LowWaterLevel);
}

// Control loop stall

TEST_P(CycleControllerRunningStateTest, ControlLoopStallEntersSafeState) {
    advanceTo(GetParam());

    step(1'001);

    expectSafeState(FaultCode::ControlLoopStall);
}

TEST_P(CycleControllerRunningStateTest, UpdateIntervalOfExactlyOneSecondIsNoFault) {
    advanceTo(GetParam());

    step(1'000);

    EXPECT_EQ(controller->faultCode(), FaultCode::None);
    EXPECT_NE(controller->state(), State::SafeState);
}

TEST_F(CycleControllerTest, NoStallFaultOutsideARunningCycle) {
    step(5'000);
    EXPECT_EQ(controller->state(), State::Idle);

    advanceTo(State::Complete);
    setTemperature(80.0);
    step(5'000);
    EXPECT_EQ(controller->state(), State::Complete);
    EXPECT_EQ(controller->faultCode(), FaultCode::None);
}

TEST_F(CycleControllerTest, StallInSafeStateKeepsFirstFault) {
    advanceTo(State::Wash);
    door.closed = false;
    step();

    step(5'000);

    expectSafeState(FaultCode::DoorOpened);
}

// Cycle record

TEST_F(CycleControllerTest, NoRecordWhileACycleRuns) {
    advanceTo(State::Drying);

    EXPECT_EQ(controller->recordCount(), 0u);
}

TEST_F(CycleControllerTest, PassRecordAfterFullCycle) {
    clock.wallClockSeconds = 1767225600;
    advanceTo(State::Complete);
    const CycleRecord& record = controller->lastRecord();

    EXPECT_EQ(controller->recordCount(), 1u);
    EXPECT_EQ(record.result, CycleResult::Pass);
    EXPECT_EQ(record.faultCode, FaultCode::None);
    EXPECT_STREQ(record.cycleId, "WD-SIM-01-1767225600-1");
    EXPECT_STREQ(record.machineId, "WD-SIM-01");
    EXPECT_STREQ(record.programName, "Standard");
    EXPECT_EQ(record.startEpochS, 1767225600);
    EXPECT_EQ(record.durationMs, 900'600u);
    EXPECT_DOUBLE_EQ(record.a0, controller->a0());
    EXPECT_DOUBLE_EQ(record.minTemperatureC, 20.0);
    EXPECT_DOUBLE_EQ(record.maxTemperatureC, 92.0);

    const std::uint64_t expected[kRecordPhaseCount][2] = {
        {0, 100},           {100, 120'200},     {120'200, 420'300},
        {420'300, 480'400}, {480'400, 780'500}, {780'500, 900'600},
    };
    for (std::size_t i = 0; i < kRecordPhaseCount; ++i) {
        EXPECT_TRUE(record.phases[i].entered) << i;
        EXPECT_EQ(record.phases[i].startMs, expected[i][0]) << i;
        EXPECT_EQ(record.phases[i].endMs, expected[i][1]) << i;
    }
}

TEST_F(CycleControllerTest, FailRecordStopsAtTheFault) {
    clock.wallClockSeconds = 1767225600;
    advanceTo(State::Wash);
    setTemperature(55.5);
    step();
    clock.wallClockSeconds = 1767225700;
    door.closed = false;
    step();
    const CycleRecord& record = controller->lastRecord();

    EXPECT_EQ(controller->recordCount(), 1u);
    EXPECT_EQ(record.result, CycleResult::Fail);
    EXPECT_EQ(record.faultCode, FaultCode::DoorOpened);
    EXPECT_EQ(record.endEpochS, 1767225700);
    EXPECT_EQ(record.phases[2].endMs, record.durationMs);
    EXPECT_FALSE(record.phases[3].entered);
    EXPECT_FALSE(record.phases[4].entered);
    EXPECT_FALSE(record.phases[5].entered);
    EXPECT_DOUBLE_EQ(record.maxTemperatureC, 55.5);
}

TEST_F(CycleControllerTest, RecordIsWrittenOncePerCycle) {
    advanceTo(State::Wash);
    door.closed = false;
    step();
    door.closed = true;
    runFor(1'000);
    pressAcknowledge();
    ASSERT_EQ(controller->state(), State::Idle);
    EXPECT_EQ(controller->recordCount(), 1u);

    advanceTo(State::Complete);
    EXPECT_EQ(controller->recordCount(), 2u);
    setTemperature(20.0);
    runFor(1'000);
    EXPECT_EQ(controller->state(), State::Idle);
    EXPECT_EQ(controller->recordCount(), 2u);
}

TEST_F(CycleControllerTest, CounterInCycleIdIncrementsAndUnknownClockIsZero) {
    advanceTo(State::Complete);
    EXPECT_STREQ(controller->lastRecord().cycleId, "WD-SIM-01-0-1");
    EXPECT_EQ(controller->lastRecord().startEpochS, 0);

    setTemperature(20.0);
    step();
    advanceTo(State::Complete);
    EXPECT_STREQ(controller->lastRecord().cycleId, "WD-SIM-01-0-2");
}

TEST_F(CycleControllerTest, LastRecordStaysUntilTheNextCycleEnds) {
    advanceTo(State::Complete);
    setTemperature(20.0);
    step();

    advanceTo(State::Wash);

    EXPECT_STREQ(controller->lastRecord().cycleId, "WD-SIM-01-0-1");
    EXPECT_EQ(controller->lastRecord().result, CycleResult::Pass);
}

TEST(StateNameTest, NamesMatchTheEnum) {
    EXPECT_STREQ(stateName(State::Idle), "Idle");
    EXPECT_STREQ(stateName(State::ThermalDisinfection), "ThermalDisinfection");
    EXPECT_STREQ(stateName(State::SafeState), "SafeState");
}

}  // namespace
}  // namespace wdc
