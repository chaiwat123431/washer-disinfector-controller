#pragma once

namespace wdc {

class IWaterLevelSensor {
public:
    virtual ~IWaterLevelSensor() = default;

    virtual bool isLevelOk() = 0;
};

}  // namespace wdc
