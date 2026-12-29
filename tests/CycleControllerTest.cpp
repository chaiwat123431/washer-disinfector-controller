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

TEST_F(CycleControllerTest, ThermalDisinfectionWaitsWhileA0IsBelowTarget) {
    config.a0Target = 1e9;
    createController();
    step();
    advanceTo(State::ThermalDisinfection);
    setTemperature(92.0);

    runFor(400'000);

    // A0_NOT_REACHED is added with fault detection.
    EXPECT_EQ(controller->state(), State::ThermalDisinfection);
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

TEST_F(CycleControllerTest, IntervalLongerThanOneSecondAddsNoA0) {
    advanceTo(State::ThermalDisinfection);
    setTemperature(90.0);
    step();
    const double a0Before = controller->a0();

    step(1'001);
    EXPECT_DOUBLE_EQ(controller->a0(), a0Before);

    step(100);
    EXPECT_NEAR(controller->a0(), a0Before + 1.0, 1e-9);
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

}  // namespace
}  // namespace wdc
