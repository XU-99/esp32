#pragma once

#include <stdint.h>

#include "../plug/plug.h"
#include "../sensor/state.h"

namespace display {

struct NetworkView {
  bool wifiConnected;
  bool paired;
  bool setupActive;
  const char *address;
  const char *pairingCode;
  const char *setupSsid;
  const char *setupPassword;
  const char *statusText;
};

void begin();
void render(const sensor::Snapshot &snapshot, const plug::Snapshot &lamp,
            const NetworkView &network, uint32_t now);

}  // namespace display
