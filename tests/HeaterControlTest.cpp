#include "core/HeaterControl.h"

#include <gtest/gtest.h>

#include <limits>

namespace wdc {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kSetpointC = 55.0;
constexpr double kHysteresisC = 1.0;

SensorReadings readings(SensorStatus status, int validCount, double lowestC, double highestC) {
    SensorReadings result;
    result.status = status;
    result.validCount = validCount;
    result.lowestC = lowestC;
    result.highestC = highestC;
    return result;
}

SensorReadings okReading(double temperatureC) {
    return readings(SensorStatus::Ok, 2, temperatureC, temperatureC);
}

TEST(HeaterControlTest, OnBelowHysteresisBand) {
    EXPECT_TRUE(heaterDemand(okReading(53.9), kSetpointC, kHysteresisC, false));
}

TEST(HeaterControlTest, OffAtSetpoint) {
    EXPECT_FALSE(heaterDemand(okReading(55.0), kSetpointC, kHysteresisC, true));
}

TEST(HeaterControlTest, KeepsPreviousStateInsideBand) {
    EXPECT_TRUE(heaterDemand(okReading(54.5), kSetpointC, kHysteresisC, true));
    EXPECT_FALSE(heaterDemand(okReading(54.5), kSetpointC, kHysteresisC, false));
}

TEST(HeaterControlTest, OffWithNoValidReadingEvenIfOn) {
    const SensorReadings none = readings(SensorStatus::Invalid, 0, kNaN, kNaN);

    EXPECT_FALSE(heaterDemand(none, kSetpointC, kHysteresisC, true));
}

TEST(HeaterControlTest, OffWithOneInvalidReadingEvenIfCold) {
    const SensorReadings one = readings(SensorStatus::Invalid, 1, 40.0, 40.0);

    EXPECT_FALSE(heaterDemand(one, kSetpointC, kHysteresisC, true));
}

TEST(HeaterControlTest, OffWhenSensorsDisagreeEvenIfCold) {
    const SensorReadings disagree = readings(SensorStatus::Disagreement, 2, 40.0, 45.0);

    EXPECT_FALSE(heaterDemand(disagree, kSetpointC, kHysteresisC, true));
}

}  // namespace
}  // namespace wdc
