#pragma once

#include "SensorOffsets.h"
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

namespace wdc::firmware {

class Esp32Clock : public IClock {
public:
    std::uint64_t monotonicMs() override;
    std::int64_t epochSeconds() override;
};

class Esp32Heater : public IHeater {
public:
    // Every output class drives its safe level before the pin becomes an output.
    void begin();
    void setOn(bool on) override;
    bool isOn() const;

private:
    bool on_ = false;
};

class Esp32Pump : public IPump {
public:
    void begin();
    void setOn(bool on) override;
};

class Esp32DoorLock : public IDoorLock {
public:
    void begin();
    void lock() override;
    void unlock() override;
};

// Both switches connect to GND in their good position. A broken wire reads as
// door open or water low, which is the safe side.
class Esp32DoorSwitch : public IDoorSensor {
public:
    void begin();
    bool isClosed() override;
};

class Esp32WaterSwitch : public IWaterLevelSensor {
public:
    void begin();
    bool isLevelOk() override;
};

// A click can be shorter than the 100 ms between two updates. poll() runs on
// every loop pass and remembers it until the controller reads the button.
class LatchedButton : public IButton {
public:
    explicit LatchedButton(std::uint8_t pin) : pin_(pin) {}

    void begin();
    void poll();
    bool isPressed() override;

private:
    std::uint8_t pin_;
    bool latched_ = false;
};

// The simulated chamber plus the sensor error set with the knobs.
class ChamberSensorA : public ITemperatureSensor {
public:
    ChamberSensorA(const sim::ThermalModel& model, const SensorOffsets& offsets)
        : model_(model), offsets_(offsets) {}

    double readCelsius() override { return model_.temperatureC() + offsets_.offsetAC(); }

private:
    const sim::ThermalModel& model_;
    const SensorOffsets& offsets_;
};

class ChamberSensorB : public ITemperatureSensor {
public:
    ChamberSensorB(const sim::ThermalModel& model, const SensorOffsets& offsets)
        : model_(model), offsets_(offsets) {}

    double readCelsius() override { return model_.temperatureC() + offsets_.offsetBC(); }

private:
    const sim::ThermalModel& model_;
    const SensorOffsets& offsets_;
};

}  // namespace wdc::firmware
