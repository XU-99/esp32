#pragma once

#include <cstdint>

#include "../protocol/bthome.h"

namespace sensor {
constexpr uint32_t kReadingTimeoutMs = 120000;
constexpr uint32_t kBatteryTimeoutMs = 900000;

struct Snapshot {
  bool hasTemperature = false;
  bool hasHumidity = false;
  bool hasBattery = false;
  bool hasVoltage = false;
  float temperatureC = 0;
  float humidityPercent = 0;
  uint8_t batteryPercent = 0;
  uint16_t voltageMv = 0;
  int rssi = -127;
  uint32_t temperatureAt = 0;
  uint32_t humidityAt = 0;
  uint32_t batteryAt = 0;
  uint32_t receivedAt = 0;
  uint32_t packets = 0;
  uint32_t rejected = 0;
  bool encrypted = false;

  bool temperatureFresh(uint32_t now) const {
    return hasTemperature && now - temperatureAt < kReadingTimeoutMs;
  }
  bool humidityFresh(uint32_t now) const {
    return hasHumidity && now - humidityAt < kReadingTimeoutMs;
  }
  bool batteryFresh(uint32_t now) const {
    return hasBattery && now - batteryAt < kBatteryTimeoutMs;
  }
  bool fresh(uint32_t now) const {
    return temperatureFresh(now) && humidityFresh(now);
  }
};

// The receiver writes from the radio task; consumers read one consistent copy.
void apply(const ReadingDelta &delta, int rssi, uint32_t now);
void reject(bool encrypted);
Snapshot snapshot();
}  // namespace sensor
