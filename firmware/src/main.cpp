// Washer-disinfector demo for the ESP32 in Wokwi. Runs the short Demo program
// on a simulated chamber. For demonstration only, not a real disinfection cycle.

#include "DemoProgram.h"
#include "Esp32Hal.h"
#include "NetworkTime.h"
#include "Pins.h"
#include "SensorOffsets.h"
#include "StatusDisplay.h"
#include "ThermalModel.h"

#include "core/CycleController.h"
#include "core/CycleRecord.h"

#include <Arduino.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include <cstdint>
#include <cstdio>

using namespace wdc;
using namespace wdc::firmware;

namespace {

constexpr std::uint64_t kUpdatePeriodMs = 100;
constexpr std::uint64_t kDisplayPeriodMs = 500;
constexpr std::uint32_t kWatchdogTimeoutMs = 3'000;
constexpr double kStartTemperatureC = 20.0;
constexpr std::size_t kSerialBufferSize = 2'048;

CycleConfig makeConfig() {
    CycleConfig config = sim::demoConfig();
    std::snprintf(config.machineId, sizeof config.machineId, "WD-ESP32-01");
    return config;
}

const CycleConfig config = makeConfig();

sim::ThermalModel chamber(kStartTemperatureC);
SensorOffsets offsets;

Esp32Clock systemClock;
Esp32Heater heater;
Esp32Pump pump;
Esp32DoorLock doorLock;
Esp32DoorSwitch doorSwitch;
Esp32WaterSwitch waterSwitch;
LatchedButton startButton(pins::kStartButton);
LatchedButton emergencyStop(pins::kEmergencyStop);
ChamberSensorA sensorA(chamber, offsets);
ChamberSensorB sensorB(chamber, offsets);

CycleController controller(config, CycleHal{sensorA, sensorB, waterSwitch, doorSwitch, doorLock,
                                            heater, pump, startButton, emergencyStop,
                                            systemClock});
StatusDisplay display;
NetworkTime networkTime;

std::uint64_t lastUpdateMs = 0;
std::uint64_t lastDisplayMs = 0;
State reportedState = State::Idle;
double reportedOffsetA = 0.0;
double reportedOffsetB = 0.0;
std::uint32_t printedRecords = 0;

void beginWatchdog() {
    esp_task_wdt_config_t watchdog = {};
    watchdog.timeout_ms = kWatchdogTimeoutMs;
    watchdog.idle_core_mask = 1U << 0;  // the Arduino default: idle task of core 0
    watchdog.trigger_panic = true;      // reset, setup() then sets safe outputs
    // The Arduino core has normally started the watchdog already.
    esp_err_t result = esp_task_wdt_reconfigure(&watchdog);
    if (result == ESP_ERR_INVALID_STATE) {
        result = esp_task_wdt_init(&watchdog);
    }
    if (result == ESP_OK) {
        result = esp_task_wdt_add(nullptr);
    }
    if (result != ESP_OK) {
        Serial.printf("# error: watchdog not active (%s)\n", esp_err_to_name(result));
    }
}

void printRecord() {
    static char json[1024];
    const JsonResult result = writeCycleRecordJson(controller.lastRecord(), json, sizeof json);
    if (result.ok) {
        Serial.println(json);
    } else {
        Serial.println("# error: cycle record does not fit into the buffer");
    }
}

// Lines starting with # are logs. The only other line is the JSON record.
void reportChanges() {
    if (offsets.offsetAC() != reportedOffsetA || offsets.offsetBC() != reportedOffsetB) {
        reportedOffsetA = offsets.offsetAC();
        reportedOffsetB = offsets.offsetBC();
        Serial.printf("# sensor offsets: A %+.1f C, B %+.1f C\n", reportedOffsetA,
                      reportedOffsetB);
    }
    if (controller.state() != reportedState) {
        Serial.printf("# %s -> %s  T=%.1f C  A0=%.0f\n", stateName(reportedState),
                      stateName(controller.state()), chamber.temperatureC(), controller.a0());
        reportedState = controller.state();
    }
    if (controller.recordCount() != printedRecords) {
        printedRecords = controller.recordCount();
        printRecord();
    }
}

void runControlStep(std::uint64_t nowMs) {
    const std::uint64_t elapsedMs = nowMs - lastUpdateMs;
    lastUpdateMs = nowMs;

    chamber.step(static_cast<double>(elapsedMs * sim::kDemoTimeScale) / 1000.0, heater.isOn());
    offsets.update(analogRead(pins::kKnobA), analogRead(pins::kKnobB), nowMs);
    controller.update();
    // Fed only here, so the watchdog also catches a loop that runs but no
    // longer controls.
    esp_task_wdt_reset();

    reportChanges();
}

}  // namespace

void setup() {
    heater.begin();
    pump.begin();
    doorLock.begin();

    // Large enough for a whole record, so printing never waits for the UART.
    Serial.setTxBufferSize(kSerialBufferSize);
    Serial.begin(115200);
    Serial.println("# Demo program: for demonstration only, not a real disinfection cycle");
    if (esp_reset_reason() == ESP_RST_TASK_WDT) {
        Serial.println("# restarted by the watchdog, a running cycle was lost");
    }

    doorSwitch.begin();
    waterSwitch.begin();
    startButton.begin();
    emergencyStop.begin();

    display.begin();
    networkTime.begin();

    lastUpdateMs = systemClock.monotonicMs();
    beginWatchdog();
}

void loop() {
    startButton.poll();
    emergencyStop.poll();

    const std::uint64_t nowMs = systemClock.monotonicMs();
    if (nowMs - lastUpdateMs >= kUpdatePeriodMs) {
        runControlStep(nowMs);
        return;
    }
    if (nowMs - lastDisplayMs >= kDisplayPeriodMs) {
        lastDisplayMs = nowMs;
        display.show(controller, config.a0Target);
    }
    networkTime.poll();
    display.writeNext();
}
