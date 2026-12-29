#include "core/CycleRecord.h"

#include <gtest/gtest.h>

#include <cstring>
#include <limits>
#include <string>

namespace wdc {
namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

void setText(char* destination, std::size_t capacity, const char* text) {
    std::strncpy(destination, text, capacity - 1);
    destination[capacity - 1] = '\0';
}

void setPhase(CycleRecord& record, std::size_t index, std::uint64_t startMs,
              std::uint64_t endMs) {
    record.phases[index] = PhaseTimes{true, startMs, endMs};
}

CycleRecord passRecord() {
    CycleRecord record;
    setText(record.cycleId, kCycleIdCapacity, "WD-SIM-01-1767225600-1");
    setText(record.machineId, kRecordTextCapacity, "WD-SIM-01");
    setText(record.programName, kRecordTextCapacity, "Standard");
    record.startEpochS = 1767225600;
    record.endEpochS = 1767226501;
    record.durationMs = 900600;
    setPhase(record, 0, 0, 100);
    setPhase(record, 1, 100, 120200);
    setPhase(record, 2, 120200, 420300);
    setPhase(record, 3, 420300, 480400);
    setPhase(record, 4, 480400, 780500);
    setPhase(record, 5, 780500, 900600);
    record.minTemperatureC = 20.0;
    record.maxTemperatureC = 92.0;
    record.a0 = 4754.228;
    record.result = CycleResult::Pass;
    record.faultCode = FaultCode::None;
    return record;
}

CycleRecord failRecord() {
    CycleRecord record;
    setText(record.cycleId, kCycleIdCapacity, "WD-SIM-01-1767225600-2");
    setText(record.machineId, kRecordTextCapacity, "WD-SIM-01");
    setText(record.programName, kRecordTextCapacity, "Standard");
    record.startEpochS = 1767225600;
    record.endEpochS = 1767225800;
    record.durationMs = 200000;
    setPhase(record, 0, 0, 100);
    setPhase(record, 1, 100, 120200);
    setPhase(record, 2, 120200, 200000);
    record.minTemperatureC = 20.0;
    record.maxTemperatureC = 55.5;
    record.a0 = 0.0;
    record.result = CycleResult::Fail;
    record.faultCode = FaultCode::DoorOpened;
    return record;
}

std::string toJson(const CycleRecord& record) {
    char buffer[1024];
    const JsonResult result = writeCycleRecordJson(record, buffer, sizeof buffer);
    EXPECT_TRUE(result.ok);
    EXPECT_EQ(result.length, std::strlen(buffer));
    return buffer;
}

TEST(CycleRecordTest, WritesPassRecord) {
    EXPECT_EQ(toJson(passRecord()),
              "{\"schemaVersion\":1,\"cycleId\":\"WD-SIM-01-1767225600-1\","
              "\"machineId\":\"WD-SIM-01\",\"programName\":\"Standard\","
              "\"startEpochS\":1767225600,\"endEpochS\":1767226501,\"durationMs\":900600,"
              "\"phases\":{\"doorLocked\":{\"startMs\":0,\"endMs\":100},"
              "\"preWash\":{\"startMs\":100,\"endMs\":120200},"
              "\"wash\":{\"startMs\":120200,\"endMs\":420300},"
              "\"rinse\":{\"startMs\":420300,\"endMs\":480400},"
              "\"thermalDisinfection\":{\"startMs\":480400,\"endMs\":780500},"
              "\"drying\":{\"startMs\":780500,\"endMs\":900600}},"
              "\"minTemperatureC\":20.00,\"maxTemperatureC\":92.00,\"a0\":4754.23,"
              "\"result\":\"PASS\",\"faultCode\":null}");
}

TEST(CycleRecordTest, WritesFailRecordWithFaultNameAndMissingPhases) {
    EXPECT_EQ(toJson(failRecord()),
              "{\"schemaVersion\":1,\"cycleId\":\"WD-SIM-01-1767225600-2\","
              "\"machineId\":\"WD-SIM-01\",\"programName\":\"Standard\","
              "\"startEpochS\":1767225600,\"endEpochS\":1767225800,\"durationMs\":200000,"
              "\"phases\":{\"doorLocked\":{\"startMs\":0,\"endMs\":100},"
              "\"preWash\":{\"startMs\":100,\"endMs\":120200},"
              "\"wash\":{\"startMs\":120200,\"endMs\":200000},"
              "\"rinse\":null,\"thermalDisinfection\":null,\"drying\":null},"
              "\"minTemperatureC\":20.00,\"maxTemperatureC\":55.50,\"a0\":0.00,"
              "\"result\":\"FAIL\",\"faultCode\":\"DOOR_OPENED\"}");
}

TEST(CycleRecordTest, UnknownWallClockIsNull) {
    CycleRecord record = passRecord();
    record.startEpochS = 0;
    record.endEpochS = 0;

    const std::string json = toJson(record);

    EXPECT_NE(json.find("\"startEpochS\":null,\"endEpochS\":null"), std::string::npos);
}

TEST(CycleRecordTest, NonFiniteNumbersAreNull) {
    CycleRecord record = passRecord();
    record.minTemperatureC = kNaN;
    record.maxTemperatureC = std::numeric_limits<double>::infinity();
    record.a0 = kNaN;

    const std::string json = toJson(record);

    EXPECT_NE(json.find("\"minTemperatureC\":null,\"maxTemperatureC\":null,\"a0\":null"),
              std::string::npos);
}

TEST(CycleRecordTest, EscapesStrings) {
    CycleRecord record = passRecord();
    setText(record.programName, kRecordTextCapacity, "a\"b\\c\nd\te\x01");

    const std::string json = toJson(record);

    EXPECT_NE(json.find("\"programName\":\"a\\\"b\\\\c\\nd\\te\\u0001\""), std::string::npos);
}

TEST(CycleRecordTest, ReportsErrorWhenBufferTooSmall) {
    const std::string expected = toJson(passRecord());
    char buffer[1024];

    const JsonResult tooSmall = writeCycleRecordJson(passRecord(), buffer, expected.size());
    EXPECT_FALSE(tooSmall.ok);
    EXPECT_EQ(tooSmall.length, 0u);
    EXPECT_STREQ(buffer, "");

    const JsonResult exact = writeCycleRecordJson(passRecord(), buffer, expected.size() + 1);
    EXPECT_TRUE(exact.ok);
    EXPECT_EQ(exact.length, expected.size());
    EXPECT_EQ(std::string(buffer), expected);
}

TEST(CycleRecordTest, NumberTooLongToFormatIsAnErrorNotTruncated) {
    CycleRecord record = passRecord();
    record.a0 = 1e300;
    char buffer[1024];

    const JsonResult result = writeCycleRecordJson(record, buffer, sizeof buffer);

    EXPECT_FALSE(result.ok);
    EXPECT_STREQ(buffer, "");
}

TEST(CycleRecordTest, ZeroSizeBufferIsAnError) {
    const JsonResult result = writeCycleRecordJson(passRecord(), nullptr, 0);

    EXPECT_FALSE(result.ok);
}

TEST(CycleRecordTest, FaultCodeNamesMatchDesign) {
    EXPECT_EQ(faultCodeName(FaultCode::None), nullptr);
    EXPECT_STREQ(faultCodeName(FaultCode::EmergencyStop), "EMERGENCY_STOP");
    EXPECT_STREQ(faultCodeName(FaultCode::DoorOpened), "DOOR_OPENED");
    EXPECT_STREQ(faultCodeName(FaultCode::ControlLoopStall), "CONTROL_LOOP_STALL");
    EXPECT_STREQ(faultCodeName(FaultCode::SensorInvalid), "SENSOR_INVALID");
    EXPECT_STREQ(faultCodeName(FaultCode::SensorDisagreement), "SENSOR_DISAGREEMENT");
    EXPECT_STREQ(faultCodeName(FaultCode::TempOutOfRange), "TEMP_OUT_OF_RANGE");
    EXPECT_STREQ(faultCodeName(FaultCode::LowWaterLevel), "LOW_WATER_LEVEL");
    EXPECT_STREQ(faultCodeName(FaultCode::HeaterTimeout), "HEATER_TIMEOUT");
    EXPECT_STREQ(faultCodeName(FaultCode::A0NotReached), "A0_NOT_REACHED");
}

}  // namespace
}  // namespace wdc
