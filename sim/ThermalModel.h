#pragma once

namespace wdc::sim {

// First-order model of the chamber water: constant heater power and natural
// cooling towards ambient. Good enough to drive the controller, not a real
// machine model.
class ThermalModel {
public:
    explicit ThermalModel(double temperatureC);

    void step(double dtSeconds, bool heaterOn);
    void setExternalHeatCPerS(double ratePerSecond);

    double temperatureC() const;

private:
    double temperatureC_;
    double externalHeatCPerS_ = 0.0;
};

}  // namespace wdc::sim
