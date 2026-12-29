#pragma once

namespace network {
constexpr unsigned kWebPort = 8080;

// Uses the existing station connection; Wi-Fi credentials remain with HomeKit.
void begin(void (*statusChanged)() = nullptr);
void poll();
void setSetupActive(bool active);
const char *statusText();
}  // namespace network
