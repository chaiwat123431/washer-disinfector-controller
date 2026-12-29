#pragma once

namespace wdc {

class IButton {
public:
    virtual ~IButton() = default;

    virtual bool isPressed() = 0;
};

}  // namespace wdc
