#include "core/A0Calculator.h"

#include <cmath>

namespace wdc {

namespace {
constexpr double kReferenceTemperatureC = 80.0;
constexpr double kZValueC = 10.0;
}  // namespace

A0Calculator::A0Calculator(double minTemperatureC)
    : minTemperatureC_(minTemperatureC) {}

void A0Calculator::addSample(double temperatureC, double elapsedSeconds) {
    if (!std::isfinite(temperatureC) || !std::isfinite(elapsedSeconds)) {
        return;
    }
    if (temperatureC < minTemperatureC_ || elapsedSeconds <= 0.0) {
        return;
    }
    value_ += std::pow(10.0, (temperatureC - kReferenceTemperatureC) / kZValueC) * elapsedSeconds;
}

void A0Calculator::reset() {
    value_ = 0.0;
}

double A0Calculator::value() const {
    return value_;
}

}  // namespace wdc
