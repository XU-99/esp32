#pragma once

#include <cstdint>

// Waveshare ESP32-S3-Matrix only. Sources: ../../../docs/hardware.md.
namespace imu_matrix {
namespace board {

constexpr int kMatrixDataPin = 14;
constexpr int kMatrixWidth = 8;
constexpr int kMatrixHeight = 8;
constexpr int kMatrixLedCount = kMatrixWidth * kMatrixHeight;

constexpr int kImuSdaPin = 11;
constexpr int kImuSclPin = 12;
constexpr int kImuInterrupt1Pin = 10;
constexpr int kImuInterrupt2Pin = 13;

// Newer QMI8658C documentation specifies 0x6B for SA0 low.
// Probe both addresses and verify WHO_AM_I; see hardware.md for the discrepancy.
constexpr std::uint8_t kImuPrimaryAddress = 0x6B;
constexpr std::uint8_t kImuAlternateAddress = 0x6A;
constexpr std::uint8_t kImuWhoAmIRegister = 0x00;
constexpr std::uint8_t kImuWhoAmIExpected = 0x05;

constexpr int kBootButtonPin = 0;  // Active low; also a boot strapping pin.
constexpr int kUsbDmPin = 19;
constexpr int kUsbDpPin = 20;
constexpr int kUartTxPin = 43;
constexpr int kUartRxPin = 44;

}  // namespace board
}  // namespace imu_matrix
