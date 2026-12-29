#include "core/SensorValidator.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

namespace wdc {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

class SensorValidatorTest : public ::testing::Test {
protected:
    SensorValidator validator{SensorConfig{}};
};

TEST_F(SensorValidatorTest, BothValidAndCloseIsOk) {
    const SensorReadings result = validator.validate(55.5, 54.5);

    EXPECT_EQ(result.status, SensorStatus::Ok);
    EXPECT_EQ(result.validCount, 2);
    EXPECT_DOUBLE_EQ(result.lowestC, 54.5);
    EXPECT_DOUBLE_EQ(result.highestC, 55.5);
}

TEST_F(SensorValidatorTest, OneNaNIsInvalidAndKeepsTheOtherReading) {
    const SensorReadings result = validator.validate(kNaN, 42.0);

    EXPECT_EQ(result.status, SensorStatus::Invalid);
    EXPECT_EQ(result.validCount, 1);
    EXPECT_DOUBLE_EQ(result.lowestC, 42.0);
    EXPECT_DOUBLE_EQ(result.highestC, 42.0);
}

TEST_F(SensorValidatorTest, BothNaNIsInvalidWithNoReading) {
    const SensorReadings result = validator.validate(kNaN, kNaN);

    EXPECT_EQ(result.status, SensorStatus::Invalid);
    EXPECT_EQ(result.validCount, 0);
    EXPECT_TRUE(std::isnan(result.lowestC));
    EXPECT_TRUE(std::isnan(result.highestC));
}

TEST_F(SensorValidatorTest, ReadingAbovePlausibleRangeIsInvalid) {
    const SensorReadings result = validator.validate(150.1, 90.0);

    EXPECT_EQ(result.status, SensorStatus::Invalid);
    EXPECT_EQ(result.validCount, 1);
    EXPECT_DOUBLE_EQ(result.highestC, 90.0);
}

TEST_F(SensorValidatorTest, ReadingBelowPlausibleRangeIsInvalid) {
    const SensorReadings result = validator.validate(20.0, -10.1);

    EXPECT_EQ(result.status, SensorStatus::Invalid);
    EXPECT_EQ(result.validCount, 1);
    EXPECT_DOUBLE_EQ(result.lowestC, 20.0);
}

TEST_F(SensorValidatorTest, PlausibleRangeLimitsAreValid) {
    EXPECT_EQ(validator.validate(150.0, 150.0).validCount, 2);
    EXPECT_EQ(validator.validate(-10.0, -10.0).validCount, 2);
}

TEST_F(SensorValidatorTest, DifferenceExactlyAtLimitIsOk) {
    const SensorReadings result = validator.validate(50.0, 52.0);

    EXPECT_EQ(result.status, SensorStatus::Ok);
}

TEST_F(SensorValidatorTest, DifferenceJustAboveLimitIsDisagreement) {
    const SensorReadings result = validator.validate(50.0, 52.01);

    EXPECT_EQ(result.status, SensorStatus::Disagreement);
    EXPECT_EQ(result.validCount, 2);
    EXPECT_DOUBLE_EQ(result.lowestC, 50.0);
    EXPECT_DOUBLE_EQ(result.highestC, 52.01);
}

}  // namespace
}  // namespace wdc
