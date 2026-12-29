#pragma once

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

// Tests set the public fields directly to drive inputs and read outputs.

struct FakeTemperatureSensor : ITemperatureSensor {
    double readCelsius() override { return temperatureC; }

    double temperatureC = 20.0;
};

struct FakeWaterLevelSensor : IWaterLevelSensor {
    bool isLevelOk() override { return levelOk; }

    bool levelOk = true;
};

struct FakeDoorSensor : IDoorSensor {
    bool isClosed() override { return closed; }

    bool closed = true;
};

struct FakeDoorLock : IDoorLock {
    void lock() override { locked = true; }
    void unlock() override { locked = false; }

    bool locked = false;
};

struct FakeHeater : IHeater {
    void setOn(bool value) override { on = value; }

    bool on = false;
};

struct FakePump : IPump {
    void setOn(bool value) override { on = value; }

    bool on = false;
};

struct FakeButton : IButton {
    bool isPressed() override { return pressed; }

    bool pressed = false;
};

struct FakeClock : IClock {
    std::uint64_t monotonicMs() override { return nowMs; }
    std::int64_t epochSeconds() override { return wallClockSeconds; }

    void advanceMs(std::uint64_t ms) { nowMs += ms; }

    std::uint64_t nowMs = 0;
    std::int64_t wallClockSeconds = 0;
};

}  // namespace wdc
