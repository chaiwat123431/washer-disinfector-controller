#pragma once

namespace wdc {

class ITemperatureSensor {
public:
    virtual ~ITemperatureSensor() = default;

    // NaN when there is no reading. Range checks belong to SensorValidator.
    virtual double readCelsius() = 0;
};

}  // namespace wdc
