#pragma once

namespace wdc {

class IDoorLock {
public:
    virtual ~IDoorLock() = default;

    virtual void lock() = 0;
    virtual void unlock() = 0;
};

}  // namespace wdc
