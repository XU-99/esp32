#pragma once

#include <stdint.h>

namespace plug {
constexpr char kName[] = "客厅灯";
constexpr char kAddress[] = "192.168.0.123";
constexpr uint32_t kDeviceId = 2277492036U;

struct Snapshot {
  bool configured;
  bool online;
  bool on;
  uint32_t updatedAt;
};

void begin();
Snapshot snapshot();
bool setPower(bool on);
bool storeToken(const char *hex);
}  // namespace plug
