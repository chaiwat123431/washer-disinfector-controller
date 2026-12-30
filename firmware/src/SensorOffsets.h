#pragma once

#include <cstdint>

namespace wdc::firmware {

constexpr int kKnobMax = 4095;  // 12-bit ADC
constexpr double kMaxOffsetC = 28.0;

// Sensor error for one knob position: zero in the dead zone around the centre,
// then linear up to +/- kMaxOffsetC at the end stops.
double knobOffsetC(int knob);

// A mouse can only turn one knob at a time. New offsets are therefore applied
// to both sensors together, once neither knob has moved for the settle time.
class SensorOffsets {
public:
    static constexpr std::uint64_t kSettleMs = 3'000;

    void update(int knobA, int knobB, std::uint64_t nowMs);

    double offsetAC() const;
    double offsetBC() const;

private:
    int knobA_ = 0;
    int knobB_ = 0;
    std::uint64_t movedAtMs_ = 0;
    bool initialized_ = false;
    double offsetAC_ = 0.0;
    double offsetBC_ = 0.0;
};

}  // namespace wdc::firmware
