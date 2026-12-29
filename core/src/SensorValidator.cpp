#include "core/SensorValidator.h"

#include <algorithm>
#include <cmath>

namespace wdc {

SensorValidator::SensorValidator(const SensorConfig& config)
    : config_(config) {}

SensorReadings SensorValidator::validate(double readingAC, double readingBC) const {
    const bool aValid = isPlausible(readingAC);
    const bool bValid = isPlausible(readingBC);

    SensorReadings result;
    if (aValid && bValid) {
        result.validCount = 2;
        result.lowestC = std::min(readingAC, readingBC);
        result.highestC = std::max(readingAC, readingBC);
        const bool agree = result.highestC - result.lowestC <= config_.maxDifferenceC;
        result.status = agree ? SensorStatus::Ok : SensorStatus::Disagreement;
    } else if (aValid || bValid) {
        const double validReadingC = aValid ? readingAC : readingBC;
        result.validCount = 1;
        result.lowestC = validReadingC;
        result.highestC = validReadingC;
        result.status = SensorStatus::Invalid;
    }
    return result;
}

bool SensorValidator::isPlausible(double readingC) const {
    return std::isfinite(readingC) && readingC >= config_.minPlausibleC &&
           readingC <= config_.maxPlausibleC;
}

}  // namespace wdc
