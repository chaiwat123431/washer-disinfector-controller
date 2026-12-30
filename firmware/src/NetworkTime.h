#pragma once

namespace wdc::firmware {

// Gets the wall clock from NTP in the background. Nothing waits for it: until
// it answers, the cycle record has null times.
class NetworkTime {
public:
    void begin();
    void poll();

private:
    bool ntpStarted_ = false;
};

}  // namespace wdc::firmware
