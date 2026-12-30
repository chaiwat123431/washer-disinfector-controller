#include "DemoProgram.h"
#include "SensorOffsets.h"
#include "ThermalModel.h"
#include "fakes/FakeHal.h"

#include "core/CycleController.h"

#include <gtest/gtest.h>

namespace wdc {
namespace {

using sim::demoConfig;
using sim::kDemoTimeScale;

constexpr int kKnobCentre = 2048;

void expectSameLimits(const PhaseConfig& demo, const PhaseConfig& standard) {
    EXPECT_EQ(demo.minTempC, standard.minTempC);
    EXPECT_EQ(demo.maxTempC, standard.maxTempC);
    EXPECT_EQ(demo.heaterControlled, standard.heaterControlled);
    EXPECT_EQ(demo.heaterSetpointC, standard.heaterSetpointC);
    EXPECT_EQ(demo.pumpOn, standard.pumpOn);
    EXPECT_EQ(demo.holdTimeMs * kDemoTimeScale, standard.holdTimeMs);
    EXPECT_EQ(demo.maxTimeToReachMs * kDemoTimeScale, standard.maxTimeToReachMs);
}

TEST(DemoProgramTest, OnlyTimesAndA0TargetDifferFromStandard) {
    const CycleConfig demo = demoConfig();
    const CycleConfig standard;

    expectSameLimits(demo.preWash, standard.preWash);
    expectSameLimits(demo.wash, standard.wash);
    expectSameLimits(demo.rinse, standard.rinse);
    expectSameLimits(demo.thermalDisinfection, standard.thermalDisinfection);
    expectSameLimits(demo.drying, standard.drying);

    EXPECT_EQ(demo.heaterHysteresisC, standard.heaterHysteresisC);
    EXPECT_EQ(demo.a0MinTemperatureC, standard.a0MinTemperatureC);
    EXPECT_EQ(demo.maxUpdateIntervalMs, standard.maxUpdateIntervalMs);
    EXPECT_EQ(demo.maxA0SampleGapMs, standard.maxA0SampleGapMs);
    EXPECT_EQ(demo.doorUnlockBelowC, standard.doorUnlockBelowC);
    EXPECT_EQ(demo.sensors.minPlausibleC, standard.sensors.minPlausibleC);
    EXPECT_EQ(demo.sensors.maxPlausibleC, standard.sensors.maxPlausibleC);
    EXPECT_EQ(demo.sensors.maxDifferenceC, standard.sensors.maxDifferenceC);

    EXPECT_DOUBLE_EQ(demo.a0Target, 300.0);
    EXPECT_STREQ(demo.programName, "Demo");
}

// The same wiring as the firmware: thermal model, knobs and controller.
class DemoMachine {
public:
    void step(std::uint64_t ms) {
        clock_.advanceMs(ms);
        model_.step(static_cast<double>(ms * kDemoTimeScale) / 1000.0, heater_.on);
        offsets_.update(knobA, knobB, clock_.nowMs);
        sensorA_.temperatureC = model_.temperatureC() + offsets_.offsetAC();
        sensorB_.temperatureC = model_.temperatureC() + offsets_.offsetBC();
        controller.update();
    }

    void start() {
        step(100);
        startButton_.pressed = true;
        step(100);
        startButton_.pressed = false;
    }

    void runTo(State state, std::uint64_t stepMs = 100) {
        for (int i = 0; i < 5'000 && controller.state() != state; ++i) {
            step(stepMs);
        }
        ASSERT_EQ(controller.state(), state);
    }

    int knobA = kKnobCentre;
    int knobB = kKnobCentre;

private:
    sim::ThermalModel model_{20.0};
    firmware::SensorOffsets offsets_;
    FakeTemperatureSensor sensorA_;
    FakeTemperatureSensor sensorB_;
    FakeWaterLevelSensor water_;
    FakeDoorSensor door_;
    FakeDoorLock doorLock_;
    FakeHeater heater_;
    FakePump pump_;
    FakeButton startButton_;
    FakeButton emergencyStop_;
    FakeClock clock_;

public:
    CycleController controller{demoConfig(),
                               CycleHal{sensorA_, sensorB_, water_, door_, doorLock_, heater_,
                                        pump_, startButton_, emergencyStop_, clock_}};
};

// A slow Wokwi simulation can stretch the update interval.
class DemoCycleTest : public testing::TestWithParam<std::uint64_t> {};

TEST_P(DemoCycleTest, PassesAndUnlocksTheDoor) {
    DemoMachine machine;
    machine.start();
    machine.runTo(State::Complete, GetParam());

    const CycleRecord& record = machine.controller.lastRecord();
    EXPECT_EQ(record.result, CycleResult::Pass);
    EXPECT_GE(record.a0, 300.0);
    EXPECT_GE(record.durationMs, 90'000u);
    EXPECT_LE(record.durationMs, 130'000u);
    machine.runTo(State::Idle, GetParam());
}

INSTANTIATE_TEST_SUITE_P(UpdateIntervals, DemoCycleTest, testing::Values(100u, 130u, 250u));

class DemoKnobTest : public testing::TestWithParam<State> {};

TEST_P(DemoKnobTest, OneKnobTurnedIsDisagreement) {
    DemoMachine machine;
    machine.start();
    machine.runTo(GetParam());
    machine.knobA = firmware::kKnobMax;
    machine.runTo(State::SafeState);
    EXPECT_EQ(machine.controller.faultCode(), FaultCode::SensorDisagreement);
}

TEST_P(DemoKnobTest, BothKnobsTurnedIsOutOfRange) {
    DemoMachine machine;
    machine.start();
    machine.runTo(GetParam());
    machine.knobA = firmware::kKnobMax;
    for (int i = 0; i < 20; ++i) {
        machine.step(100);
    }
    machine.knobB = firmware::kKnobMax;
    machine.runTo(State::SafeState);
    EXPECT_EQ(machine.controller.faultCode(), FaultCode::TempOutOfRange);
}

INSTANTIATE_TEST_SUITE_P(Phases, DemoKnobTest,
                         testing::Values(State::PreWash, State::Wash,
                                         State::ThermalDisinfection));

}  // namespace
}  // namespace wdc
