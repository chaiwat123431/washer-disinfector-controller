#pragma once

namespace wdc {

class IPump {
public:
    virtual ~IPump() = default;

    virtual void setOn(bool on) = 0;
};

}  // namespace wdc
