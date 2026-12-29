#pragma once

namespace wdc {

class IHeater {
public:
    virtual ~IHeater() = default;

    virtual void setOn(bool on) = 0;
};

}  // namespace wdc
