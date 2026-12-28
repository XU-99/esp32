#include "display.h"

#include <Arduino.h>
#include <SPI.h>
#include <initializer_list>
#include <stdio.h>

namespace display {
namespace {

constexpr uint8_t kClock = 40;
constexpr uint8_t kMosi = 45;
constexpr uint8_t kChipSelect = 42;
constexpr uint8_t kDataCommand = 41;
constexpr uint8_t kReset = 39;
constexpr uint8_t kBacklight = 48;
constexpr uint16_t kWidth = 172;
constexpr uint16_t kHeight = 320;
constexpr uint16_t kChunkWidth = 86;
constexpr uint16_t kXOffset = 34;
constexpr uint32_t kFrequency = 12000000;
static_assert(kWidth % kChunkWidth == 0, "Pixel chunks must fill each row");

constexpr uint16_t kBackground = 0x0841;
constexpr uint16_t kBorder = 0x2945;
constexpr uint16_t kWhite = 0xFFFF;
constexpr uint16_t kMuted = 0x9CF3;
constexpr uint16_t kAccent = 0x4DDF;
constexpr uint16_t kLive = 0x6ECA;
constexpr uint16_t kWarning = 0xFD47;

SPIClass lcd(HSPI);
bool ready = false;
bool backlightOn = false;

constexpr char kBulb[] = "\x7f";

// Printable ASCII and a bulb, five vertical columns per glyph, LSB first.
const uint8_t kFont[][5] PROGMEM = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00},
    {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00},
    {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08},
    {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E},
    {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E},
    {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41},
    {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F},
    {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07},
    {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00},
    {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78},
    {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18},
    {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00},
    {0x20,0x40,0x44,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78},
    {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08}, {0x08,0x14,0x14,0x18,0x7C},
    {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C},
    {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C},
    {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00},
    {0x10,0x08,0x08,0x10,0x08}, {0x06,0x29,0x71,0x29,0x06},
};
static_assert(sizeof(kFont) / sizeof(kFont[0]) == 96, "Display glyph count");

struct TextRun {
  const char *text;
  uint16_t y;
  uint16_t color;
  uint8_t x;
  uint8_t scale;
  uint8_t length;
};

struct Scene {
  TextRun runs[36];
  uint8_t count = 0;

  void add(const char *text, uint8_t length, uint8_t x, uint16_t y,
           uint8_t scale, uint16_t color) {
    if (text == nullptr || length == 0 || count >= 36) return;
    runs[count++] = {text, y, color, x, scale, length};
  }
};

size_t boundedLength(const char *text, size_t limit) {
  if (text == nullptr) return 0;
  size_t length = 0;
  while (length < limit && text[length] != '\0') ++length;
  return length;
}

// Text longer than its allotted width is marked with an ellipsis.
void addClipped(Scene &scene, const char *text, uint8_t capacity, uint8_t x,
                uint16_t y, uint8_t scale, uint16_t color) {
  if (text == nullptr || text[0] == '\0') text = "-";
  const size_t length = boundedLength(text, static_cast<size_t>(capacity) + 1);
  if (length <= capacity) {
    scene.add(text, static_cast<uint8_t>(length), x, y, scale, color);
  } else {
    const uint8_t visible = capacity > 3 ? capacity - 3 : 0;
    scene.add(text, visible, x, y, scale, color);
    scene.add("...", 3, static_cast<uint8_t>(x + visible * 6 * scale), y,
              scale, color);
  }
}

// SSIDs have at most 32 bytes and Wi-Fi passwords at most 63 bytes, so they
// fit in the two and three lines allocated here. Longer input is abbreviated.
void addWrapped(Scene &scene, const char *label, const char *text, uint16_t y,
                uint8_t lines) {
  scene.add(label, 5, 6, y, 1, kMuted);
  if (text == nullptr || text[0] == '\0') text = "-";
  const size_t first = boundedLength(text, 21);
  scene.add(text, static_cast<uint8_t>(first), 42, y, 1, kWhite);
  text += first;
  for (uint8_t line = 1; line < lines && *text != '\0'; ++line) {
    const uint16_t row = y + line * 10;
    if (line + 1 == lines) {
      addClipped(scene, text, 27, 6, row, 1, kWhite);
    } else {
      const size_t length = boundedLength(text, 27);
      scene.add(text, static_cast<uint8_t>(length), 6, row, 1, kWhite);
      text += length;
    }
  }
}

void command(uint8_t opcode, std::initializer_list<uint8_t> parameters = {}) {
  lcd.beginTransaction(SPISettings(kFrequency, MSBFIRST, SPI_MODE0));
  digitalWrite(kChipSelect, LOW);
  digitalWrite(kDataCommand, LOW);
  lcd.write(opcode);
  if (parameters.size() != 0) {
    digitalWrite(kDataCommand, HIGH);
    lcd.writeBytes(parameters.begin(), parameters.size());
  }
  digitalWrite(kChipSelect, HIGH);
  lcd.endTransaction();
}

void prepareWindow() {
  const uint16_t endX = kXOffset + kWidth - 1;
  const uint16_t endY = kHeight - 1;
  command(0x2A, {static_cast<uint8_t>(kXOffset >> 8),
                 static_cast<uint8_t>(kXOffset),
                 static_cast<uint8_t>(endX >> 8), static_cast<uint8_t>(endX)});
  command(0x2B, {0, 0, static_cast<uint8_t>(endY >> 8),
                 static_cast<uint8_t>(endY)});
}

void number(char *result, size_t capacity, float value, bool present) {
  if (!present || !(value >= -1000.0f && value <= 1000.0f)) {
    snprintf(result, capacity, "-");
    return;
  }
  const bool negative = value < 0.0f;
  const float magnitude = negative ? -value : value;
  const unsigned long tenths = static_cast<unsigned long>(magnitude * 10.0f + 0.5f);
  snprintf(result, capacity, "%s%lu.%lu", negative ? "-" : "",
           tenths / 10, tenths % 10);
}

const char *readingStatus(bool present, bool fresh) {
  return !present ? "WAITING" : fresh ? "LIVE" : "STALE";
}

uint16_t statusColor(bool present, bool fresh) {
  return !present ? kMuted : fresh ? kLive : kWarning;
}

void writeChunk(const Scene &scene, uint16_t y, uint16_t xOffset, uint8_t *pixels) {
  const uint16_t background = (y == 28 || y == 194) ? kBorder :
                              (y < 3 ? kAccent : kBackground);
  for (uint16_t x = 0; x < kChunkWidth; ++x) {
    pixels[x * 2] = static_cast<uint8_t>(background);
    pixels[x * 2 + 1] = static_cast<uint8_t>(background >> 8);
  }

  for (uint8_t i = 0; i < scene.count; ++i) {
    const TextRun &run = scene.runs[i];
    if (y < run.y || y >= run.y + 7 * run.scale) continue;
    const uint8_t glyphRow = (y - run.y) / run.scale;
    for (uint8_t ch = 0; ch < run.length; ++ch) {
      uint8_t glyph = static_cast<uint8_t>(run.text[ch]);
      if ((glyph < 32 || glyph > 126) && run.text != kBulb) glyph = '?';
      for (uint8_t column = 0; column < 5; ++column) {
        if ((pgm_read_byte(&kFont[glyph - 32][column]) & (1u << glyphRow)) == 0)
          continue;
        const uint16_t startX = run.x + (ch * 6 + column) * run.scale;
        for (uint8_t dx = 0; dx < run.scale; ++dx) {
          const uint16_t x = startX + dx;
          if (x < xOffset || x >= xOffset + kChunkWidth) continue;
          const uint16_t pixel = x - xOffset;
          pixels[pixel * 2] = static_cast<uint8_t>(run.color);
          pixels[pixel * 2 + 1] = static_cast<uint8_t>(run.color >> 8);
        }
      }
    }
  }
}

}  // namespace

void begin() {
  pinMode(kBacklight, OUTPUT);
  digitalWrite(kBacklight, LOW);
  pinMode(kChipSelect, OUTPUT);
  pinMode(kDataCommand, OUTPUT);
  pinMode(kReset, OUTPUT);
  digitalWrite(kChipSelect, HIGH);
  digitalWrite(kReset, LOW);
  delay(50);
  digitalWrite(kReset, HIGH);
  delay(120);
  lcd.begin(kClock, -1, kMosi, kChipSelect);

  command(0x11);
  delay(120);
  command(0x36, {0x48});
  command(0x3A, {0x55});
  command(0xB0, {0x00, 0xE8});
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
  command(0x21);
  command(0x29);
  delay(20);
  ready = true;
  backlightOn = false;
}

void render(const sensor::Snapshot &snapshot, const plug::Snapshot &lamp,
            const NetworkView &network, uint32_t now) {
  if (!ready) return;
  char temperature[16];
  char humidity[16];
  char battery[24];
  number(temperature, sizeof(temperature), snapshot.temperatureC,
         snapshot.hasTemperature);
  number(humidity, sizeof(humidity), snapshot.humidityPercent,
         snapshot.hasHumidity);
  if (snapshot.hasBattery) {
    snprintf(battery, sizeof(battery), "BATTERY: %u%%%s",
             static_cast<unsigned>(snapshot.batteryPercent),
             snapshot.batteryFresh(now) ? "" : " OLD");
  } else {
    snprintf(battery, sizeof(battery), "BATTERY: -");
  }

  const bool tempFresh = snapshot.temperatureFresh(now);
  const bool humidityFresh = snapshot.humidityFresh(now);
  const bool stale = (snapshot.hasTemperature && !tempFresh) ||
                     (snapshot.hasHumidity && !humidityFresh);
  const char *overall = snapshot.fresh(now) ? "LIVE" : stale ? "STALE" : "WAIT";
  const uint16_t overallColor = snapshot.fresh(now) ? kLive : stale ? kWarning : kMuted;
  Scene scene;
  scene.add("BTH_3328EF", 10, 6, 8, 2, kAccent);
  addClipped(scene, overall, 5, 136, 12, 1, overallColor);
  scene.add("TEMPERATURE", 11, 6, 38, 1, kMuted);
  addClipped(scene, readingStatus(snapshot.hasTemperature, tempFresh), 7,
             124, 38, 1, statusColor(snapshot.hasTemperature, tempFresh));
  addClipped(scene, temperature, 6, 6, 51, 4, kWhite);
  scene.add("C", 1, static_cast<uint8_t>(8 + boundedLength(temperature, 6) * 24),
            65, 2, kAccent);
  scene.add("HUMIDITY", 8, 6, 88, 1, kMuted);
  addClipped(scene, readingStatus(snapshot.hasHumidity, humidityFresh), 7,
             124, 88, 1, statusColor(snapshot.hasHumidity, humidityFresh));
  addClipped(scene, humidity, 5, 6, 101, 4, kWhite);
  scene.add("%", 1, static_cast<uint8_t>(8 + boundedLength(humidity, 5) * 24),
            115, 2, kAccent);
  addClipped(scene, battery, 27, 6, 142, 1, kWhite);
  const char *wifi = network.wifiConnected ? "WIFI: CONNECTED" : "WIFI: OFFLINE";
  addClipped(scene, wifi, 27, 6, 156, 1, network.wifiConnected ? kLive : kWarning);
  scene.add("IP:", 3, 6, 168, 1, kMuted);
  addClipped(scene, network.address, 23, 30, 168, 1, kWhite);
  const char *pairing = network.paired ? "HOME: PAIRED" : "HOME: NOT PAIRED";
  addClipped(scene, pairing, 27, 6, 180, 1, network.paired ? kLive : kMuted);

  if (network.statusText != nullptr && network.statusText[0] != '\0') {
    addClipped(scene, network.statusText, 27, 6, 198, 1, kWarning);
  }
  if (network.setupActive) {
    scene.add("WIFI SETUP", 10, 6, 208, 1, kAccent);
    addWrapped(scene, "SSID:", network.setupSsid, 220, 2);
    addWrapped(scene, "PASS:", network.setupPassword, 240, 3);
    scene.add("OPEN 192.168.4.1", 16, 6, 270, 1, kWhite);
  }
  if (!network.paired) {
    scene.add("PAIRING CODE", 12, 6, network.setupActive ? 282 : 210, 1, kMuted);
    if (network.pairingCode == nullptr || network.pairingCode[0] == '\0') {
      scene.add("USE YOUR CODE", 13, 6, network.setupActive ? 296 : 226, 1, kWhite);
    } else {
      addClipped(scene, network.pairingCode, 13, 6,
                 network.setupActive ? 296 : 226, 2, kWhite);
    }
  }
  if (network.paired && !network.setupActive) {
    const bool online = network.wifiConnected && lamp.online;
    const char *state = !lamp.configured ? "NOT SET" : !online ? "OFFLINE" :
                        lamp.on ? "ON" : "OFF";
    scene.add(kBulb, 1, 6, 223, 2, online && lamp.on ? kWarning : kMuted);
    addClipped(scene, state, 12, 24, 223, 2, online ? kWhite : kMuted);
  }
  if (!network.setupActive && network.wifiConnected) {
    scene.add("STATUS / UPDATE", 15, 6, 260, 1, kAccent);
    scene.add("WEB PORT: 8080", 14, 6, 276, 1, kWhite);
    scene.add("OPEN IP:8080", 12, 6, 292, 1, kMuted);
  }

  prepareWindow();
  uint8_t pixels[kChunkWidth * 2];
  lcd.beginTransaction(SPISettings(kFrequency, MSBFIRST, SPI_MODE0));
  digitalWrite(kChipSelect, LOW);
  digitalWrite(kDataCommand, LOW);
  lcd.write(0x2C);
  digitalWrite(kDataCommand, HIGH);
  for (uint16_t y = 0; y < kHeight; ++y) {
    for (uint16_t x = 0; x < kWidth; x += kChunkWidth) {
      writeChunk(scene, y, x, pixels);
      lcd.writeBytes(pixels, sizeof(pixels));
    }
  }
  digitalWrite(kChipSelect, HIGH);
  lcd.endTransaction();
  if (!backlightOn) {
    if (ledcAttach(kBacklight, 5000, 10)) {
      ledcWrite(kBacklight, 700);
    } else {
      digitalWrite(kBacklight, HIGH);
    }
    backlightOn = true;
  }
}

}  // namespace display
