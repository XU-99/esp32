#include "state.h"

#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>

namespace sensor {
namespace {
portMUX_TYPE stateMutex = portMUX_INITIALIZER_UNLOCKED;
Snapshot current;
}

void apply(const ReadingDelta &delta, int rssi, uint32_t now) {
  portENTER_CRITICAL(&stateMutex);
  current.rssi = rssi;
  current.receivedAt = now;
  current.packets++;
  current.encrypted = false;
  if (delta.hasTemperature) {
    current.hasTemperature = true;
    current.temperatureC = delta.temperatureC;
    current.temperatureAt = now;
  }
  if (delta.hasHumidity) {
    current.hasHumidity = true;
    current.humidityPercent = delta.humidityPercent;
    current.humidityAt = now;
  }
  if (delta.hasBattery) {
    current.hasBattery = true;
    current.batteryPercent = delta.batteryPercent;
    current.batteryAt = now;
  }
  if (delta.hasVoltage) {
    current.hasVoltage = true;
    current.voltageMv = delta.voltageMv;
  }
  portEXIT_CRITICAL(&stateMutex);
}

void reject(bool encrypted) {
  portENTER_CRITICAL(&stateMutex);
  current.rejected++;
  current.encrypted = encrypted;
  portEXIT_CRITICAL(&stateMutex);
}

Snapshot snapshot() {
  portENTER_CRITICAL(&stateMutex);
  const Snapshot copy = current;
  portEXIT_CRITICAL(&stateMutex);
  return copy;
}
}  // namespace sensor
