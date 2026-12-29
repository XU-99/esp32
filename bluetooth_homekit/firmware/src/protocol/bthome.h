#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sensor {

struct ReadingDelta {
  bool hasTemperature = false;
  bool hasHumidity = false;
  bool hasBattery = false;
  bool hasVoltage = false;
  bool hasPacketId = false;
  float temperatureC = 0.0f;
  float humidityPercent = 0.0f;
  uint8_t batteryPercent = 0;
  uint16_t voltageMv = 0;
  uint8_t packetId = 0;
};

enum class ParseResult {
  Ok,
  Encrypted,
  UnsupportedVersion,
  Truncated,
  InvalidValue,
  UnsupportedObject,
};

// Input begins with the device-information byte, after the service UUID.
// On success, out is replaced with the fields in this frame; on any error,
// it is unchanged. For repeated supported fields, the last value is used.
ParseResult parseBTHome(const uint8_t *data, size_t length, ReadingDelta &out);

}  // namespace sensor
