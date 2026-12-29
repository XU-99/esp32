#pragma once

#include <Arduino.h>
#include <Wire.h>

#include <cstddef>
#include <cstdint>

namespace imu_matrix {
namespace imu {

struct RawVector3 {
  std::int16_t x = 0;
  std::int16_t y = 0;
  std::int16_t z = 0;
};

struct Vector3 {
  float x = 0;
  float y = 0;
  float z = 0;
};

struct Status {
  std::uint8_t status0 = 0;
  std::uint8_t status1 = 0;

  bool accelReady() const { return (status0 & 0x01) != 0; }
  bool gyroReady() const { return (status0 & 0x02) != 0; }
};

struct Sample {
  RawVector3 accelRaw;
  RawVector3 gyroRaw;
  Vector3 accelG;
  Vector3 gyroDps;
  std::int16_t temperatureRaw = 0;
  float temperatureC = 0;
  // Sensor sample counter (24 bits, wraps); this is not a clock in milliseconds.
  std::uint32_t sensorTimestamp = 0;
  std::uint32_t capturedAtMs = 0;
  std::uint8_t status0 = 0;
  std::uint8_t status1 = 0;
};

enum class ReadResult {
  SampleReady,
  NotReady,
  SampleChanged,
  Error,
};

// Minimal polling driver for the board's QMI8658C. Not thread-safe: the caller
// must serialize access to this driver and to its TwoWire bus.
class Qmi8658 {
 public:
  // Initializes this board's I2C pins at 100 kHz and a 20 ms bus timeout.
  // Resets the IMU, probes both documented addresses, verifies identity and
  // configuration readback, then enables +/-4 g and +/-512 dps at 117.5 Hz.
  // Startup waits cover reset, gyro startup, and filter settling only.
  bool begin(TwoWire& bus = Wire);

  // Nonblocking with respect to sensor readiness (I2C itself is bounded by the
  // bus timeout). Only SampleReady modifies output. A changed sample counter
  // during the burst causes SampleChanged; the caller can retry next loop.
  ReadResult read(Sample& output);
  bool readStatus(Status& output);

  bool initialized() const { return initialized_; }
  std::uint8_t address() const { return address_; }
  std::uint8_t whoAmI() const { return whoAmI_; }
  std::uint8_t revisionId() const { return revisionId_; }
  const char* lastError() const { return lastError_; }

 private:
  bool writeRegister(std::uint8_t reg, std::uint8_t value);
  bool readRegisters(std::uint8_t reg, std::uint8_t* data,
                     std::size_t length);
  bool verifyRegister(std::uint8_t reg, std::uint8_t expected,
                      std::uint8_t mask = 0xFF);

  TwoWire* bus_ = nullptr;
  bool initialized_ = false;
  bool haveLastTimestamp_ = false;
  std::uint32_t lastTimestamp_ = 0;
  std::uint8_t address_ = 0;
  std::uint8_t whoAmI_ = 0;
  std::uint8_t revisionId_ = 0;
  const char* lastError_ = "IMU not initialized";
};

}  // namespace imu
}  // namespace imu_matrix
