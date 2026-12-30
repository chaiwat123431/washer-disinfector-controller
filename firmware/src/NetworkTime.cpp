#include "NetworkTime.h"

#include <Arduino.h>
#include <WiFi.h>

namespace wdc::firmware {

namespace {
// The open network of the Wokwi simulator. Giving the channel skips the scan.
constexpr const char* kSsid = "Wokwi-GUEST";
constexpr int kChannel = 6;
}  // namespace

void NetworkTime::begin() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(kSsid, "", kChannel);
}

void NetworkTime::poll() {
    if (ntpStarted_ || WiFi.status() != WL_CONNECTED) {
        return;
    }
    // Starts the SNTP client, which retries by itself.
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    ntpStarted_ = true;
}

}  // namespace wdc::firmware
