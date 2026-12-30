#include "SensorOffsets.h"

#include <cstdlib>

namespace wdc::firmware {

namespace {
constexpr int kCentre = (kKnobMax + 1) / 2;
constexpr int kDeadZone = 200;
// ADC noise must not count as a movement.
constexpr int kMoveThreshold = 40;
}  // namespace

double knobOffsetC(int knob) {
    const int fromCentre = knob - kCentre;
    const int beyondDeadZone = std::abs(fromCentre) - kDeadZone;
    if (beyondDeadZone <= 0) {
        return 0.0;
    }
    constexpr int kUsableRange = kKnobMax - kCentre - kDeadZone;
    const double share = static_cast<double>(beyondDeadZone) / kUsableRange;
    const double offsetC = share < 1.0 ? share * kMaxOffsetC : kMaxOffsetC;
    return fromCentre > 0 ? offsetC : -offsetC;
}

void SensorOffsets::update(int knobA, int knobB, std::uint64_t nowMs) {
    const bool moved = std::abs(knobA - knobA_) > kMoveThreshold ||
                       std::abs(knobB - knobB_) > kMoveThreshold;
    if (moved || !initialized_) {
        knobA_ = knobA;
        knobB_ = knobB;
        movedAtMs_ = nowMs;
    }
    if (!initialized_ || nowMs - movedAtMs_ >= kSettleMs) {
        offsetAC_ = knobOffsetC(knobA_);
        offsetBC_ = knobOffsetC(knobB_);
    }
    initialized_ = true;
}

double SensorOffsets::offsetAC() const {
    return offsetAC_;
}

double SensorOffsets::offsetBC() const {
    return offsetBC_;
}

}  // namespace wdc::firmware
