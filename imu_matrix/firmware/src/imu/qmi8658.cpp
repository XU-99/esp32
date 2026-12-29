#include "qmi8658.h"

#include "../board/board_config.h"

namespace imu_matrix {
namespace imu {
namespace {

// QMI8658C datasheet rev 0.9: Tables 26, 28, 29, 31 and section 7.2.
constexpr std::uint8_t kRevisionRegister = 0x01;
constexpr std::uint8_t kCtrl1 = 0x02;
constexpr std::uint8_t kCtrl2 = 0x03;
constexpr std::uint8_t kCtrl3 = 0x04;
constexpr std::uint8_t kCtrl5 = 0x06;
constexpr std::uint8_t kCtrl6 = 0x07;
constexpr std::uint8_t kCtrl7 = 0x08;
constexpr std::uint8_t kCtrl8 = 0x09;
constexpr std::uint8_t kStatus0 = 0x2E;
constexpr std::uint8_t kTimestamp = 0x30;
constexpr std::uint8_t kReset = 0x60;

constexpr std::uint8_t kInterface = 0x40;  // Auto-increment, little endian.
constexpr std::uint8_t kAccelConfig = 0x16;  // +/-4 g, ODR setting 6.
constexpr std::uint8_t kGyroConfig = 0x56;   // +/-512 dps, ODR setting 6.
// Both LPFs enabled, mode 3: bandwidth 13.37% of ODR (~15.7 Hz).
constexpr std::uint8_t kFilterConfig = 0x77;
constexpr std::uint8_t kSensorsEnabled = 0x03;  // Async accel + gyro, no AE.
constexpr unsigned long kResetWaitMs = 150;
// Gyro wakeup ~60 ms plus 3 / 117.5 Hz filter settling (~26 ms).
constexpr unsigned long kSensorSettleMs = 100;

std::int16_t signedLittleEndian(const std::uint8_t* bytes) {
  const std::uint16_t raw = static_cast<std::uint16_t>(bytes[0]) |
                            (static_cast<std::uint16_t>(bytes[1]) << 8);
  const std::int32_t value = (raw & 0x8000) != 0
                                ? static_cast<std::int32_t>(raw) - 65536
                                : static_cast<std::int32_t>(raw);
  return static_cast<std::int16_t>(value);
}

std::uint32_t sampleCounter(const std::uint8_t* bytes) {
  return static_cast<std::uint32_t>(bytes[0]) |
         (static_cast<std::uint32_t>(bytes[1]) << 8) |
         (static_cast<std::uint32_t>(bytes[2]) << 16);
}

RawVector3 rawVector(const std::uint8_t* bytes) {
  RawVector3 value;
  value.x = signedLittleEndian(bytes);
  value.y = signedLittleEndian(bytes + 2);
  value.z = signedLittleEndian(bytes + 4);
  return value;
}

Vector3 scaledVector(const RawVector3& raw, float scale) {
  Vector3 value;
  value.x = raw.x * scale;
  value.y = raw.y * scale;
  value.z = raw.z * scale;
  return value;
}

}  // namespace

bool Qmi8658::begin(TwoWire& bus) {
  initialized_ = false;
  haveLastTimestamp_ = false;
  address_ = 0;
  whoAmI_ = 0;
  revisionId_ = 0;
  bus_ = &bus;
  if (!bus_->begin(board::kImuSdaPin, board::kImuSclPin, 100000)) {
    lastError_ = "Cannot initialize IMU I2C bus";
    return false;
  }
  bus_->setTimeOut(20);

  // Honor power-up time even when begin() runs immediately after MCU startup.
  const unsigned long uptime = millis();
  if (uptime < kResetWaitMs) {
    delay(kResetWaitMs - uptime);
  }

  const std::uint8_t candidates[] = {board::kImuPrimaryAddress,
                                    board::kImuAlternateAddress};
  for (std::uint8_t candidate : candidates) {
    address_ = candidate;
    std::uint8_t identity = 0;
    if (readRegisters(board::kImuWhoAmIRegister, &identity, 1) &&
        identity == board::kImuWhoAmIExpected) {
      whoAmI_ = identity;
      break;
    }
  }
  if (whoAmI_ != board::kImuWhoAmIExpected) {
    address_ = 0;
    lastError_ = "No QMI8658 with WHO_AM_I=0x05 at 0x6B or 0x6A";
    return false;
  }

  if (!writeRegister(kReset, 0xB0)) {
    return false;
  }
  delay(kResetWaitMs);
  if (!readRegisters(board::kImuWhoAmIRegister, &whoAmI_, 1) ||
      whoAmI_ != board::kImuWhoAmIExpected) {
    lastError_ = "IMU identity check failed after reset";
    return false;
  }
  if (!readRegisters(kRevisionRegister, &revisionId_, 1)) {
    return false;
  }

  // Configure while sensors are disabled. No FIFO, sync locking, motion
  // detection, or on-chip attitude engine is used by this polling driver.
  if (!writeRegister(kCtrl7, 0x00) ||
      !writeRegister(kCtrl1, kInterface) ||
      !writeRegister(kCtrl2, kAccelConfig) ||
      !writeRegister(kCtrl3, kGyroConfig) ||
      !writeRegister(kCtrl5, kFilterConfig) ||
      !writeRegister(kCtrl6, 0x00) ||
      !writeRegister(kCtrl8, 0x00) ||
      !writeRegister(kCtrl7, kSensorsEnabled)) {
    return false;
  }

  if (!verifyRegister(kCtrl1, kInterface, 0x61) ||
      !verifyRegister(kCtrl2, kAccelConfig) ||
      !verifyRegister(kCtrl3, kGyroConfig) ||
      !verifyRegister(kCtrl5, kFilterConfig) ||
      !verifyRegister(kCtrl7, kSensorsEnabled)) {
    return false;
  }
  delay(kSensorSettleMs);
  initialized_ = true;
  lastError_ = "none";
  return true;
}

bool Qmi8658::readStatus(Status& output) {
  if (!initialized_) {
    lastError_ = "IMU not initialized";
    return false;
  }
  std::uint8_t bytes[2];
  if (!readRegisters(kStatus0, bytes, sizeof(bytes))) {
    return false;
  }
  Status status;
  status.status0 = bytes[0];
  status.status1 = bytes[1];
  output = status;
  lastError_ = "none";
  return true;
}

ReadResult Qmi8658::read(Sample& output) {
  Status status;
  if (!readStatus(status)) {
    return ReadResult::Error;
  }
  if (!status.accelReady() || !status.gyroReady()) {
    return ReadResult::NotReady;
  }

  // One burst: timestamp (3), temperature (2), accel (6), gyro (6).
  // Async registers can update during I2C. Reject the read if the sensor sample
  // counter changes; do not claim the chip's optional sync lock is enabled.
  std::uint8_t bytes[17];
  std::uint8_t after[3];
  if (!readRegisters(kTimestamp, bytes, sizeof(bytes)) ||
      !readRegisters(kTimestamp, after, sizeof(after))) {
    return ReadResult::Error;
  }
  const std::uint32_t timestamp = sampleCounter(bytes);
  if (timestamp != sampleCounter(after)) {
    return ReadResult::SampleChanged;
  }
  if (haveLastTimestamp_ && timestamp == lastTimestamp_) {
    return ReadResult::NotReady;
  }

  Sample sample;
  sample.sensorTimestamp = timestamp;
  sample.capturedAtMs = millis();
  sample.temperatureRaw = signedLittleEndian(bytes + 3);
  // Rev 0.9 section 3.8 and Table 29: signed temperature, 256 LSB / degree C.
  // This is die temperature (8 Hz refresh), not ambient temperature.
  sample.temperatureC = sample.temperatureRaw / 256.0f;
  sample.accelRaw = rawVector(bytes + 5);
  sample.gyroRaw = rawVector(bytes + 11);
  sample.accelG = scaledVector(sample.accelRaw, 4.0f / 32768.0f);
  sample.gyroDps = scaledVector(sample.gyroRaw, 512.0f / 32768.0f);
  sample.status0 = status.status0;
  sample.status1 = status.status1;
  output = sample;
  lastTimestamp_ = timestamp;
  haveLastTimestamp_ = true;
  lastError_ = "none";
  return ReadResult::SampleReady;
}

bool Qmi8658::writeRegister(std::uint8_t reg, std::uint8_t value) {
  bus_->beginTransmission(address_);
  if (bus_->write(reg) != 1 || bus_->write(value) != 1) {
    bus_->endTransmission(true);
    lastError_ = "Cannot buffer IMU I2C register write";
    return false;
  }
  if (bus_->endTransmission(true) != 0) {
    lastError_ = "IMU I2C register write failed";
    return false;
  }
  return true;
}

bool Qmi8658::readRegisters(std::uint8_t reg, std::uint8_t* data,
                          std::size_t length) {
  bus_->beginTransmission(address_);
  if (bus_->write(reg) != 1) {
    bus_->endTransmission(true);
    lastError_ = "Cannot buffer IMU I2C register address";
    return false;
  }
  if (bus_->endTransmission(false) != 0) {
    lastError_ = "IMU I2C register addressing failed";
    return false;
  }
  const std::size_t received = bus_->requestFrom(address_, length, true);
  if (received != length || bus_->available() < static_cast<int>(length)) {
    while (bus_->available() > 0) {
      bus_->read();
    }
    lastError_ = "IMU I2C read returned fewer bytes than requested";
    return false;
  }
  for (std::size_t index = 0; index < length; ++index) {
    const int value = bus_->read();
    if (value < 0) {
      lastError_ = "IMU I2C receive buffer ended unexpectedly";
      return false;
    }
    data[index] = static_cast<std::uint8_t>(value);
  }
  return true;
}

bool Qmi8658::verifyRegister(std::uint8_t reg, std::uint8_t expected,
                           std::uint8_t mask) {
  std::uint8_t actual = 0;
  if (!readRegisters(reg, &actual, 1)) {
    return false;
  }
  if ((actual & mask) != (expected & mask)) {
    lastError_ = "IMU configuration readback mismatch";
    return false;
  }
  return true;
}

}  // namespace imu
}  // namespace imu_matrix
