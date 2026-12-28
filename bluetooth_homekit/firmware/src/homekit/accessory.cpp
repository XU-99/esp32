#include "accessory.h"

#include <Arduino.h>
#include <HomeSpan.h>
#include <Preferences.h>
#include <esp_random.h>
#include <nvs.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "../config.h"
#include "../climate/climate.h"
#include "../plug/plug.h"
#include "../sensor/state.h"
#include "climate.h"

namespace homekit {
namespace {
constexpr char kPreferences[] = "climate-hk";
constexpr char kApPasswordKey[] = "ap-password";
constexpr char kPairingKey[] = "pair-code";
constexpr char kVerifierKey[] = "pair-proof";
constexpr char kBatteryKey[] = "battery";
constexpr size_t kVerifierSize = 400;  // 16-byte salt and 384-byte verifier.
constexpr uint8_t kUnknownBattery = 255;
constexpr uint8_t kLowBatteryPercent = 20;
constexpr uint32_t kBatteryServiceIid = 16;
constexpr uint32_t kLampAid = 2;
constexpr uint32_t kFirstClimateAid = 3;
constexpr uint32_t kThermometerAid = 6;
constexpr float kMinTemperature = -40.0f;
constexpr float kMaxTemperature = 85.0f;

char apSsid[24] = "";
char apPassword[13] = "";
char pairDigits[9] = "";
char pairFormatted[11] = "";
char serialNumber[13] = "";
uint8_t expectedVerifier[kVerifierSize] = {};
bool verifierKnown = false;
bool started = false;
bool firstPollDone = false;
bool apRunning = false;
bool storageFailed = false;
bool lastCodeAvailable = false;
uint32_t lastCodeCheck = 0;
uint8_t storedBattery = kUnknownBattery;
HS_STATUS spanStatus = HS_INITIAL_SETUP;
void (*statusCallback)() = nullptr;

SpanCharacteristic *temperature = nullptr;
SpanCharacteristic *temperatureActive = nullptr;
SpanCharacteristic *temperatureFault = nullptr;
SpanCharacteristic *humidity = nullptr;
SpanCharacteristic *humidityActive = nullptr;
SpanCharacteristic *humidityFault = nullptr;
SpanCharacteristic *batteryLevel = nullptr;
SpanCharacteristic *batteryLow = nullptr;

void notifyStatus() {
  if (statusCallback) statusCallback();
}

uint32_t randomBelow(uint32_t bound) {
  // Rejection sampling avoids modulo bias for both alphabet and digit draws.
  const uint32_t threshold = static_cast<uint32_t>(-bound) % bound;
  uint32_t value;
  do {
    value = esp_random();
  } while (value < threshold);
  return value % bound;
}

bool validPairDigits(const char *value) {
  if (std::strlen(value) != 8) return false;
  for (int i = 0; i < 8; ++i) {
    if (value[i] < '0' || value[i] > '9') return false;
  }
  bool allSame = true;
  for (int i = 1; i < 8; ++i) allSame = allSame && value[i] == value[0];
  return !allSame && std::strcmp(value, "12345678") != 0 &&
         std::strcmp(value, "87654321") != 0;
}

void generatePairDigits() {
  do {
    for (int i = 0; i < 8; ++i) pairDigits[i] = '0' + randomBelow(10);
    pairDigits[8] = '\0';
  } while (!validPairDigits(pairDigits));
}

bool validApPassword(const char *value) {
  static constexpr char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  if (std::strlen(value) != sizeof(apPassword) - 1) return false;
  return std::strspn(value, alphabet) == sizeof(apPassword) - 1;
}

void generateApPassword() {
  static constexpr char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  for (size_t i = 0; i < sizeof(apPassword) - 1; ++i) {
    apPassword[i] = alphabet[randomBelow(sizeof(alphabet) - 1)];
  }
  apPassword[sizeof(apPassword) - 1] = '\0';
}

// The library stores a salted verifier, not the plaintext code. Comparing the
// complete verifier detects changes made by the setup page or serial menu.
esp_err_t readVerifier(uint8_t *value) {
  nvs_handle_t handle;
  esp_err_t result = nvs_open("SRP", NVS_READONLY, &handle);
  if (result != ESP_OK) return result;
  size_t length = kVerifierSize;
  result = nvs_get_blob(handle, "VERIFYDATA", value, &length);
  nvs_close(handle);
  if (result == ESP_OK && length != kVerifierSize) return ESP_ERR_INVALID_SIZE;
  return result;
}

bool codeStillMatches() {
  if (!verifierKnown || !validPairDigits(pairDigits)) return false;
  uint8_t current[kVerifierSize];
  return readVerifier(current) == ESP_OK &&
         std::memcmp(current, expectedVerifier, sizeof(current)) == 0;
}

bool configureStorage() {
  Preferences preferences;
  if (!preferences.begin(kPreferences, false)) return false;

  preferences.getString(kApPasswordKey, apPassword, sizeof(apPassword));
  if (!validApPassword(apPassword)) {
    generateApPassword();
    if (preferences.putString(kApPasswordKey, apPassword) !=
        std::strlen(apPassword)) {
      preferences.end();
      return false;
    }
  }

  storedBattery = preferences.getUChar(kBatteryKey, kUnknownBattery);
  if (storedBattery > 100) storedBattery = kUnknownBattery;
  preferences.getString(kPairingKey, pairDigits, sizeof(pairDigits));

  uint8_t current[kVerifierSize];
  esp_err_t verifierResult = readVerifier(current);
  if (verifierResult == ESP_ERR_NVS_NOT_FOUND) {
    if (!validPairDigits(pairDigits)) {
      generatePairDigits();
      if (preferences.putString(kPairingKey, pairDigits) != 8) {
        preferences.end();
        return false;
      }
    }
    homeSpan.setPairingCode(pairDigits);
    verifierResult = readVerifier(current);
    if (verifierResult != ESP_OK ||
        preferences.putBytes(kVerifierKey, current, sizeof(current)) !=
            sizeof(current)) {
      preferences.end();
      return false;
    }
  } else if (verifierResult != ESP_OK) {
    preferences.end();
    return false;
  }

  if (validPairDigits(pairDigits) &&
      preferences.getBytesLength(kVerifierKey) == sizeof(expectedVerifier) &&
      preferences.getBytes(kVerifierKey, expectedVerifier,
                           sizeof(expectedVerifier)) == sizeof(expectedVerifier)) {
    verifierKnown = true;
    std::snprintf(pairFormatted, sizeof(pairFormatted), "%.3s-%.2s-%.3s",
                  pairDigits, pairDigits + 3, pairDigits + 5);
  }
  preferences.end();
  return true;
}

bool saveBattery(uint8_t value) {
  if (value == storedBattery) return true;
  Preferences preferences;
  if (!preferences.begin(kPreferences, false)) return false;
  const bool saved = preferences.putUChar(kBatteryKey, value) == 1;
  preferences.end();
  if (saved) storedBattery = value;
  return saved;
}

void createBatteryService(uint8_t value) {
  homeSpan.resetIID(kBatteryServiceIid);
  new Service::BatteryService();
  batteryLevel = new Characteristic::BatteryLevel(value);
  // The selected thermometer uses a replaceable, non-rechargeable cell.
  new Characteristic::ChargingState(2);
  batteryLow = new Characteristic::StatusLowBattery(value <= kLowBatteryPercent);
}

template <typename T>
void setIfChanged(SpanCharacteristic *characteristic, T value) {
  if (characteristic->getVal<T>() != value) characteristic->setVal(value);
}

struct Lamp final : Service::LightBulb {
  SpanCharacteristic *power = new Characteristic::On(plug::snapshot().on);

  boolean update() override {
    return !power->updated() || plug::setPower(power->getNewVal<bool>());
  }

  void loop() override {
    const auto state = plug::snapshot();
    if (state.online) setIfChanged(power, state.on);
  }
};

void accessoryInfo(uint32_t aid, const char *name, const char *manufacturer,
                   const char *model, const char *serial) {
  new SpanAccessory(aid);
  new Service::AccessoryInformation();
  new Characteristic::Identify();
  new Characteristic::Name(name);
  new Characteristic::Manufacturer(manufacturer);
  new Characteristic::Model(model);
  new Characteristic::SerialNumber(serial);
  new Characteristic::FirmwareRevision(config::kFirmwareVersion);
}

void createLampAccessory() {
  char serial[16];
  std::snprintf(serial, sizeof(serial), "%lu", static_cast<unsigned long>(plug::kDeviceId));
  accessoryInfo(kLampAid, plug::kName, "Xiaomi", "xiaomi.plug.04", serial);
  new Lamp();
}

void provisionPlug(const char *command) {
  if (!command[1]) {
    Serial.println("PLUG_TOKEN_READY");
    return;
  }
  const bool saved = command[1] == ' ' && plug::storeToken(command + 2);
  Serial.println(saved ? "PLUG_TOKEN_SAVED" : "PLUG_TOKEN_ERROR");
}

bool validTemperature(const sensor::Snapshot &reading) {
  return reading.hasTemperature && std::isfinite(reading.temperatureC) &&
         reading.temperatureC >= kMinTemperature &&
         reading.temperatureC <= kMaxTemperature;
}

bool validHumidity(const sensor::Snapshot &reading) {
  return reading.hasHumidity && std::isfinite(reading.humidityPercent) &&
         reading.humidityPercent >= 0.0f && reading.humidityPercent <= 100.0f;
}

void publishMeasurements(const sensor::Snapshot &reading, uint32_t now) {
  const bool temperatureValid = validTemperature(reading);
  const bool humidityValid = validHumidity(reading);
  const bool temperatureFresh = temperatureValid && reading.temperatureFresh(now);
  const bool humidityFresh = humidityValid && reading.humidityFresh(now);

  if (temperatureValid) setIfChanged(temperature, reading.temperatureC);
  if (humidityValid) setIfChanged(humidity, reading.humidityPercent);
  setIfChanged(temperatureActive, temperatureFresh);
  setIfChanged(temperatureFault, temperatureFresh ? 0 : 1);
  setIfChanged(humidityActive, humidityFresh);
  setIfChanged(humidityFault, humidityFresh ? 0 : 1);

  if (reading.batteryFresh(now) && reading.batteryPercent <= 100) {
    const bool saved = saveBattery(reading.batteryPercent);
    if (!batteryLevel && saved) {
      createBatteryService(reading.batteryPercent);
      // Initial polling performs the first database update itself.
      if (firstPollDone) homeSpan.updateDatabase();
    }
    if (batteryLevel) {
      setIfChanged(batteryLevel, reading.batteryPercent);
      setIfChanged(batteryLow, reading.batteryPercent <= kLowBatteryPercent ? 1 : 0);
    }
  }
}

void onSpanStatus(HS_STATUS status) {
  spanStatus = status;
  if (status == HS_AP_STARTED || status == HS_AP_CONNECTED) apRunning = true;
  if (status == HS_AP_TERMINATED || status == HS_REBOOTING) apRunning = false;
  notifyStatus();
}

void onPairing(boolean) {
  notifyStatus();
}
}  // namespace

void begin(void (*onStatusChanged)()) {
  if (started || storageFailed) return;
  statusCallback = onStatusChanged;

  const uint64_t chipId = ESP.getEfuseMac();
  uint8_t mac[6];
  for (int i = 0; i < 6; ++i) mac[i] = static_cast<uint8_t>(chipId >> (i * 8));
  std::snprintf(serialNumber, sizeof(serialNumber), "%02X%02X%02X%02X%02X%02X",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  std::snprintf(apSsid, sizeof(apSsid), "RoomClimate-%02X%02X", mac[4], mac[5]);

  if (!configureStorage()) {
    storageFailed = true;
    notifyStatus();
    return;
  }
  lastCodeAvailable = codeStillMatches();

  homeSpan.setControlPin(0)
      .setStatusCallback(onSpanStatus)
      .setPairCallback(onPairing)
      .setApSSID(apSsid)
      .setApPassword(apPassword)
      .setApTimeout(300)
      .enableAutoStartAP();
  homeSpan.begin(Category::Bridges, "Room Climate 3328EF", "RoomClimate",
                 "ESP32-S3-LCD-1.47");

  accessoryInfo(1, "Room Climate 3328EF", "Local", "ESP32-S3-LCD-1.47", serialNumber);
  createLampAccessory();
  for (unsigned i = 0; i < climate::kCount; ++i) {
    const unsigned aid = kFirstClimateAid + i;
    char serial[24];
    std::snprintf(serial, sizeof(serial), "%s-%u", serialNumber, aid);
    accessoryInfo(aid, climate::name(i), "Xiaomi",
                  i == climate::kHeater ? "xiaomi.heater.ma7" : "lumi.acpartner.mcn02", serial);
    createClimateService(i);
  }

  // HomeSpan attaches a battery discovered later to the last accessory.
  accessoryInfo(kThermometerAid, "温湿度计", "Xiaomi", "MJWSD05MMC", config::kSensorAddress);
  const auto reading = sensor::snapshot();
  const uint32_t now = millis();
  const bool tempValid = validTemperature(reading);
  const bool humidValid = validHumidity(reading);
  const bool tempFresh = tempValid && reading.temperatureFresh(now);
  const bool humidFresh = humidValid && reading.humidityFresh(now);

  new Service::TemperatureSensor();
  temperature = new Characteristic::CurrentTemperature(
      tempValid ? reading.temperatureC : 0.0);
  temperature->setRange(kMinTemperature, kMaxTemperature, 0.01);
  temperatureActive = new Characteristic::StatusActive(tempFresh);
  temperatureFault = new Characteristic::StatusFault(tempFresh ? 0 : 1);

  new Service::HumiditySensor();
  humidity = new Characteristic::CurrentRelativeHumidity(
      humidValid ? reading.humidityPercent : 0.0);
  humidityActive = new Characteristic::StatusActive(humidFresh);
  humidityFault = new Characteristic::StatusFault(humidFresh ? 0 : 1);

  if (reading.batteryFresh(now) && reading.batteryPercent <= 100) {
    saveBattery(reading.batteryPercent);
  }
  if (storedBattery <= 100) createBatteryService(storedBattery);
  new SpanUserCommand('P', "configure plug token over USB", provisionPlug);
  started = true;

  // A USB setup command queued during startup takes precedence over the
  // automatic access point, whose configuration loop owns the main task.
  if (Serial.peek() == 'W') {
    Serial.read();
    while (Serial.peek() == '\r' || Serial.peek() == '\n') Serial.read();
    homeSpan.processSerialCommand("W");
  }
}

void poll() {
  if (!started) return;
  publishMeasurements(sensor::snapshot(), millis());
  homeSpan.poll();
  firstPollDone = true;

  const uint32_t now = millis();
  if (now - lastCodeCheck >= 1000) {
    lastCodeCheck = now;
    const bool available = codeStillMatches();
    if (available != lastCodeAvailable) {
      lastCodeAvailable = available;
      notifyStatus();
    }
  }
}

bool paired() {
  for (auto controller = homeSpan.controllerListBegin();
       controller != homeSpan.controllerListEnd(); ++controller) {
    if (controller->isAdmin()) return true;
  }
  return false;
}

bool setupActive() { return apRunning; }

const char *pairingCode() { return codeStillMatches() ? pairFormatted : ""; }
const char *setupSsid() { return apSsid; }
const char *setupPassword() { return apPassword; }

const char *statusText() {
  if (storageFailed) return "Storage error";
  switch (spanStatus) {
    case HS_INITIAL_SETUP: return "Starting";
    case HS_WIFI_NEEDED: return "WiFi setup needed";
    case HS_WIFI_CONNECTING: return "Connecting WiFi";
    case HS_PAIRING_NEEDED: return "Ready to pair";
    case HS_PAIRED: return "Paired";
    case HS_CONNECTED: return "Home connected";
    case HS_ENTERING_CONFIG_MODE: return "Entering menu";
    case HS_CONFIG_MODE_EXIT: return "1 Exit";
    case HS_CONFIG_MODE_REBOOT: return "2 Restart";
    case HS_CONFIG_MODE_LAUNCH_AP: return "3 WiFi setup";
    case HS_CONFIG_MODE_UNPAIR: return "4 Unpair";
    case HS_CONFIG_MODE_ERASE_WIFI: return "5 Clear WiFi";
    case HS_CONFIG_MODE_EXIT_SELECTED: return "Exiting menu";
    case HS_CONFIG_MODE_REBOOT_SELECTED: return "Restarting";
    case HS_CONFIG_MODE_LAUNCH_AP_SELECTED: return "Starting setup";
    case HS_CONFIG_MODE_UNPAIR_SELECTED: return "Unpairing";
    case HS_CONFIG_MODE_ERASE_WIFI_SELECTED: return "Clearing WiFi";
    case HS_REBOOTING: return "Restarting";
    case HS_FACTORY_RESET: return "Resetting";
    case HS_AP_STARTED: return "WiFi setup";
    case HS_AP_CONNECTED: return "Setup connected";
    case HS_AP_TERMINATED: return "Setup finished";
    case HS_WIFI_SCANNING: return "Scanning WiFi";
    case HS_ETH_CONNECTING: return "Connecting network";
    default: return "Starting";
  }
}
}  // namespace homekit
