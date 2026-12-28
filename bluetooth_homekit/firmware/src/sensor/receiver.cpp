#include "receiver.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <esp_heap_caps.h>

#include "../config.h"
#include "state.h"

namespace sensor {
namespace {
NimBLEScan *scanner = nullptr;
const NimBLEAddress target(config::kSensorAddress, BLE_ADDR_PUBLIC);
const NimBLEUUID service(static_cast<uint16_t>(0xFCD2));

class ScanCallbacks final : public NimBLEScanCallbacks {
  uint32_t lastReport = 0;

  void onResult(const NimBLEAdvertisedDevice *device) override {
    if (device->getAddress() != target) return;
    const std::string payload = device->getServiceData(service);
    if (payload.empty()) return;
    ReadingDelta delta;
    const auto result = parseBTHome(
        reinterpret_cast<const uint8_t *>(payload.data()), payload.size(), delta);
    if (result != ParseResult::Ok) {
      reject(result == ParseResult::Encrypted);
      return;
    }
    // The selected thermometer's supported range is narrower than the wire type.
    if (delta.hasTemperature &&
        (delta.temperatureC < -40 || delta.temperatureC > 85)) {
      reject(false);
      return;
    }
    apply(delta, device->getRSSI(), millis());
    // A sparse radio-side summary remains available during initial Wi-Fi setup,
    // when the provisioning library is waiting in the main task.
    if (delta.hasTemperature && delta.hasHumidity &&
        (lastReport == 0 || millis() - lastReport >= 10000)) {
      lastReport = millis();
      Serial.printf("BLE_SAMPLE temp=%.2f humidity=%.2f rssi=%d internal=%u\n",
                    delta.temperatureC, delta.humidityPercent, device->getRSSI(),
                    heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    }
  }
} callbacks;
}

bool beginReceiver() {
  if (!NimBLEDevice::init("")) return false;
  scanner = NimBLEDevice::getScan();
  scanner->setScanCallbacks(&callbacks, true);
  scanner->setActiveScan(false);
  scanner->setInterval(config::kScanIntervalMs);
  scanner->setWindow(config::kScanWindowMs);
  scanner->setDuplicateFilter(0);
  scanner->setMaxResults(0);
  return scanner->start(config::kScanDurationMs, false, true);
}

void pollReceiver() {
  static uint32_t lastAttempt = 0;
  if (scanner && !scanner->isScanning() && millis() - lastAttempt >= 1000) {
    lastAttempt = millis();
    if (!scanner->start(config::kScanDurationMs, false, true)) {
      Serial.println("BLE scan restart pending");
    }
  }
}
}  // namespace sensor
