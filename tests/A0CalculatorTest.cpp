#include "core/A0Calculator.h"

#include <gtest/gtest.h>

#include <limits>

namespace wdc {
namespace {

constexpr double kMinTemperatureC = 65.0;

TEST(A0CalculatorTest, StartsAtZero) {
    A0Calculator calculator(kMinTemperatureC);

    EXPECT_DOUBLE_EQ(calculator.value(), 0.0);
}

TEST(A0CalculatorTest, OneSecondAt80CGivesOne) {
    A0Calculator calculator(kMinTemperatureC);

    calculator.addSample(80.0, 1.0);

    EXPECT_DOUBLE_EQ(calculator.value(), 1.0);
}

TEST(A0CalculatorTest, ThreeHundredSecondsAt90CGives3000) {
    A0Calculator calculator(kMinTemperatureC);

    for (int i = 0; i < 3000; ++i) {
        calculator.addSample(90.0, 0.1);
    }

    EXPECT_NEAR(calculator.value(), 3000.0, 1e-6);
}

TEST(A0CalculatorTest, IgnoresSampleBelowMinimum) {
    A0Calculator calculator(kMinTemperatureC);

    calculator.addSample(64.9, 1.0);

    EXPECT_DOUBLE_EQ(calculator.value(), 0.0);
}

TEST(A0CalculatorTest, CountsSampleAtMinimum) {
    A0Calculator calculator(kMinTemperatureC);

    calculator.addSample(65.0, 1.0);

    // 10^((65 - 80) / 10) = 10^-1.5
    EXPECT_NEAR(calculator.value(), 0.0316227766, 1e-9);
}

TEST(A0CalculatorTest, IgnoresNaNTemperature) {
    A0Calculator calculator(kMinTemperatureC);

    calculator.addSample(std::numeric_limits<double>::quiet_NaN(), 1.0);

    EXPECT_DOUBLE_EQ(calculator.value(), 0.0);
}

TEST(A0CalculatorTest, IgnoresNegativeElapsedTime) {
    A0Calculator calculator(kMinTemperatureC);

    calculator.addSample(90.0, -1.0);

    EXPECT_DOUBLE_EQ(calculator.value(), 0.0);
}

TEST(A0CalculatorTest, IgnoresZeroElapsedTime) {
    A0Calculator calculator(kMinTemperatureC);

    calculator.addSample(90.0, 0.0);

    EXPECT_DOUBLE_EQ(calculator.value(), 0.0);
}

TEST(A0CalculatorTest, ResetReturnsToZero) {
    A0Calculator calculator(kMinTemperatureC);
    calculator.addSample(90.0, 10.0);

    calculator.reset();

    EXPECT_DOUBLE_EQ(calculator.value(), 0.0);
}

}  // namespace
}  // namespace wdc
