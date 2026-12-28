#include "../firmware/src/protocol/bthome.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
using sensor::ParseResult;
using sensor::ReadingDelta;

void require(bool condition, const char *expression, int line) {
  if (!condition) {
    std::cerr << "FAIL line " << line << ": " << expression << '\n';
    std::exit(1);
  }
}

#define CHECK(expression) require((expression), #expression, __LINE__)

bool near(float actual, float expected) {
  return std::fabs(actual - expected) < 0.001f;
}

ReadingDelta sentinel() {
  ReadingDelta value{};
  value.hasTemperature = true;
  value.hasHumidity = false;
  value.hasBattery = true;
  value.hasVoltage = false;
  value.hasPacketId = true;
  value.temperatureC = 42.25f;
  value.humidityPercent = 76.5f;
  value.batteryPercent = 67;
  value.voltageMv = 3137;
  value.packetId = 219;
  return value;
}

void checkEqual(const ReadingDelta &a, const ReadingDelta &b) {
  CHECK(a.hasTemperature == b.hasTemperature);
  CHECK(a.hasHumidity == b.hasHumidity);
  CHECK(a.hasBattery == b.hasBattery);
  CHECK(a.hasVoltage == b.hasVoltage);
  CHECK(a.hasPacketId == b.hasPacketId);
  CHECK(a.temperatureC == b.temperatureC);
  CHECK(a.humidityPercent == b.humidityPercent);
  CHECK(a.batteryPercent == b.batteryPercent);
  CHECK(a.voltageMv == b.voltageMv);
  CHECK(a.packetId == b.packetId);
}

void expectFailure(const std::vector<uint8_t> &frame, ParseResult result) {
  ReadingDelta actual = sentinel();
  const ReadingDelta before = actual;
  CHECK(sensor::parseBTHome(frame.data(), frame.size(), actual) == result);
  checkEqual(actual, before);
}

ReadingDelta expectSuccess(const std::vector<uint8_t> &frame) {
  ReadingDelta actual = sentinel();
  CHECK(sensor::parseBTHome(frame.data(), frame.size(), actual) == ParseResult::Ok);
  return actual;
}

void testObservedFrames() {
  const ReadingDelta measurement = expectSuccess(
      {0x40, 0x00, 0xF9, 0x01, 0x64, 0x02, 0x99, 0x09, 0x03, 0xA9, 0x16});
  CHECK(measurement.hasPacketId && measurement.packetId == 249);
  CHECK(measurement.hasBattery && measurement.batteryPercent == 100);
  CHECK(measurement.hasTemperature && near(measurement.temperatureC, 24.57f));
  CHECK(measurement.hasHumidity && near(measurement.humidityPercent, 58.01f));
  CHECK(!measurement.hasVoltage && measurement.voltageMv == 0);

  const ReadingDelta auxiliary = expectSuccess(
      {0x40, 0x00, 0xEF, 0x0C, 0xBA, 0x0C, 0x10, 0x00, 0x11, 0x01});
  CHECK(auxiliary.hasPacketId && auxiliary.packetId == 239);
  CHECK(auxiliary.hasVoltage && auxiliary.voltageMv == 3258);
  CHECK(!auxiliary.hasTemperature && !auxiliary.hasHumidity && !auxiliary.hasBattery);
  CHECK(auxiliary.temperatureC == 0.0f && auxiliary.humidityPercent == 0.0f);
}

void testValuesAndBoundaries() {
  struct TemperatureCase {
    uint8_t low;
    uint8_t high;
    float expected;
  };
  const TemperatureCase cases[] = {
      {0x00, 0x00, 0.0f}, {0xFF, 0xFF, -0.01f}, {0x9C, 0xFF, -1.0f},
      {0x00, 0x80, -327.68f}, {0xFF, 0x7F, 327.67f},
  };
  for (const auto &test : cases) {
    const ReadingDelta result = expectSuccess({0x40, 0x02, test.low, test.high});
    CHECK(result.hasTemperature && near(result.temperatureC, test.expected));
    CHECK(!result.hasHumidity && !result.hasBattery && !result.hasVoltage &&
          !result.hasPacketId);
  }

  CHECK(expectSuccess({0x40, 0x03, 0x00, 0x00}).humidityPercent == 0.0f);
  CHECK(expectSuccess({0x40, 0x03, 0x10, 0x27}).humidityPercent == 100.0f);
  CHECK(expectSuccess({0x40, 0x2E, 0x00}).humidityPercent == 0.0f);
  CHECK(expectSuccess({0x40, 0x2E, 0x64}).humidityPercent == 100.0f);
  CHECK(expectSuccess({0x40, 0x01, 0x00}).batteryPercent == 0);
  CHECK(expectSuccess({0x40, 0x01, 0x64}).batteryPercent == 100);
  CHECK(expectSuccess({0x40, 0x0C, 0xFF, 0xFF}).voltageMv == 65535);
  CHECK(expectSuccess({0x40, 0x00, 0xFF}).packetId == 255);
  CHECK(expectSuccess({0x40, 0x00, 0x00}).packetId == 0);

  expectFailure({0x40, 0x00, 0x18, 0x01, 0x65}, ParseResult::InvalidValue);
  expectFailure({0x40, 0x02, 0x01, 0x00, 0x03, 0x11, 0x27}, ParseResult::InvalidValue);
  expectFailure({0x40, 0x03, 0xFF, 0xFF}, ParseResult::InvalidValue);
  expectFailure({0x40, 0x01, 0x32, 0x2E, 0x65}, ParseResult::InvalidValue);
}

void testHeadersAndAtomicFailures() {
  ReadingDelta actual = sentinel();
  const ReadingDelta before = actual;
  CHECK(sensor::parseBTHome(nullptr, 0, actual) == ParseResult::Truncated);
  checkEqual(actual, before);
  CHECK(sensor::parseBTHome(nullptr, 4, actual) == ParseResult::Truncated);
  checkEqual(actual, before);
  expectFailure({}, ParseResult::Truncated);
  expectFailure({0x40}, ParseResult::Truncated);
  expectFailure({0x41, 0x01, 0x32}, ParseResult::Encrypted);
  expectFailure({0x20, 0x01, 0x32}, ParseResult::UnsupportedVersion);
  expectFailure({0x60, 0x01, 0x32}, ParseResult::UnsupportedVersion);
  expectFailure({0x40, 0x00}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x02, 0x01}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x30, 0x00}, ParseResult::UnsupportedObject);
  expectFailure({0x40, 0x01, 0x32, 0xFF}, ParseResult::UnsupportedObject);

  const ReadingDelta triggered = expectSuccess({0x44, 0x01, 0x2A});
  CHECK(triggered.hasBattery && triggered.batteryPercent == 42);
}

void testVariableLengthAndRepeatedObjects() {
  const ReadingDelta result = expectSuccess({
      0x40, 0x53, 0x03, 0x01, 0x64, 0xFF,
      0x54, 0x00, 0x3B, 0x01, 0x03, 0xFE, 0x01, 0x2A});
  CHECK(result.hasBattery && result.batteryPercent == 42);
  CHECK(!result.hasPacketId);
  expectFailure({0x40, 0x01, 0x32, 0x53}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x54, 0x02, 0xFF}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x3B}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x3B, 0x00}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x3B, 0x01, 0x03}, ParseResult::Truncated);
  expectFailure({0x40, 0x01, 0x32, 0x3B, 0xE0, 0x00}, ParseResult::UnsupportedObject);

  const ReadingDelta repeated = expectSuccess(
      {0x40, 0x01, 0x0A, 0x01, 0x14, 0x03, 0x88, 0x13, 0x2E, 0x37});
  CHECK(repeated.hasBattery && repeated.batteryPercent == 20);
  CHECK(repeated.hasHumidity && repeated.humidityPercent == 55.0f);
}

void testDeterministicInputSweep() {
  uint32_t state = 0x9325C781;
  for (size_t iteration = 0; iteration < 20000; ++iteration) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    const size_t length = state % 32;
    std::vector<uint8_t> frame(length);
    for (size_t i = 0; i < length; ++i) {
      state ^= state << 13;
      state ^= state >> 17;
      state ^= state << 5;
      frame[i] = static_cast<uint8_t>(state);
    }
    if (length != 0) frame[0] = 0x40;
    ReadingDelta actual = sentinel();
    const ReadingDelta before = actual;
    const ParseResult result = sensor::parseBTHome(frame.data(), frame.size(), actual);
    if (result != ParseResult::Ok) checkEqual(actual, before);
  }
}

}  // namespace

int main() {
  testObservedFrames();
  testValuesAndBoundaries();
  testHeadersAndAtomicFailures();
  testVariableLengthAndRepeatedObjects();
  testDeterministicInputSweep();
  std::cout << "BTHome parser tests passed\n";
}
