#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <esp32-hal-rgb-led.h>
#include <initializer_list>

#include "generated/demo_image.h"

namespace {
constexpr uint8_t kLcdClock = 40;
constexpr uint8_t kLcdMosi = 45;
constexpr uint8_t kLcdCs = 42;
constexpr uint8_t kLcdDc = 41;
constexpr uint8_t kLcdReset = 39;
constexpr uint8_t kRgbLed = 38;
constexpr uint8_t kImuSda = 48;  // 1.47B schematic; plain 1.47 uses this for BL.
constexpr uint8_t kImuScl = 47;
constexpr uint16_t kXOffset = 34;
constexpr uint32_t kSpiFrequency = 12000000;

SPIClass lcdSpi(HSPI);  // SPI3, as used by the official ESP-IDF demo.
uint8_t backlightPin = 48;
uint8_t imuAddress = 0;
uint8_t imuRevision = 0;

static_assert(kDemoImageWidth == 172 && kDemoImageHeight == 320,
              "The image must match the board's portrait viewport.");
static_assert(sizeof(kDemoImage) == 172 * 320 * 2,
              "The RGB565 image must contain exactly one full frame.");

bool readImuRegister(uint8_t address, uint8_t reg, uint8_t &value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom(address, static_cast<uint8_t>(1)) != 1) {
    return false;
  }
  value = Wire.read();
  return true;
}

void detectBoard() {
  // Only read WHO_AM_I/REVISION_ID at the two documented QMI8658 addresses.
  // Do this before assigning GPIO48 to the standard board's backlight.
  Wire.begin(kImuSda, kImuScl, 100000);
  Wire.setTimeOut(20);
  for (uint8_t address : {0x6A, 0x6B}) {
    uint8_t identity = 0;
    if (readImuRegister(address, 0x00, identity) && identity == 0x05) {
      imuAddress = address;
      readImuRegister(address, 0x01, imuRevision);
      backlightPin = 46;
      Serial.printf("IMU: QMI8658 address=0x%02X WHO_AM_I=0x%02X revision=0x%02X\n",
                    imuAddress, identity, imuRevision);
      Serial.println("Board profile: ESP32-S3-LCD-1.47B, backlight GPIO46");
      return;
    }
  }
  Wire.end();
  Serial.println("IMU: QMI8658 not detected on SDA48/SCL47");
  Serial.println("Board profile: ESP32-S3-LCD-1.47, backlight GPIO48");
}

void command(uint8_t opcode, std::initializer_list<uint8_t> parameters = {}) {
  lcdSpi.beginTransaction(SPISettings(kSpiFrequency, MSBFIRST, SPI_MODE0));
  digitalWrite(kLcdCs, LOW);
  digitalWrite(kLcdDc, LOW);
  lcdSpi.write(opcode);
  if (parameters.size()) {
    digitalWrite(kLcdDc, HIGH);
    lcdSpi.writeBytes(parameters.begin(), parameters.size());
  }
  digitalWrite(kLcdCs, HIGH);
  lcdSpi.endTransaction();
}

void initializeDisplay() {
  pinMode(backlightPin, OUTPUT);
  digitalWrite(backlightPin, LOW);
  pinMode(kLcdCs, OUTPUT);
  pinMode(kLcdDc, OUTPUT);
  pinMode(kLcdReset, OUTPUT);
  digitalWrite(kLcdCs, HIGH);
  digitalWrite(kLcdReset, LOW);
  delay(50);
  digitalWrite(kLcdReset, HIGH);
  delay(120);
  lcdSpi.begin(kLcdClock, -1, kLcdMosi, kLcdCs);

  // Register values from Waveshare's Vernon_ST7789T reference initialization.
  command(0x11);  // Sleep out.
  delay(120);
  command(0x36, {0x48});  // X mirror + BGR, matching the ESP-IDF reference.
  command(0x3A, {0x55});  // 16-bit pixels.
  command(0xB0, {0x00, 0xE8});  // Reference RAM control: little-endian pixel data.
  command(0xB2, {0x0C, 0x0C, 0x00, 0x33, 0x33});
  command(0xB7, {0x75});
  command(0xBB, {0x1A});
  command(0xC0, {0x80});
  command(0xC2, {0x01, 0xFF});
  command(0xC3, {0x13});
  command(0xC4, {0x20});
  command(0xC6, {0x0F});
  command(0xD0, {0xA4, 0xA1});
  command(0xE0, {0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09, 0x38,
                 0x44, 0x4E, 0x3A, 0x17, 0x18, 0x2F, 0x30});
  command(0xE1, {0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14, 0x37,
                 0x44, 0x4D, 0x38, 0x15, 0x16, 0x2C, 0x2E});
  command(0x21);  // Panel inversion required by the reference driver.
  command(0x29);  // Display on; keep backlight off until pixels are ready.
  delay(20);
}

void drawFlashImage() {
  constexpr uint16_t endX = kXOffset + kDemoImageWidth - 1;
  constexpr uint16_t endY = kDemoImageHeight - 1;
  command(0x2A, {static_cast<uint8_t>(kXOffset >> 8),
                 static_cast<uint8_t>(kXOffset),
                 static_cast<uint8_t>(endX >> 8), static_cast<uint8_t>(endX)});
  command(0x2B, {0, 0, static_cast<uint8_t>(endY >> 8),
                 static_cast<uint8_t>(endY)});

  uint8_t row[kDemoImageWidth * 2];
  lcdSpi.beginTransaction(SPISettings(kSpiFrequency, MSBFIRST, SPI_MODE0));
  digitalWrite(kLcdCs, LOW);
  digitalWrite(kLcdDc, LOW);
  lcdSpi.write(0x2C);
  digitalWrite(kLcdDc, HIGH);
  for (size_t y = 0; y < kDemoImageHeight; ++y) {
    const uint8_t *source = kDemoImage + y * sizeof(row);
    // The asset is portable big-endian RGB565. RAMCTRL=0xE8 expects native
    // little-endian RGB565, as in the vendor's unswapped LVGL frame buffer.
    for (size_t x = 0; x < sizeof(row); x += 2) {
      row[x] = source[x + 1];
      row[x + 1] = source[x];
    }
    lcdSpi.writeBytes(row, sizeof(row));
  }
  digitalWrite(kLcdCs, HIGH);
  lcdSpi.endTransaction();

  // Fade in after the first complete frame, avoiding a bright startup flash.
  if (ledcAttach(backlightPin, 5000, 10)) {
    for (uint16_t duty = 0; duty <= 700; duty += 20) {
      ledcWrite(backlightPin, duty);
      delay(5);
    }
  } else {
    digitalWrite(backlightPin, HIGH);
  }
  Serial.printf("SCREEN_DEMO_READY: %ux%u, %u bytes from Flash, BL=%u\n",
                kDemoImageWidth, kDemoImageHeight, sizeof(kDemoImage), backlightPin);
}

void updateRgb() {
  static uint32_t lastPhase = UINT32_MAX;
  const uint32_t phase = (millis() / 2000) % 4;
  if (phase == lastPhase) return;
  lastPhase = phase;
  constexpr uint8_t colors[][3] = {{12, 0, 0}, {0, 12, 0}, {0, 0, 12}, {0, 8, 8}};
  rgbLedWrite(kRgbLed, colors[phase][0], colors[phase][1], colors[phase][2]);
  Serial.printf("RGB: GPIO38 R=%u G=%u B=%u\n", colors[phase][0],
                colors[phase][1], colors[phase][2]);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  const uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 2000) delay(10);
  Serial.println("\nBluetooth HomeKit / screen demo v1");
  Serial.printf("Chip=%s rev=%u Flash=%u PSRAM=%u\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getFlashChipSize(), ESP.getPsramSize());
  detectBoard();
  initializeDisplay();
  drawFlashImage();
  updateRgb();
}

void loop() {
  updateRgb();
  static uint32_t lastReport = 0;
  if (millis() - lastReport >= 10000) {
    lastReport = millis();
    Serial.printf("ALIVE: uptime=%lus heap=%u IMU=%s\n", millis() / 1000,
                  ESP.getFreeHeap(), imuAddress ? "QMI8658" : "not detected");
  }
  delay(20);
}
