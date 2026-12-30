#pragma once

#include "core/CycleController.h"

#include <LiquidCrystal_I2C.h>

namespace wdc::firmware {

// One character on the I2C LCD takes over a millisecond, a full screen over
// 100 ms. show() only fills a buffer and writeNext() sends one changed
// character per call, so the control loop never waits for the screen.
class StatusDisplay {
public:
    StatusDisplay();

    void begin();
    void show(const CycleController& controller, double a0Target);
    void writeNext();

private:
    static constexpr int kColumns = 20;
    static constexpr int kRows = 4;
    static constexpr int kCells = kColumns * kRows;

    void setRow(int row, const char* text);

    LiquidCrystal_I2C lcd_;
    char wanted_[kCells];
    char shown_[kCells];
    int nextCell_ = 0;
};

}  // namespace wdc::firmware
