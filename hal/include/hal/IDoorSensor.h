#pragma once

namespace wdc {

class IDoorSensor {
public:
    virtual ~IDoorSensor() = default;

    virtual bool isClosed() = 0;
};

}  // namespace wdc
