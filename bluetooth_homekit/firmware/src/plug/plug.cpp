#include "plug.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>

#include <cstring>

#include "client.h"

namespace plug {
namespace {
constexpr char kNamespace[] = "room-plug";
constexpr char kTokenKey[] = "token";
SemaphoreHandle_t io = nullptr;
TaskHandle_t worker = nullptr;
portMUX_TYPE stateLock = portMUX_INITIALIZER_UNLOCKED;
Snapshot state{};
uint8_t token[16]{};

bool refresh(const bool *requested) {
  if (!io || xSemaphoreTake(io, pdMS_TO_TICKS(requested ? 900 : 0)) != pdTRUE) return false;
  bool actual = false;
  const bool ok = state.configured && WiFi.status() == WL_CONNECTED &&
                  exchangePower(token, requested, actual);
  portENTER_CRITICAL(&stateLock);
  state.online = ok;
  if (ok) {
    state.on = actual;
    state.updatedAt = millis();
  }
  portEXIT_CRITICAL(&stateLock);
  xSemaphoreGive(io);
  return ok && (!requested || *requested == actual);
}

void pollTask(void *) {
  for (;;) {
    refresh(nullptr);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(3000));
  }
}

int nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
}  // namespace

void begin() {
  io = xSemaphoreCreateMutex();
  if (!io) return;
  Preferences prefs;
  if (prefs.begin(kNamespace, false)) {
    bool loaded = prefs.getBytesLength(kTokenKey) == sizeof(token) &&
                  prefs.getBytes(kTokenKey, token, sizeof(token)) == sizeof(token);
    prefs.end();
    portENTER_CRITICAL(&stateLock);
    state.configured = loaded;
    portEXIT_CRITICAL(&stateLock);
  }
  if (xTaskCreate(pollTask, "plug", 6144, nullptr, 1, &worker) != pdPASS)
    Serial.println("Plug poller could not start");
}

Snapshot snapshot() {
  portENTER_CRITICAL(&stateLock);
  Snapshot copy = state;
  portEXIT_CRITICAL(&stateLock);
  if (WiFi.status() != WL_CONNECTED) copy.online = false;
  return copy;
}

bool setPower(bool on) { return refresh(&on); }

bool storeToken(const char *hex) {
  if (!io || !hex || std::strlen(hex) != 32) return false;
  uint8_t bytes[sizeof(token)];
  for (size_t i = 0; i < sizeof(bytes); ++i) {
    const int high = nibble(hex[2 * i]), low = nibble(hex[2 * i + 1]);
    if (high < 0 || low < 0) return false;
    bytes[i] = static_cast<uint8_t>((high << 4) | low);
  }
  if (xSemaphoreTake(io, pdMS_TO_TICKS(2500)) != pdTRUE) return false;
  Preferences prefs;
  const bool saved = prefs.begin(kNamespace, false) &&
                     prefs.putBytes(kTokenKey, bytes, sizeof(bytes)) == sizeof(bytes);
  prefs.end();
  if (saved) {
    std::memcpy(token, bytes, sizeof(token));
    portENTER_CRITICAL(&stateLock);
    state = {true, false, false, 0};
    portEXIT_CRITICAL(&stateLock);
  }
  xSemaphoreGive(io);
  if (saved && worker) xTaskNotifyGive(worker);
  return saved;
}
}  // namespace plug
