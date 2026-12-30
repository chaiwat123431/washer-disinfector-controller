#include "StatusDisplay.h"

#include "Pins.h"

#include <Wire.h>

#include <cstdio>
#include <cstring>

namespace wdc::firmware {

namespace {

constexpr std::uint8_t kLcdAddress = 0x27;
// Limits how long a broken I2C bus can hold up one character.
constexpr std::uint16_t kI2cTimeoutMs = 10;

const char* statusText(const CycleController& controller) {
    if (const char* fault = faultCodeName(controller.faultCode())) {
        return fault;
    }
    if (controller.state() == State::Complete) {
        return "PASS (demo only)";
    }
    return "DEMO, not real use";
}

}  // namespace

StatusDisplay::StatusDisplay() : lcd_(kLcdAddress, kColumns, kRows) {
    std::memset(wanted_, ' ', sizeof wanted_);
    std::memset(shown_, ' ', sizeof shown_);
}

void StatusDisplay::begin() {
    Wire.begin(pins::kLcdSda, pins::kLcdScl);
    Wire.setTimeOut(kI2cTimeoutMs);
    lcd_.init();
    lcd_.backlight();
}

void StatusDisplay::show(const CycleController& controller, double a0Target) {
    char text[40];
    setRow(0, stateName(controller.state()));
    std::snprintf(text, sizeof text, "T %.1f / %.1f C", controller.lowestTemperatureC(),
                  controller.highestTemperatureC());
    setRow(1, text);
    std::snprintf(text, sizeof text, "A0 %.0f / %.0f", controller.a0(), a0Target);
    setRow(2, text);
    setRow(3, statusText(controller));
}

void StatusDisplay::writeNext() {
    for (int i = 0; i < kCells; ++i) {
        const int cell = (nextCell_ + i) % kCells;
        if (wanted_[cell] == shown_[cell]) {
            continue;
        }
        lcd_.setCursor(static_cast<std::uint8_t>(cell % kColumns),
                       static_cast<std::uint8_t>(cell / kColumns));
        lcd_.write(static_cast<std::uint8_t>(wanted_[cell]));
        shown_[cell] = wanted_[cell];
        nextCell_ = (cell + 1) % kCells;
        return;
    }
}

void StatusDisplay::setRow(int row, const char* text) {
    const std::size_t length = strnlen(text, kColumns);
    char* target = wanted_ + row * kColumns;
    std::memset(target, ' ', kColumns);
    std::memcpy(target, text, length);
}

}  // namespace wdc::firmware
