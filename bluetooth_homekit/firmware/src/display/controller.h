#pragma once

#include "display.h"

namespace display {
// Keep sensor freshness visible while the Wi-Fi setup portal is running.
bool startUpdater();
void updateNetwork(const NetworkView &view);
}  // namespace display
