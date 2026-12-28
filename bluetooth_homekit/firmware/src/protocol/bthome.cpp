#include "bthome.h"

namespace sensor {
namespace {

// Return the value width for fixed-size objects. Zero means unknown or
// variable-size and must not be used to advance through the frame.
size_t fixedWidth(uint8_t id) {
  if (id >= 0x15 && id <= 0x2F) return 1;

  switch (id) {
    case 0x00: case 0x01: case 0x09: case 0x0F: case 0x10: case 0x11:
    case 0x3A: case 0x46: case 0x57: case 0x58: case 0x59: case 0x60:
    case 0x64: case 0x65:
      return 1;

    case 0x02: case 0x03: case 0x06: case 0x07: case 0x08: case 0x0C:
    case 0x0D: case 0x0E: case 0x12: case 0x13: case 0x14: case 0x3C:
    case 0x3D: case 0x3F: case 0x40: case 0x41: case 0x43: case 0x44:
    case 0x45: case 0x47: case 0x48: case 0x49: case 0x4A: case 0x51:
    case 0x52: case 0x56: case 0x5A: case 0x5D: case 0x5E: case 0x5F:
    case 0x61: case 0xF0:
      return 2;

    case 0x04: case 0x05: case 0x0A: case 0x0B: case 0x42: case 0x4B:
    case 0xF2:
      return 3;

    case 0x3E: case 0x4C: case 0x4D: case 0x4E: case 0x4F: case 0x50:
    case 0x55: case 0x5B: case 0x5C: case 0x62: case 0x63: case 0xF1:
      return 4;
    default:
      return 0;
  }
}

uint16_t readLittleEndian16(const uint8_t *value) {
  return static_cast<uint16_t>(static_cast<uint32_t>(value[0]) |
                               (static_cast<uint32_t>(value[1]) << 8));
}

}  // namespace

ParseResult parseBTHome(const uint8_t *data, size_t length, ReadingDelta &out) {
  if (data == nullptr || length == 0) return ParseResult::Truncated;

  const uint8_t info = data[0];
  if ((info >> 5) != 2) return ParseResult::UnsupportedVersion;
  if ((info & 0x01) != 0) return ParseResult::Encrypted;
  if (length == 1) return ParseResult::Truncated;

  ReadingDelta parsed{};
  size_t position = 1;
  while (position < length) {
    const uint8_t id = data[position++];
    size_t width = fixedWidth(id);

    if (id == 0x53 || id == 0x54) {
      // Text and raw values carry a one-byte length before their contents.
      if (position == length) return ParseResult::Truncated;
      width = static_cast<size_t>(data[position]) + 1;
    } else if (id == 0x3B) {
      // Command values carry an argument count and a one-byte opcode.
      if (position == length) return ParseResult::Truncated;
      if ((data[position] & 0xE0) != 0) return ParseResult::UnsupportedObject;
      width = static_cast<size_t>(data[position] & 0x1F) + 2;
    } else if (width == 0) {
      return ParseResult::UnsupportedObject;
    }

    if (width > length - position) return ParseResult::Truncated;
    const uint8_t *value = data + position;
    switch (id) {
      case 0x00:
        parsed.packetId = value[0];
        parsed.hasPacketId = true;
        break;
      case 0x01:
        if (value[0] > 100) return ParseResult::InvalidValue;
        parsed.batteryPercent = value[0];
        parsed.hasBattery = true;
        break;
      case 0x02: {
        const uint16_t raw = readLittleEndian16(value);
        const int32_t centiDegrees = raw >= 0x8000
            ? static_cast<int32_t>(raw) - 65536
            : static_cast<int32_t>(raw);
        parsed.temperatureC = static_cast<float>(centiDegrees) / 100.0f;
        parsed.hasTemperature = true;
        break;
      }
      case 0x03: {
        const uint16_t centiPercent = readLittleEndian16(value);
        if (centiPercent > 10000) return ParseResult::InvalidValue;
        parsed.humidityPercent = static_cast<float>(centiPercent) / 100.0f;
        parsed.hasHumidity = true;
        break;
      }
      case 0x0C:
        parsed.voltageMv = readLittleEndian16(value);
        parsed.hasVoltage = true;
        break;
      case 0x2E:
        if (value[0] > 100) return ParseResult::InvalidValue;
        parsed.humidityPercent = static_cast<float>(value[0]);
        parsed.hasHumidity = true;
        break;
      default:
        break;
    }
    position += width;
  }

  out = parsed;
  return ParseResult::Ok;
}

}  // namespace sensor
