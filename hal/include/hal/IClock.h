#pragma once

#include <cstdint>

namespace wdc {

class IClock {
public:
    virtual ~IClock() = default;

    // Never goes backwards. Used for all control timing.
    virtual std::uint64_t monotonicMs() = 0;

    // Wall clock for the cycle record only, 0 when unknown.
    virtual std::int64_t epochSeconds() = 0;
};

}  // namespace wdc
