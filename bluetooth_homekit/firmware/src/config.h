#pragma once

namespace config {
constexpr char kSensorAddress[] = "a4:c1:38:33:28:ef";
constexpr char kSensorName[] = "BTH_3328EF";
constexpr char kFirmwareVersion[] = "1.3.1";
constexpr unsigned kScanIntervalMs = 100;
constexpr unsigned kScanWindowMs = 50;
constexpr unsigned kScanDurationMs = 0;  // Continuous, including during Wi-Fi setup.
}  // namespace config
