#pragma once

#include "ThermalModel.h"

#include "hal/IButton.h"
#include "hal/IClock.h"
#include "hal/IDoorLock.h"
#include "hal/IDoorSensor.h"
#include "hal/IHeater.h"
#include "hal/IPump.h"
#include "hal/ITemperatureSensor.h"
#include "hal/IWaterLevelSensor.h"

#include <cstdint>
#include <limits>

namespace wdc::sim {

class SimClock : public IClock {
public:
    explicit SimClock(std::int64_t startEpochS) : startEpochS_(startEpochS) {}

    std::uint64_t monotonicMs() override { return nowMs_; }
    std::int64_t epochSeconds() override {
        if (startEpochS_ <= 0) {
            return 0;
        }
        return startEpochS_ + static_cast<std::int64_t>(nowMs_ / 1000);
    }

    void advanceMs(std::uint64_t ms) { nowMs_ += ms; }

private:
    std::int64_t startEpochS_;
    std::uint64_t nowMs_ = 0;
};

class SimTemperatureSensor : public ITemperatureSensor {
public:
    explicit SimTemperatureSensor(const ThermalModel& model) : model_(model) {}

    double readCelsius() override {
        if (failed) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return model_.temperatureC() + offsetC;
    }

    bool failed = false;
    double offsetC = 0.0;

private:
    const ThermalModel& model_;
};

class SimWaterLevelSensor : public IWaterLevelSensor {
public:
    bool isLevelOk() override { return levelOk; }

    bool levelOk = true;
};

class SimDoorSensor : public IDoorSensor {
public:
    bool isClosed() override { return closed; }

    bool closed = true;
};

class SimDoorLock : public IDoorLock {
public:
    void lock() override { locked = true; }
    void unlock() override { locked = false; }

    bool locked = false;
};

class SimHeater : public IHeater {
public:
    void setOn(bool value) override { commandedOn = value; }

    // A broken heater ignores the command, as with a burnt-out element.
    bool producesHeat() const { return commandedOn && !broken; }

    bool commandedOn = false;
    bool broken = false;
};

class SimPump : public IPump {
public:
    void setOn(bool value) override { on = value; }

    bool on = false;
};

class SimButton : public IButton {
public:
    bool isPressed() override { return pressed; }

    bool pressed = false;
};

}  // namespace wdc::sim
