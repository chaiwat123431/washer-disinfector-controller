#pragma once

#include <limits>

namespace wdc {

struct SensorConfig {
    double minPlausibleC = -10.0;
    double maxPlausibleC = 150.0;
    double maxDifferenceC = 2.0;
};

enum class SensorStatus {
    Ok,
    Invalid,
    Disagreement,
};

struct SensorReadings {
    SensorStatus status = SensorStatus::Invalid;
    int validCount = 0;
    // NaN when no reading is valid.
    double lowestC = std::numeric_limits<double>::quiet_NaN();
    double highestC = std::numeric_limits<double>::quiet_NaN();
};

class SensorValidator {
public:
    explicit SensorValidator(const SensorConfig& config);

    SensorReadings validate(double readingAC, double readingBC) const;

private:
    bool isPlausible(double readingC) const;

    SensorConfig config_;
};

}  // namespace wdc
