#include <Arduino.h>
#include <WiFi.h>
#include <esp32-hal-rgb-led.h>
#include <esp_heap_caps.h>

#include "config.h"
#include "climate/climate.h"
#include "display/display.h"
#include "display/controller.h"
#include "homekit/accessory.h"
#include "network/server.h"
#include "plug/plug.h"
#include "sensor/receiver.h"
#include "sensor/state.h"

namespace {
bool servicesReady = false;
bool receiverReady = false;

void drawStatus() {
  network::setSetupActive(servicesReady && homekit::setupActive());
  const String address = WiFi.localIP().toString();
  const display::NetworkView network{
      WiFi.status() == WL_CONNECTED,
      servicesReady && homekit::paired(),
      servicesReady && homekit::setupActive(),
      address.c_str(),
      servicesReady ? homekit::pairingCode() : "",
      servicesReady ? homekit::setupSsid() : "",
      servicesReady ? homekit::setupPassword() : "",
      network::statusText()[0] ? network::statusText() :
          servicesReady ? homekit::statusText() : "Starting sensor"};
  display::updateNetwork(network);
}

void updateIndicator(const sensor::Snapshot &data) {
  if (!receiverReady || !data.fresh(millis())) {
    rgbLedWrite(38, 6, 2, 0);
  } else if (WiFi.status() != WL_CONNECTED) {
    rgbLedWrite(38, 0, 0, 5);
  } else {
    rgbLedWrite(38, 0, 4, 0);
  }
}

void report(const sensor::Snapshot &data) {
  const uint32_t now = millis();
  Serial.printf("SENSOR packets=%lu rejected=%lu temp=", static_cast<unsigned long>(data.packets),
                static_cast<unsigned long>(data.rejected));
  if (data.hasTemperature) Serial.printf("%.2f", data.temperatureC);
  else Serial.print("unknown");
  Serial.print(" humidity=");
  if (data.hasHumidity) Serial.printf("%.2f", data.humidityPercent);
  else Serial.print("unknown");
  Serial.print(" battery=");
  if (data.hasBattery) Serial.printf("%u", data.batteryPercent);
  else Serial.print("unknown");
  Serial.printf(" rssi=%d fresh=%u age_s=%lu encrypted=%u\n", data.rssi,
                data.fresh(now), static_cast<unsigned long>(data.packets ?
                    (now - data.receivedAt) / 1000 : 0), data.encrypted);
  Serial.printf("SYSTEM uptime_s=%lu heap=%u internal=%u largest=%u min_heap=%u psram=%u wifi=%u paired=%u\n",
                static_cast<unsigned long>(now / 1000), ESP.getFreeHeap(),
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                ESP.getMinFreeHeap(), ESP.getFreePsram(), WiFi.status() == WL_CONNECTED,
                homekit::paired());
}
}  // namespace

void setup() {
  Serial.begin(115200);
  const uint32_t started = millis();
  while (!Serial && millis() - started < 1500) delay(10);
  Serial.printf("\nRoom Climate %s\nChip=%s Flash=%u PSRAM=%u\n",
                config::kFirmwareVersion, ESP.getChipModel(),
                ESP.getFlashChipSize(), ESP.getPsramSize());
  display::begin();
  if (!display::startUpdater()) Serial.println("Display updater could not start");
  drawStatus();
  receiverReady = sensor::beginReceiver();
  Serial.printf("BLE receiver=%s target=%s %s\n", receiverReady ? "ready" : "failed",
                config::kSensorName, config::kSensorAddress);

  // Obtain real initial values when the sensor is nearby, without requiring it
  // to be present for network setup or HomeKit to start.
  const uint32_t firstScan = millis();
  while (receiverReady && millis() - firstScan < 15000) {
    const auto data = sensor::snapshot();
    if (data.fresh(millis()) && data.hasBattery) break;
    sensor::pollReceiver();
    delay(50);
  }
  plug::begin();
  climate::begin();
  servicesReady = true;
  homekit::begin(drawStatus);
  network::begin(drawStatus);
  drawStatus();
  report(sensor::snapshot());
  Serial.println("ROOM_CLIMATE_READY");
}

void loop() {
  sensor::pollReceiver();
  homekit::poll();
  network::poll();
  static uint32_t displayedAt = 0;
  static uint32_t reportedAt = 0;
  const uint32_t now = millis();
  if (now - displayedAt >= 1000) {
    displayedAt = now;
    drawStatus();
    updateIndicator(sensor::snapshot());
  }
  if (now - reportedAt >= 10000) {
    reportedAt = now;
    report(sensor::snapshot());
  }
  delay(5);
}
