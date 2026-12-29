#include "fakes/FakeHal.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

namespace wdc {
namespace {

TEST(FakeHalTest, TemperatureSensorCanReportNoReading) {
    FakeTemperatureSensor sensor;
    sensor.temperatureC = std::numeric_limits<double>::quiet_NaN();

    ITemperatureSensor& hal = sensor;

    EXPECT_TRUE(std::isnan(hal.readCelsius()));
}

TEST(FakeHalTest, OutputsRecordLastCommand) {
    FakeHeater heater;
    FakePump pump;
    FakeDoorLock doorLock;

    IHeater& heaterHal = heater;
    IPump& pumpHal = pump;
    IDoorLock& doorLockHal = doorLock;
    heaterHal.setOn(true);
    pumpHal.setOn(true);
    doorLockHal.lock();

    EXPECT_TRUE(heater.on);
    EXPECT_TRUE(pump.on);
    EXPECT_TRUE(doorLock.locked);

    doorLockHal.unlock();

    EXPECT_FALSE(doorLock.locked);
}

TEST(FakeHalTest, ClockAdvancesOnlyWhenTold) {
    FakeClock clock;
    IClock& hal = clock;

    EXPECT_EQ(hal.monotonicMs(), 0u);
    EXPECT_EQ(hal.epochSeconds(), 0);

    clock.advanceMs(100);

    EXPECT_EQ(hal.monotonicMs(), 100u);
}

}  // namespace
}  // namespace wdc
