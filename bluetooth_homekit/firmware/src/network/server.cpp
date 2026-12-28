#include "server.h"

#include <Arduino.h>
#include <Update.h>
#include <WiFi.h>
#include <cJSON.h>
#include <esp_app_format.h>
#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <esp_random.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../config.h"
#include "../climate/climate.h"
#include "../homekit/accessory.h"
#include "../plug/plug.h"
#include "../sensor/state.h"
#include "pages.h"

namespace network {
namespace {
// Every compatible application contains this marker. It prevents accidentally
// selecting a different project's image, and is not a cryptographic signature.
constexpr char kImageIdentity[] = "room-climate:esp32-s3-lcd-1.47:app3m:v1";
httpd_handle_t server = nullptr;
char token[33] = "";
char updateStatus[28] = "";  // Formatted and read only by the Arduino loop task.
bool configured = false;
uint32_t lastStartAttempt = 0;
std::atomic<bool> paired{false};
std::atomic<bool> setupActive{false};
std::atomic<int> progress{-1};
std::atomic<uint32_t> restartAt{0};
void (*statusCallback)() = nullptr;

void headers(httpd_req_t *request, const char *type) {
  httpd_resp_set_type(request, type);
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  httpd_resp_set_hdr(request, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(request, "X-Frame-Options", "DENY");
  httpd_resp_set_hdr(request, "Referrer-Policy", "no-referrer");
  httpd_resp_set_hdr(request, "Content-Security-Policy",
      "default-src 'self'; script-src 'self' 'unsafe-inline'; "
      "style-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'");
}

esp_err_t reply(httpd_req_t *request, const char *status, bool ok, const char *message) {
  char body[256];
  std::snprintf(body, sizeof(body), "{\"ok\":%s,\"message\":\"%s\"}", ok ? "true" : "false", message);
  headers(request, "application/json; charset=utf-8");
  httpd_resp_set_status(request, status);
  httpd_resp_set_hdr(request, "Connection", "close");
  const esp_err_t result = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
  // Close rejected requests without buffering or consuming an untrusted body.
  return ok ? result : ESP_FAIL;
}

bool headerEquals(httpd_req_t *request, const char *name, const char *expected) {
  char value[80];
  const size_t length = httpd_req_get_hdr_value_len(request, name);
  if (length == 0 || length >= sizeof(value) || length != std::strlen(expected)) return false;
  if (httpd_req_get_hdr_value_str(request, name, value, sizeof(value)) != ESP_OK) return false;
  unsigned difference = 0;
  for (size_t i = 0; i < length; ++i) difference |= value[i] ^ expected[i];
  return difference == 0;
}

esp_err_t rejectRequest(httpd_req_t *request, const char *status, const char *message) {
  // Drain small rejected bodies so closing the socket does not discard the
  // error response with a TCP reset. Large bodies are never buffered or awaited.
  if (request->content_len <= 4096) {
    char discard[256];
    size_t left = request->content_len;
    while (left) {
      const int count = httpd_req_recv(request, discard, left < sizeof(discard) ? left : sizeof(discard));
      if (count <= 0) break;
      left -= count;
    }
  }
  return reply(request, status, false, message);
}

esp_err_t statusPage(httpd_req_t *request) {
  if (setupActive.load()) return reply(request, "503 Service Unavailable", false, "设备正在配网");
  headers(request, "text/html; charset=utf-8");
  return httpd_resp_send(request, pages::kStatus, sizeof(pages::kStatus) - 1);
}

esp_err_t updatePage(httpd_req_t *request) {
  if (setupActive.load()) return reply(request, "503 Service Unavailable", false, "设备正在配网");
  headers(request, "text/html; charset=utf-8");
  String page(pages::kUpdate);
  page.replace("%UPDATE_TOKEN%", token);
  return httpd_resp_send(request, page.c_str(), page.length());
}

bool climateStatus(unsigned id, char *out, size_t capacity) {
  const auto state = climate::snapshot(id);
  const bool heater = id == climate::kHeater;
  cJSON *row = cJSON_CreateObject();
  if (!row) return false;
  auto number = [&](const char *key, double value, bool valid) {
    return state.online && valid ? cJSON_AddNumberToObject(row, key, value) : cJSON_AddNullToObject(row, key);
  };
  auto flag = [&](const char *key, bool value) {
    return state.online ? cJSON_AddBoolToObject(row, key, value) : cJSON_AddNullToObject(row, key);
  };
  bool ok = cJSON_AddNumberToObject(row, "id", id) &&
            cJSON_AddStringToObject(row, "name", climate::name(id)) &&
            cJSON_AddStringToObject(row, "type", heater ? "heater" : "ac") &&
            cJSON_AddBoolToObject(row, "configured", state.configured) &&
            cJSON_AddBoolToObject(row, "online", state.online) && flag("on", state.on) &&
            number("target", state.target, state.target >= 16);
  if (heater) {
    ok = ok && number("level", state.level, state.level >= 0) &&
         number("room_c", state.room, std::isfinite(state.room)) && flag("heating", state.heating);
  } else {
    ok = ok && number("mode", state.mode, state.mode >= 0) && number("fan", state.fan, state.fan >= 0) &&
         number("swing", state.swing, state.swing >= 0) && number("watts", state.watts, std::isfinite(state.watts));
  }
  ok = ok && cJSON_PrintPreallocated(row, out, capacity, false);
  cJSON_Delete(row);
  return ok;
}

esp_err_t sendStatus(httpd_req_t *request) {
  if (setupActive.load()) return reply(request, "503 Service Unavailable", false, "设备正在配网");
  headers(request, "application/json; charset=utf-8");
  const auto reading = sensor::snapshot();
  const auto lamp = plug::snapshot();
  const uint32_t now = millis();
  char temperature[20] = "null", humidity[20] = "null", battery[12] = "null";
  char age[16] = "null", rssi[12] = "null";
  if (reading.hasTemperature) std::snprintf(temperature, sizeof(temperature), "%.2f", reading.temperatureC);
  if (reading.hasHumidity) std::snprintf(humidity, sizeof(humidity), "%.2f", reading.humidityPercent);
  if (reading.hasBattery) std::snprintf(battery, sizeof(battery), "%u", reading.batteryPercent);
  if (reading.packets) {
    std::snprintf(age, sizeof(age), "%lu", static_cast<unsigned long>((now - reading.receivedAt) / 1000));
    std::snprintf(rssi, sizeof(rssi), "%d", reading.rssi);
  }
  char lampAge[16] = "null";
  if (lamp.updatedAt) std::snprintf(lampAge, sizeof(lampAge), "%lu", static_cast<unsigned long>((now - lamp.updatedAt) / 1000));
  const auto *partition = esp_ota_get_running_partition();
  char body[2048];
  const int length = std::snprintf(body, sizeof(body),
      "{\"temperature_c\":%s,\"humidity_percent\":%s,\"battery_percent\":%s,"
      "\"temperature_fresh\":%s,\"humidity_fresh\":%s,\"battery_fresh\":%s,"
      "\"sensor_rssi\":%s,\"sensor_age_s\":%s,\"packets\":%lu,\"rejected\":%lu,"
      "\"lamp\":{\"name\":\"%s\",\"configured\":%s,\"online\":%s,\"on\":%s,\"age_s\":%s,\"ip\":\"%s\",\"did\":%lu},"
      "\"wifi_connected\":%s,\"wifi_rssi\":%d,\"ip\":\"%s\",\"mac\":\"%s\","
      "\"paired\":%s,\"uptime_s\":%lu,\"firmware\":\"%s\",\"firmware_id\":\"%s\","
      "\"free_internal\":%u,\"free_psram\":%u,\"partition\":\"%s\",\"climates\":[",
      temperature, humidity, battery,
      reading.temperatureFresh(now) ? "true" : "false",
      reading.humidityFresh(now) ? "true" : "false", reading.batteryFresh(now) ? "true" : "false",
      rssi, age, static_cast<unsigned long>(reading.packets), static_cast<unsigned long>(reading.rejected),
      plug::kName, lamp.configured ? "true" : "false", lamp.online ? "true" : "false",
      lamp.online ? (lamp.on ? "true" : "false") : "null", lampAge,
      plug::kAddress, static_cast<unsigned long>(plug::kDeviceId),
      WiFi.status() == WL_CONNECTED ? "true" : "false", WiFi.RSSI(),
      WiFi.localIP().toString().c_str(), WiFi.macAddress().c_str(),
      paired.load() ? "true" : "false", static_cast<unsigned long>(now / 1000),
      config::kFirmwareVersion, kImageIdentity,
      heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), ESP.getFreePsram(),
      partition ? partition->label : "unknown");
  if (length < 0 || static_cast<size_t>(length) >= sizeof(body)) return ESP_FAIL;
  size_t used = length;
  for (unsigned id = 0; id < climate::kCount; ++id) {
    if (id) body[used++] = ',';
    if (!climateStatus(id, body + used, sizeof(body) - used)) return ESP_FAIL;
    used += std::strlen(body + used);
  }
  if (sizeof(body) - used < 2) return ESP_FAIL;
  std::memcpy(body + used, "]}", 2);
  return httpd_resp_send(request, body, used + 2);
}

esp_err_t setLampPower(httpd_req_t *request) {
  if (setupActive.load() || restartAt.load()) {
    return rejectRequest(request, "503 Service Unavailable", "设备正在配网或重启");
  }
  const bool on = headerEquals(request, "X-Lamp-Power", "on");
  if (request->content_len || (!on && !headerEquals(request, "X-Lamp-Power", "off"))) {
    return rejectRequest(request, "400 Bad Request", "灯的控制参数无效");
  }
  if (!plug::setPower(on)) {
    return reply(request, "503 Service Unavailable", false, "插座未确认操作，请检查连接");
  }
  return sendStatus(request);
}

bool climateCommand(const cJSON *object, unsigned id, climate::Command &command) {
  struct Field { const char *key; int climate::Command::*member; };
  static constexpr Field fields[] = {
      {"power", &climate::Command::power}, {"mode", &climate::Command::mode},
      {"target", &climate::Command::target}, {"fan", &climate::Command::fan},
      {"swing", &climate::Command::swing}, {"level", &climate::Command::level},
  };
  if (!cJSON_IsObject(object) || !object->child) return false;
  for (const cJSON *item = object->child; item; item = item->next) {
    const Field *match = nullptr;
    for (const auto &field : fields) {
      if (std::strcmp(field.key, item->string) == 0) match = &field;
    }
    if (!match || !cJSON_IsNumber(item) || item->valuedouble != item->valueint || item->valueint < 0 ||
        command.*(match->member) != -1) return false;
    command.*(match->member) = item->valueint;
  }
  return climate::valid(id, command);
}

esp_err_t setClimate(httpd_req_t *request) {
  if (setupActive.load() || restartAt.load()) {
    return rejectRequest(request, "503 Service Unavailable", "设备正在配网或重启");
  }
  char index[2] = {};
  if (!headerEquals(request, "Content-Type", "application/json") ||
      httpd_req_get_hdr_value_len(request, "X-Climate-Id") != 1 ||
      httpd_req_get_hdr_value_str(request, "X-Climate-Id", index, sizeof(index)) != ESP_OK ||
      index[0] < '0' || static_cast<unsigned>(index[0] - '0') >= climate::kCount) {
    return rejectRequest(request, "400 Bad Request", "控制设备或请求格式无效");
  }
  char body[160];
  if (request->content_len == 0 || request->content_len >= sizeof(body)) {
    return rejectRequest(request, "400 Bad Request", "设置内容长度无效");
  }
  size_t received = 0;
  while (received < request->content_len) {
    const int count = httpd_req_recv(request, body + received, request->content_len - received);
    if (count <= 0) return reply(request, "408 Request Timeout", false, "未收到完整设置");
    received += count;
  }
  body[received] = '\0';
  const unsigned id = index[0] - '0';
  const char *start = std::strchr(body, '{');
  if (!start || std::strchr(start + 1, '{') || std::strpbrk(body, "[\\") ||
      std::memchr(body, '\0', received)) {
    return reply(request, "400 Bad Request", false, "设置必须是单层 JSON 对象");
  }
  cJSON *object = cJSON_ParseWithOpts(body, nullptr, true);
  climate::Command command;
  const bool valid = climateCommand(object, id, command);
  cJSON_Delete(object);
  if (!valid) return reply(request, "400 Bad Request", false, "设置不适用于该设备或数值超出范围");
  if (!climate::apply(id, command)) {
    return reply(request, "503 Service Unavailable", false, "设备未确认全部设置，请检查实际状态");
  }
  return sendStatus(request);
}

esp_err_t failUpload(httpd_req_t *request, const char *status, const char *message) {
  if (Update.isRunning()) Update.abort();
  progress.store(-1);
  return reply(request, status, false, message);
}

esp_err_t receiveUpdate(httpd_req_t *request) {
  if (setupActive.load()) return rejectRequest(request, "503 Service Unavailable", "设备正在配网");
  if (restartAt.load()) return rejectRequest(request, "409 Conflict", "设备正在重启");
  if (!headerEquals(request, "X-Update-Token", token)) {
    return rejectRequest(request, "403 Forbidden", "升级页面已过期，请刷新后重试");
  }
  if (!headerEquals(request, "Content-Type", "application/octet-stream") ||
      !headerEquals(request, "X-Firmware-Name", "firmware.ino.bin")) {
    return rejectRequest(request, "400 Bad Request", "请选择 firmware.ino.bin 应用固件");
  }
  const auto *next = esp_ota_get_next_update_partition(nullptr);
  const size_t expected = request->content_len;
  if (!next || expected < sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) || expected > next->size) {
    return rejectRequest(request, "413 Content Too Large", "固件大小无效或超出备用程序槽容量");
  }
  char sizeText[16];
  std::snprintf(sizeText, sizeof(sizeText), "%u", static_cast<unsigned>(expected));
  if (!headerEquals(request, "X-Firmware-Size", sizeText)) {
    return rejectRequest(request, "400 Bad Request", "固件实际大小与声明不符");
  }
  if (!Update.begin(expected, U_FLASH)) {
    return failUpload(request, "500 Internal Server Error", "无法开始升级，原固件保持不变");
  }

  progress.store(0);
  const uint32_t startedAt = millis();
  uint8_t buffer[1024];
  size_t received = 0, identityMatched = 0;
  bool identityFound = false;
  uint8_t imagePrefix[sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t)]{};
  size_t headerBytes = 0;
  size_t firstSegmentEnd = 0;
  while (received < expected) {
    if (setupActive.load() || WiFi.status() != WL_CONNECTED) {
      return failUpload(request, "503 Service Unavailable", "网络配置变化，升级已中止");
    }
    if (millis() - startedAt > 300000) {
      return failUpload(request, "408 Request Timeout", "上传超时，请重试");
    }
    const size_t remaining = expected - received;
    const int count = httpd_req_recv(request, reinterpret_cast<char *>(buffer),
                                    remaining < sizeof(buffer) ? remaining : sizeof(buffer));
    if (count <= 0) {
      return failUpload(request, "408 Request Timeout", "上传连接中断，原固件保持不变");
    }
    // TCP may split either header across reads. The identity must occur in the
    // first data segment covered by the image hash, never in appended data.
    if (headerBytes < sizeof(imagePrefix)) {
      size_t take = sizeof(imagePrefix) - headerBytes;
      if (take > static_cast<size_t>(count)) take = count;
      std::memcpy(imagePrefix + headerBytes, buffer, take);
      headerBytes += take;
      if (headerBytes == sizeof(imagePrefix)) {
        esp_image_header_t imageHeader{};
        esp_image_segment_header_t segment{};
        std::memcpy(&imageHeader, imagePrefix, sizeof(imageHeader));
        std::memcpy(&segment, imagePrefix + sizeof(imageHeader), sizeof(segment));
        if (imageHeader.magic != ESP_IMAGE_HEADER_MAGIC || imageHeader.chip_id != ESP_CHIP_ID_ESP32S3 || imageHeader.hash_appended != 1 ||
            segment.data_len > expected - sizeof(imagePrefix)) {
          return failUpload(request, "400 Bad Request", "不是适用的 ESP32-S3 应用固件");
        }
        firstSegmentEnd = sizeof(imagePrefix) + segment.data_len;
      }
    }
    for (int i = 0; !identityFound && i < count; ++i) {
      if (received + i < sizeof(imagePrefix) || received + i >= firstSegmentEnd) continue;
      const char ch = static_cast<char>(buffer[i]);
      if (ch == kImageIdentity[identityMatched]) {
        if (++identityMatched == sizeof(kImageIdentity) - 1) identityFound = true;
      } else {
        identityMatched = ch == kImageIdentity[0] ? 1 : 0;
      }
    }
    if (Update.write(buffer, count) != static_cast<size_t>(count)) {
      return failUpload(request, "400 Bad Request", "固件写入失败或格式无效");
    }
    received += count;
    progress.store(received * 100 / expected);
  }
  if (!identityFound) {
    return failUpload(request, "400 Bad Request", "固件不属于本设备项目");
  }
  // The full ESP image (including its appended hash) is verified before boot
  // selection changes. NVS, pairing credentials and partition layout are untouched.
  if (!Update.end()) {
    return failUpload(request, "400 Bad Request", "固件校验失败，原固件保持不变");
  }
  progress.store(101);
  const esp_err_t result = reply(request, "200 OK", true, "升级成功");
  restartAt.store(millis() + 1500);
  Serial.printf("WEB_UPDATE_OK bytes=%u\n", static_cast<unsigned>(received));
  return result;
}

bool startServer() {
  httpd_config_t settings = HTTPD_DEFAULT_CONFIG();
  settings.server_port = kWebPort;
  settings.stack_size = 8192;
  settings.task_priority = 1;
  settings.max_open_sockets = 3;
  settings.backlog_conn = 2;
  settings.lru_purge_enable = true;
  settings.recv_wait_timeout = 5;
  settings.send_wait_timeout = 5;
  if (httpd_start(&server, &settings) != ESP_OK) return false;
  const httpd_uri_t routes[] = {
      {.uri = "/", .method = HTTP_GET, .handler = statusPage, .user_ctx = nullptr},
      {.uri = "/api/status", .method = HTTP_GET, .handler = sendStatus, .user_ctx = nullptr},
      {.uri = "/api/lamp", .method = HTTP_POST, .handler = setLampPower, .user_ctx = nullptr},
      {.uri = "/api/climate", .method = HTTP_POST, .handler = setClimate, .user_ctx = nullptr},
      {.uri = "/update", .method = HTTP_GET, .handler = updatePage, .user_ctx = nullptr},
      {.uri = "/update", .method = HTTP_POST, .handler = receiveUpdate, .user_ctx = nullptr},
  };
  for (const auto &route : routes) {
    if (httpd_register_uri_handler(server, &route) != ESP_OK) {
      httpd_stop(server);
      server = nullptr;
      return false;
    }
  }
  Serial.printf("WEB_READY http://%s:%u/\n", WiFi.localIP().toString().c_str(), kWebPort);
  return true;
}
}  // namespace

void begin(void (*statusChanged)()) {
  if (configured) return;
  statusCallback = statusChanged;
  for (unsigned i = 0; i < 4; ++i) {
    std::snprintf(token + i * 8, 9, "%08lx", static_cast<unsigned long>(esp_random()));
  }
  configured = true;
}

void poll() {
  if (!configured) return;
  paired.store(homekit::paired());
  const uint32_t restart = restartAt.load();
  if (restart && static_cast<int32_t>(millis() - restart) >= 0) ESP.restart();
  const bool available = WiFi.status() == WL_CONNECTED && !homekit::setupActive();
  if (!available && server) {
    httpd_stop(server);
    server = nullptr;
  } else if (available && !server && millis() - lastStartAttempt >= 5000) {
    lastStartAttempt = millis();
    startServer();
  }
  char nextStatus[sizeof(updateStatus)] = "";
  const int value = progress.load();
  if (value == 101) std::strcpy(nextStatus, "UPDATE OK - RESTARTING");
  else if (value >= 0) std::snprintf(nextStatus, sizeof(nextStatus), "UPDATING: %d%%", value);
  if (std::strcmp(nextStatus, updateStatus) != 0) {
    std::strcpy(updateStatus, nextStatus);
    if (statusCallback) statusCallback();
  }
}

const char *statusText() { return updateStatus; }
void setSetupActive(bool active) { setupActive.store(active); }
}  // namespace network
