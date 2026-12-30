#pragma once

#include <cstdint>

// Must match firmware/wokwi/diagram.json.
namespace wdc::firmware::pins {

constexpr std::uint8_t kHeater = 25;
constexpr std::uint8_t kPump = 26;
constexpr std::uint8_t kDoorLock = 27;

constexpr std::uint8_t kDoorSwitch = 32;
constexpr std::uint8_t kWaterSwitch = 33;
constexpr std::uint8_t kStartButton = 18;
constexpr std::uint8_t kEmergencyStop = 19;

// ADC1 pins: ADC2 cannot be used while WiFi is on.
constexpr std::uint8_t kKnobA = 34;
constexpr std::uint8_t kKnobB = 35;

constexpr std::uint8_t kLcdSda = 21;
constexpr std::uint8_t kLcdScl = 22;

}  // namespace wdc::firmware::pins
