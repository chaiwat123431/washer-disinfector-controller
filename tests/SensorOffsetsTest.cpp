#include "SensorOffsets.h"

#include <gtest/gtest.h>

namespace wdc::firmware {
namespace {

constexpr int kCentre = 2048;
constexpr std::uint64_t kSettleMs = SensorOffsets::kSettleMs;

TEST(KnobOffsetTest, DeadZoneAroundTheCentreIsZero) {
    EXPECT_DOUBLE_EQ(knobOffsetC(kCentre), 0.0);
    EXPECT_DOUBLE_EQ(knobOffsetC(kCentre - 200), 0.0);
    EXPECT_DOUBLE_EQ(knobOffsetC(kCentre + 200), 0.0);
}

TEST(KnobOffsetTest, StartsAtZeroNextToTheDeadZone) {
    EXPECT_GT(knobOffsetC(kCentre + 201), 0.0);
    EXPECT_LT(knobOffsetC(kCentre + 201), 0.1);
    EXPECT_LT(knobOffsetC(kCentre - 201), 0.0);
    EXPECT_GT(knobOffsetC(kCentre - 201), -0.1);
}

TEST(KnobOffsetTest, EndStopsGiveTheMaximumOffset) {
    EXPECT_DOUBLE_EQ(knobOffsetC(0), -kMaxOffsetC);
    EXPECT_DOUBLE_EQ(knobOffsetC(kKnobMax), kMaxOffsetC);
}

TEST(SensorOffsetsTest, PositionAtPowerUpAppliesAtOnce) {
    SensorOffsets offsets;
    offsets.update(kCentre, kKnobMax, 500);
    EXPECT_DOUBLE_EQ(offsets.offsetAC(), 0.0);
    EXPECT_DOUBLE_EQ(offsets.offsetBC(), kMaxOffsetC);
}

TEST(SensorOffsetsTest, OneKnobAppliesAfterTheSettleTime) {
    SensorOffsets offsets;
    offsets.update(kCentre, kCentre, 0);
    offsets.update(kKnobMax, kCentre, 1'000);
    offsets.update(kKnobMax, kCentre, 1'000 + kSettleMs - 1);
    EXPECT_DOUBLE_EQ(offsets.offsetAC(), 0.0);

    offsets.update(kKnobMax, kCentre, 1'000 + kSettleMs);
    EXPECT_DOUBLE_EQ(offsets.offsetAC(), kMaxOffsetC);
    EXPECT_DOUBLE_EQ(offsets.offsetBC(), 0.0);
}

TEST(SensorOffsetsTest, KnobsTurnedOneAfterTheOtherApplyTogether) {
    SensorOffsets offsets;
    offsets.update(kCentre, kCentre, 0);
    offsets.update(kKnobMax, kCentre, 1'000);
    offsets.update(kKnobMax, kKnobMax, 3'000);
    offsets.update(kKnobMax, kKnobMax, 1'000 + kSettleMs);
    EXPECT_DOUBLE_EQ(offsets.offsetAC(), 0.0);
    EXPECT_DOUBLE_EQ(offsets.offsetBC(), 0.0);

    offsets.update(kKnobMax, kKnobMax, 3'000 + kSettleMs);
    EXPECT_DOUBLE_EQ(offsets.offsetAC(), kMaxOffsetC);
    EXPECT_DOUBLE_EQ(offsets.offsetBC(), kMaxOffsetC);
}

TEST(SensorOffsetsTest, AdcNoiseDoesNotRestartTheSettleTime) {
    SensorOffsets offsets;
    offsets.update(kCentre, kCentre, 0);
    offsets.update(4'000, kCentre, 1'000);
    offsets.update(4'020, kCentre + 20, 2'000);
    offsets.update(3'980, kCentre - 20, 1'000 + kSettleMs);
    EXPECT_GT(offsets.offsetAC(), 0.0);
}

}  // namespace
}  // namespace wdc::firmware
