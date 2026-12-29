#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <WiFi.h>
#include <driver/i2c_master.h>
#include <esp_heap_caps.h>
#include <cmath>
#include <cstdio>

#include "../board/board_config.h"
#include "../generated/limits.h"
#include "../imu/attitude.h"
#include "../imu/qmi8658.h"
#include "../matrix/indicators.h"
#include "../matrix/matrix.h"
#include "grip_button.h"

namespace {
namespace board = imu_matrix::board;
namespace imu = imu_matrix::imu;
namespace panel = imu_matrix::matrix;
using imu_matrix::matrix::Color;
imu_matrix::matrix::Matrix matrix;
imu::Qmi8658 sensor;
imu::Attitude attitude;
imu_matrix::GripButton grip;
panel::Limits limits = kDefaultLimits;
std::uint32_t calibratedAt = 0;
imu::Sample latest{};
bool imuReady = false, matrixReady = false, sampleValid = false;
// User-confirmed point-view orientation: sensor Y is horizontal, X is vertical.
bool swapTiltXY = true, invertTiltX = true, invertTiltY = false;
std::uint32_t samples = 0, imuErrors = 0, changedSamples = 0;
std::uint32_t lastSampleAt = 0, modeStarted = 0, lastFrameAt = 0, lastReportAt = 0;
float minNorm = 1000, maxNorm = 0;
int lastStage = -1;
enum class Mode { Guidance, AutoTest, Tilt, Colors, Scanner, Off };
Mode mode = Mode::Guidance;

const char* modeName() {
  switch (mode) {
    case Mode::Guidance: return "guidance";
    case Mode::AutoTest: return "autotest";
    case Mode::Tilt: return "tilt";
    case Mode::Colors: return "colors";
    case Mode::Scanner: return "scanner";
    case Mode::Off: return "off";
  }
  return "unknown";
}

void setMode(Mode next) {
  mode = next;
  modeStarted = millis();
  lastStage = -1;
  Serial.printf("MODE %s\n", modeName());
}

bool freshSample() {
  return sampleValid && millis() - lastSampleAt <= imu::Attitude::kMaxGapMs;
}

panel::Edges warningEdges() {
  return panel::exceeded(limits, attitude.roll_total_deg(), attitude.pitch_deg(), attitude.yaw_deg());
}

// Do not wait for a disconnected or slow USB reader.
template <std::size_t N>
bool sendLine(const char (&line)[N], int length) {
  if (length <= 0 || length >= static_cast<int>(N) || Serial.availableForWrite() < length) {
    return false;
  }
  const auto size = static_cast<std::size_t>(length);
  return Serial.write(reinterpret_cast<const std::uint8_t*>(line), size) == size;
}

void updateGrip() {
  const std::uint32_t now = millis();
  grip.update(digitalRead(board::kBootButtonPin) == LOW, now);
  if (!grip.report_due(now) || !Serial) { return; }
  char line[32];
  const int n = std::snprintf(line, sizeof(line), "GRIP,%d,%lu\n", grip.angle_deg(),
                              static_cast<unsigned long>(now));
  if (sendLine(line, n)) { grip.mark_sent(now); }
}

void streamAngles() {
  if (!attitude.ready() || !attitude.has_roll() || !Serial) { return; }
  char line[80];
  const int n = std::snprintf(line, sizeof(line), "RPY,%.3f,%.3f,%.3f,%lu\n",
                              attitude.roll_total_deg(), attitude.pitch_deg(), attitude.yaw_deg(),
                              static_cast<unsigned long>(lastSampleAt));
  sendLine(line, n);
}

void printAttitude() {
  if (!freshSample()) {
    Serial.println("ATTITUDE state=stale");
    return;
  }
  if (!attitude.ready()) {
    Serial.println("ATTITUDE state=calibrating");
    return;
  }
  const auto edges = warningEdges();
  const char* rollState = !attitude.has_roll() ? "pending" : attitude.roll_held() ? "held" : "tracking";
  Serial.printf("ATTITUDE state=ready at_ms=%lu calibrated_ms=%lu roll=%.3f pitch=%.3f yaw=%.3f roll_total=%.3f edges=%d,%d,%d limits=%u,%u,%u mode=%s roll_state=%s grip=%d\n",
                static_cast<unsigned long>(lastSampleAt), static_cast<unsigned long>(calibratedAt),
                attitude.roll_deg(), attitude.pitch_deg(), attitude.yaw_deg(), attitude.roll_total_deg(),
                edges.roll, edges.pitch, edges.yaw, limits.roll_total_deg, limits.pitch_deg,
                limits.yaw_deg, modeName(), rollState, grip.angle_deg());
}

void printStatus() {
  Serial.printf("STATUS uptime_ms=%lu samples=%lu imu_errors=%lu changed=%lu matrix_frames=%lu matrix_errors=%lu mode=%s order=%s rotation=%d serpentine=%d tilt_swap_xy=%d tilt_flip_x=%d tilt_flip_y=%d max_channel=%u attitude_v=1 guidance_offset_deg=180 rpy_v=1 grip_v=1\n",
                static_cast<unsigned long>(millis()), static_cast<unsigned long>(samples),
                static_cast<unsigned long>(imuErrors), static_cast<unsigned long>(changedSamples),
                static_cast<unsigned long>(matrix.frames()), static_cast<unsigned long>(matrix.errors()),
                modeName(), matrix.colorOrder(), matrix.rotation(), matrix.serpentine(),
                swapTiltXY, invertTiltX, invertTiltY, matrix.maxChannel());
  if (sampleValid) {
    Serial.printf("IMU_SAMPLE address=0x%02X who=0x%02X counter=%lu accel_g=%.5f,%.5f,%.5f gyro_dps=%.4f,%.4f,%.4f temp_c=%.2f norm_g=%.5f norm_range=%.5f,%.5f age_ms=%lu\n",
                  sensor.address(), sensor.whoAmI(), static_cast<unsigned long>(latest.sensorTimestamp),
                  latest.accelG.x, latest.accelG.y, latest.accelG.z,
                  latest.gyroDps.x, latest.gyroDps.y, latest.gyroDps.z, latest.temperatureC,
                  std::sqrt(latest.accelG.x * latest.accelG.x + latest.accelG.y * latest.accelG.y + latest.accelG.z * latest.accelG.z),
                  minNorm, maxNorm, static_cast<unsigned long>(millis() - lastSampleAt));
  }
  printAttitude();
}

void testMemory() {
  Serial.printf("HARDWARE chip=%s revision=%d cpu_mhz=%u cores=%u flash_bytes=%u psram_bytes=%u psram_free=%u\n",
                ESP.getChipModel(), ESP.getChipRevision(), ESP.getCpuFreqMHz(), ESP.getChipCores(),
                ESP.getFlashChipSize(), ESP.getPsramSize(), ESP.getFreePsram());
  constexpr std::size_t bytes = 1024 * 1024;
  volatile auto* memory = static_cast<std::uint32_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!memory) {
    Serial.println("PSRAM_TEST FAIL allocation");
    return;
  }
  bool passed = true;
  for (unsigned pass = 0; pass < 2; ++pass) {
    for (std::size_t i = 0; i < bytes / sizeof(*memory); ++i)
      memory[i] = (static_cast<std::uint32_t>(i) * 2654435761U) ^ (pass ? 0xA5A55A5AU : 0x5A5AA5A5U);
    for (std::size_t i = 0; i < bytes / sizeof(*memory); ++i) {
      const auto expected = (static_cast<std::uint32_t>(i) * 2654435761U) ^ (pass ? 0xA5A55A5AU : 0x5A5AA5A5U);
      if (memory[i] != expected) { passed = false; break; }
    }
  }
  heap_caps_free(const_cast<std::uint32_t*>(memory));
  Serial.printf("PSRAM_TEST %s tested_bytes=%u patterns=2\n", passed ? "PASS" : "FAIL", static_cast<unsigned>(bytes));
}

void testRadios() {
  WiFi.persistent(false);
  if (WiFi.mode(WIFI_STA)) {
    // Passive beacon reception only; no network join or stored credentials.
    const int found = WiFi.scanNetworks(false, true, true, 120);
    Serial.printf("WIFI_SCAN %s networks=%d passive=1\n", found >= 0 ? "PASS" : "FAIL", found);
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
  } else Serial.println("WIFI_SCAN FAIL init");

  BLEDevice::init("");
  BLEScan* scan = BLEDevice::getScan();
  if (scan) {
    scan->setActiveScan(false);
    scan->setInterval(100);
    scan->setWindow(50);
    BLEScanResults* results = scan->start(3, false);
    Serial.printf("BLE_SCAN %s devices=%d passive=1\n", results ? "PASS" : "FAIL", results ? results->getCount() : -1);
    scan->clearResults();
  } else Serial.println("BLE_SCAN FAIL init");
  BLEDevice::deinit(true);
}

bool startImu() {
  // The ESP may restart partway through a transfer while the IMU remains powered.
  for (int attempt = 1; attempt <= 3; ++attempt) {
    if (sensor.begin()) { return true; }
    if (attempt == 3) { break; }
    Serial.printf("IMU_INIT retry=%d reason=%s\n", attempt, sensor.lastError());
    i2c_master_bus_handle_t bus = nullptr;
    if (i2c_master_get_bus_handle(I2C_NUM_0, &bus) == ESP_OK) {
      i2c_master_bus_reset(bus);
    }
    Wire.end();
    delay(100);
  }
  return false;
}

// Newline-terminated commands share the port with the original single-byte controls.
bool handleLimits(char ch) {
  static char command[32];
  static std::size_t used = 0;
  static std::uint32_t started = 0;
  if (used && millis() - started > 500) { used = 0; }
  if (ch == '!') {
    started = millis();
    used = 0;
  } else if (!used) {
    return false;
  }
  if (ch == '\n') {
    bool valid = used < sizeof(command);
    if (valid) {
      command[used] = '\0';
      valid = panel::set_limits(command, limits);
    }
    used = 0;
    if (valid) {
      Serial.printf("LIMITS OK %u %u %u\n", limits.roll_total_deg, limits.pitch_deg, limits.yaw_deg);
    } else {
      Serial.println("LIMITS ERROR");
    }
  } else if (ch == '\0') {
    used = sizeof(command);
  } else if (ch != '\r' && used < sizeof(command)) {
    command[used++] = ch;
  }
  return true;
}

void handleInput() {
  while (Serial.available()) {
    const char ch = static_cast<char>(Serial.read());
    if (handleLimits(ch)) { continue; }
    switch (ch) {
      case 'g': setMode(Mode::Guidance); break;
      case '?': printAttitude(); break;
      case 'b': attitude.recalibrate(); Serial.println("ATTITUDE state=calibrating"); break;
      case 't': setMode(Mode::Tilt); break;
      case 'c': setMode(Mode::Colors); break;
      case 's': setMode(Mode::Scanner); break;
      case 'a': setMode(Mode::AutoTest); break;
      case '0': setMode(Mode::Off); break;
      case 'o': matrix.toggleColorOrder(); printStatus(); break;
      case 'r': matrix.rotate(); printStatus(); break;
      case 'z': matrix.toggleSerpentine(); printStatus(); break;
      case 'x': swapTiltXY = !swapTiltXY; printStatus(); break;
      case 'y': invertTiltX = !invertTiltX; invertTiltY = !invertTiltY; printStatus(); break;
      case 'u': invertTiltX = !invertTiltX; printStatus(); break;
      case 'v': invertTiltY = !invertTiltY; printStatus(); break;
      case '+': matrix.setMaxChannel(matrix.maxChannel() + 1); printStatus(); break;
      case '-': if (matrix.maxChannel() > 1) matrix.setMaxChannel(matrix.maxChannel() - 1); printStatus(); break;
      case 'i': printStatus(); break;
      case 'h': Serial.println("COMMANDS g=guidance ?=attitude b=calibrate !L roll pitch yaw=limits t=tilt c=colors s=scanner a=autotest 0=off o=RGB/GRB r=rotate z=serpentine x=swapXY y=flipXY u=flipX v=flipY +/-=brightness i=status"); break;
      default: break;
    }
  }
}

void sampleImu() {
  if (!imuReady) return;
  imu::Sample sample;
  const auto result = sensor.read(sample);
  if (result == imu::ReadResult::SampleReady) {
    latest = sample;
    sampleValid = true;
    ++samples;
    lastSampleAt = sample.capturedAtMs;
    const bool wasReady = attitude.ready();
    const auto& a = sample.accelG;
    const auto& w = sample.gyroDps;
    attitude.update(lastSampleAt, a.x, a.y, a.z, w.x, w.y, w.z);
    if (!wasReady && attitude.ready()) { calibratedAt = lastSampleAt; }
    streamAngles();
    const float norm = std::sqrt(sample.accelG.x * sample.accelG.x + sample.accelG.y * sample.accelG.y + sample.accelG.z * sample.accelG.z);
    if (norm < minNorm) minNorm = norm;
    if (norm > maxNorm) maxNorm = norm;
  } else if (result == imu::ReadResult::Error) {
    ++imuErrors;
    if (imuErrors <= 3) Serial.printf("IMU_READ_ERROR %s\n", sensor.lastError());
  } else if (result == imu::ReadResult::SampleChanged) ++changedSamples;
}

void drawGuidance() {
  static_assert(board::kMatrixWidth == 8 && board::kMatrixHeight == 8);
  if (!freshSample()) {
    matrix.setIndex(0, {1, 0, 0});
    return;
  }
  const auto frame = panel::indicators(attitude.ready() ? warningEdges() : panel::Edges{});
  for (int y = 0; y < board::kMatrixHeight; ++y) {
    for (int x = 0; x < board::kMatrixWidth; ++x) {
      const auto pixel = panel::mounted_pixel(frame, x, y);
      if (pixel == panel::Pixel::White) { matrix.setPixel(x, y, {16, 16, 16}); }
      if (pixel == panel::Pixel::Yellow) { matrix.setPixel(x, y, {16, 16, 0}); }
    }
  }
  // A corner marker distinguishes calibration from an in-range reading.
  if (!attitude.ready()) { matrix.setIndex(0, {0, 0, 1}); }
}

void drawFrame() {
  if (!matrixReady) return;
  const auto elapsed = millis() - modeStarted;
  matrix.clear();
  if (mode == Mode::AutoTest && elapsed >= 6540) setMode(Mode::Guidance);
  if (mode == Mode::Guidance) {
    drawGuidance();
  } else if (mode == Mode::AutoTest || mode == Mode::Colors) {
    const unsigned stage = (elapsed / 900) % 3;
    if (mode == Mode::AutoTest && elapsed >= 2700) {
      const int index = (elapsed - 2700) / 60;
      matrix.setIndex(index, {8, 8, 8});
      if (index != lastStage) {
        Serial.printf("LED_SCAN index=%d\n", index);
        lastStage = index;
      }
    } else {
      const Color colors[] = {{12, 0, 0}, {0, 12, 0}, {0, 0, 12}};
      matrix.fill(colors[stage]);
      if (static_cast<int>(stage) != lastStage) {
        Serial.printf("LED_COLOR intended=%s order=%s channel=12\n", stage == 0 ? "red" : stage == 1 ? "green" : "blue", matrix.colorOrder());
        lastStage = stage;
      }
    }
  } else if (mode == Mode::Scanner) matrix.setIndex((elapsed / 100) % board::kMatrixLedCount, {8, 8, 8});
  else if (mode == Mode::Tilt) {
    if (freshSample()) {
      float horizontal = swapTiltXY ? latest.accelG.y : latest.accelG.x;
      float vertical = swapTiltXY ? latest.accelG.x : latest.accelG.y;
      if (invertTiltX) horizontal = -horizontal;
      if (invertTiltY) vertical = -vertical;
      const int x = constrain(static_cast<int>(std::lround(3.5f + 3.5f * horizontal)), 0, 7);
      const int y = constrain(static_cast<int>(std::lround(3.5f + 3.5f * vertical)), 0, 7);
      matrix.setPixel(x, y, {8, 8, 8});
    } else matrix.setIndex(0, {8, 0, 0});
  }
  if (!matrix.show() && matrix.errors() <= 3) Serial.println("MATRIX_TX_ERROR");
}
}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(10);
  delay(1500);
  pinMode(board::kBootButtonPin, INPUT_PULLUP);
  Serial.println("IMU_MATRIX_DIAGNOSTICS_START version=6");
  testMemory();
  matrixReady = matrix.begin();
  Serial.printf("MATRIX_INIT %s leds=%d pin=%d max_channel=%u visual_confirmation=pending\n", matrixReady ? "PASS" : "FAIL", board::kMatrixLedCount, board::kMatrixDataPin, matrix.maxChannel());
  imuReady = startImu();
  if (imuReady) Serial.printf("IMU_INIT PASS address=0x%02X who=0x%02X revision=0x%02X accel_range_g=4 gyro_range_dps=512 odr_hz=117.5\n", sensor.address(), sensor.whoAmI(), sensor.revisionId());
  else Serial.printf("IMU_INIT FAIL %s\n", sensor.lastError());
  testRadios();
  setMode(Mode::Guidance);
  Serial.println("IMU_MATRIX_READY");
}

void loop() {
  updateGrip();
  handleInput();
  sampleImu();
  const auto now = millis();
  if (now - lastFrameAt >= 20) { lastFrameAt = now; drawFrame(); }
  if (now - lastReportAt >= 1000) { lastReportAt = now; printStatus(); }
  delay(1);
}
