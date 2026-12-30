#include "Esp32Hal.h"

#include "Pins.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_timer.h>

#include <ctime>

namespace wdc::firmware {

namespace {

// The ESP32 clock starts at 1970. Anything before 2024 means NTP has not
// answered yet.
constexpr std::int64_t kEarliestPlausibleEpochS = 1'704'067'200;

void beginOutput(std::uint8_t pin, std::uint8_t safeLevel) {
    // Not digitalWrite(): the Arduino core rejects pins that are not set up yet.
    gpio_set_level(static_cast<gpio_num_t>(pin), safeLevel);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, safeLevel);
}

}  // namespace

std::uint64_t Esp32Clock::monotonicMs() {
    // 64 bit, unlike millis(), which wraps after 49 days.
    return static_cast<std::uint64_t>(esp_timer_get_time()) / 1000;
}

std::int64_t Esp32Clock::epochSeconds() {
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    return now >= kEarliestPlausibleEpochS ? now : 0;
}

void Esp32Heater::begin() {
    beginOutput(pins::kHeater, LOW);
}

void Esp32Heater::setOn(bool on) {
    on_ = on;
    digitalWrite(pins::kHeater, on ? HIGH : LOW);
}

bool Esp32Heater::isOn() const {
    return on_;
}

void Esp32Pump::begin() {
    beginOutput(pins::kPump, LOW);
}

void Esp32Pump::setOn(bool on) {
    digitalWrite(pins::kPump, on ? HIGH : LOW);
}

void Esp32DoorLock::begin() {
    beginOutput(pins::kDoorLock, HIGH);
}

void Esp32DoorLock::lock() {
    digitalWrite(pins::kDoorLock, HIGH);
}

void Esp32DoorLock::unlock() {
    digitalWrite(pins::kDoorLock, LOW);
}

void Esp32DoorSwitch::begin() {
    pinMode(pins::kDoorSwitch, INPUT_PULLUP);
}

bool Esp32DoorSwitch::isClosed() {
    return digitalRead(pins::kDoorSwitch) == LOW;
}

void Esp32WaterSwitch::begin() {
    pinMode(pins::kWaterSwitch, INPUT_PULLUP);
}

bool Esp32WaterSwitch::isLevelOk() {
    return digitalRead(pins::kWaterSwitch) == LOW;
}

void LatchedButton::begin() {
    pinMode(pin_, INPUT_PULLUP);
}

void LatchedButton::poll() {
    if (digitalRead(pin_) == LOW) {
        latched_ = true;
    }
}

bool LatchedButton::isPressed() {
    poll();
    const bool pressed = latched_;
    latched_ = false;
    return pressed;
}

}  // namespace wdc::firmware
