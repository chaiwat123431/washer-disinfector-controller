#include "ThermalModel.h"

namespace wdc::sim {

namespace {
constexpr double kAmbientC = 20.0;
constexpr double kHeaterCPerS = 0.5;
constexpr double kCoolingPerS = 0.002;
}  // namespace

ThermalModel::ThermalModel(double temperatureC) : temperatureC_(temperatureC) {}

void ThermalModel::step(double dtSeconds, bool heaterOn) {
    const double heating = heaterOn ? kHeaterCPerS : 0.0;
    const double cooling = kCoolingPerS * (temperatureC_ - kAmbientC);
    temperatureC_ += (heating + externalHeatCPerS_ - cooling) * dtSeconds;
}

void ThermalModel::setExternalHeatCPerS(double ratePerSecond) {
    externalHeatCPerS_ = ratePerSecond;
}

double ThermalModel::temperatureC() const {
    return temperatureC_;
}

}  // namespace wdc::sim
