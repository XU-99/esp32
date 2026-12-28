#include "climate.h"

#include <Arduino.h>
#include <WiFi.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../protocol/miio.h"

namespace climate {
namespace {
constexpr const char *kModes[] = {"auto", "cool", "dry", "heat", "wind"};
constexpr const char *kFans[] = {"auto_fan", "small_fan", "medium_fan", "large_fan"};
constexpr const char *kPower[] = {"off", "on"};
constexpr uint32_t kFreshMs = 15000;
Endpoint devices[kCount]{};
Snapshot states[kCount];
portMUX_TYPE stateLock = portMUX_INITIALIZER_UNLOCKED;
SemaphoreHandle_t io = nullptr;
std::atomic<unsigned> writers{0};

const cJSON *field(const cJSON *object, const char *key) {
  return cJSON_GetObjectItemCaseSensitive(object, key);
}

template <size_t N>
int choice(const cJSON *value, const char *const (&options)[N]) {
  const char *text = cJSON_GetStringValue(value);
  if (text) {
    for (size_t i = 0; i < N; ++i)
      if (std::strcmp(text, options[i]) == 0) return i;
  }
  return -1;
}

int integer(const cJSON *value, int min, int max) {
  const double n = cJSON_GetNumberValue(value);
  return n >= min && n <= max && n == std::floor(n) ? static_cast<int>(n) : -1;
}

bool readAc(miio::Session &session, Snapshot &state) {
  auto rows = session.call("get_prop",
      "[\"power\",\"mode\",\"tar_temp\",\"fan_level\",\"ver_swing\",\"load_power\"]");
  if (!cJSON_IsArray(rows.get()) || cJSON_GetArraySize(rows.get()) != 6) return false;
  const auto item = [&](int i) { return cJSON_GetArrayItem(rows.get(), i); };
  const int power = choice(item(0), kPower);
  if (power < 0) return false;
  state.on = power;
  state.mode = choice(item(1), kModes);
  state.target = integer(item(2), 16, 30);
  state.fan = choice(item(3), kFans);
  state.swing = choice(item(4), kPower);
  const double watts = cJSON_GetNumberValue(item(5));
  if (std::isfinite(watts) && watts >= 0 && watts <= 10000) state.watts = watts;
  return true;
}

bool acSetter(miio::Session &session, const char *method, const char *text, int number = 0) {
  char params[24];
  if (text) std::snprintf(params, sizeof(params), "[\"%s\"]", text);
  else std::snprintf(params, sizeof(params), "[%d]", number);
  auto rows = session.call(method, params);
  const char *ack = cJSON_GetStringValue(cJSON_GetArrayItem(rows.get(), 0));
  return cJSON_IsArray(rows.get()) && cJSON_GetArraySize(rows.get()) == 1 &&
         ack && std::strcmp(ack, "ok") == 0;
}

bool writeAc(miio::Session &session, const Command &c) {
  return (c.power != 1 || acSetter(session, "set_power", "on")) &&
         (c.mode < 0 || acSetter(session, "set_mode", kModes[c.mode])) &&
         (c.target < 0 || acSetter(session, "set_tar_temp", nullptr, c.target)) &&
         (c.fan < 0 || acSetter(session, "set_fan_level", kFans[c.fan])) &&
         (c.swing < 0 || acSetter(session, "set_ver_swing", kPower[c.swing])) &&
         (c.power != 0 || acSetter(session, "set_power", "off"));
}

const cJSON *heaterRow(const cJSON *rows, int service, int property) {
  const cJSON *row = nullptr;
  cJSON_ArrayForEach(row, rows) {
    if (cJSON_GetNumberValue(field(row, "siid")) == service &&
        cJSON_GetNumberValue(field(row, "piid")) == property &&
        cJSON_GetNumberValue(field(row, "code")) == 0) return row;
  }
  return nullptr;
}

bool heaterProperties(miio::Session &session, uint32_t did, const Command *write, Snapshot &state) {
  struct Property { int service, property, value; };
  const Property props[] = {{2, 1, write ? write->power : -1}, {2, 3, -1},
                            {2, 5, write ? write->target : -1}, {2, 6, write ? write->level : -1},
                            {4, 7, -1}};
  char params[320] = "[";
  size_t used = 1;
  for (const auto &p : props) {
    if (write && p.value < 0) continue;
    char value[20] = "";
    if (write && p.property == 1) std::strcpy(value, p.value ? ",\"value\":true" : ",\"value\":false");
    else if (write) std::snprintf(value, sizeof(value), ",\"value\":%d", p.value);
    int n = std::snprintf(params + used, sizeof(params) - used,
        "%s{\"did\":\"%lu\",\"siid\":%d,\"piid\":%d%s}", used > 1 ? "," : "",
        static_cast<unsigned long>(did), p.service, p.property, value);
    if (n < 0 || static_cast<size_t>(n) + 2 > sizeof(params) - used) return false;
    used += n;
  }
  std::strcpy(params + used, "]");
  auto rows = session.call(write ? "set_properties" : "get_properties", params);
  if (!cJSON_IsArray(rows.get())) return false;
  if (write) {
    for (const auto &p : props) {
      if (p.value >= 0 && !heaterRow(rows.get(), p.service, p.property)) return false;
    }
    return true;
  }
  const auto value = [&](int s, int p) { return field(heaterRow(rows.get(), s, p), "value"); };
  const auto *on = value(2, 1);
  const int status = integer(value(2, 3), 1, 2);
  if (!cJSON_IsBool(on) || status < 0) return false;
  state.on = cJSON_IsTrue(on);
  state.mode = Heat;
  state.heating = state.on && status == 2;
  state.target = integer(value(2, 5), 16, 28);
  state.level = integer(value(2, 6), 0, 2);
  const double room = cJSON_GetNumberValue(value(4, 7));
  if (std::isfinite(room) && room >= -40 && room <= 100) state.room = room;
  return true;
}

bool matches(const Command &c, const Snapshot &s) {
  return (c.power < 0 || c.power == s.on) && (c.mode < 0 || c.mode == s.mode) &&
         (c.target < 0 || c.target == s.target) && (c.fan < 0 || c.fan == s.fan) &&
         (c.swing < 0 || c.swing == s.swing) && (c.level < 0 || c.level == s.level);
}

bool refresh(unsigned index, const Command *command) {
  const Endpoint &device = devices[index];
  if (!device.did || !device.address[0]) return false;
  Snapshot next;
  next.room = next.watts = NAN;
  next.configured = true;
  bool written = false;
  if (WiFi.status() == WL_CONNECTED) {
    miio::Session session(device.address, device.did, device.token);
    if (session.ready()) {
      written = !command || (index == kHeater
          ? heaterProperties(session, device.did, command, next) : writeAc(session, *command));
      // Even a failed batch may already have changed the first properties.
      next.online = index == kHeater ? heaterProperties(session, device.did, nullptr, next)
                                     : readAc(session, next);
    }
  }
  next.updatedAt = millis();
  portENTER_CRITICAL(&stateLock);
  if (next.online) states[index] = next;
  else states[index].online = false;
  portEXIT_CRITICAL(&stateLock);
  return written && next.online && (!command || matches(*command, next));
}

void pollTask(void *) {
  unsigned index = 0;
  for (;;) {
    if (!writers.load() && xSemaphoreTake(io, 0) == pdTRUE) {
      refresh(index, nullptr);
      xSemaphoreGive(io);
      index = (index + 1) % kCount;
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
}  // namespace

void begin() {
  if (io) return;
  io = xSemaphoreCreateMutex();
  if (!io) return;
  loadEndpoints(devices);
  portENTER_CRITICAL(&stateLock);
  for (unsigned i = 0; i < kCount; ++i) {
    states[i].configured = devices[i].did && devices[i].address[0];
    states[i].room = states[i].watts = NAN;
  }
  portEXIT_CRITICAL(&stateLock);
  if (xTaskCreate(pollTask, "climate", 6144, nullptr, 1, nullptr) != pdPASS)
    Serial.println("Climate poller could not start");
}

Snapshot snapshot(unsigned index) {
  if (index >= kCount) return {};
  portENTER_CRITICAL(&stateLock);
  Snapshot copy = states[index];
  portEXIT_CRITICAL(&stateLock);
  if (WiFi.status() != WL_CONNECTED || millis() - copy.updatedAt >= kFreshMs) copy.online = false;
  return copy;
}

bool valid(unsigned index, const Command &c) {
  if (index >= kCount || c.power < -1 || c.power > 1 ||
      (c.target != -1 && (c.target < 16 || c.target > (index == kHeater ? 28 : 30))))
    return false;
  if (index == kHeater) {
    return c.mode == -1 && c.fan == -1 && c.swing == -1 && c.level >= -1 && c.level <= 2 &&
           (c.power >= 0 || c.target >= 0 || c.level >= 0);
  }
  return c.mode >= -1 && c.mode <= Fan && c.fan >= -1 && c.fan <= 3 &&
         c.swing >= -1 && c.swing <= 1 && c.level == -1 &&
         (c.power >= 0 || c.mode >= 0 || c.target >= 0 || c.fan >= 0 || c.swing >= 0);
}

bool apply(unsigned index, const Command &command) {
  if (!io || !valid(index, command)) return false;
  ++writers;
  const bool acquired = xSemaphoreTake(io, pdMS_TO_TICKS(1600)) == pdTRUE;
  --writers;
  if (!acquired) return false;
  const bool ok = refresh(index, &command);
  xSemaphoreGive(io);
  return ok;
}
}  // namespace climate
