#pragma once

namespace wdc {

class A0Calculator {
public:
    explicit A0Calculator(double minTemperatureC);

    void addSample(double temperatureC, double elapsedSeconds);
    void reset();
    double value() const;

private:
    double minTemperatureC_;
    double value_ = 0.0;
};

}  // namespace wdc
