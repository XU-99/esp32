#include "matrix.h"

#include <Arduino.h>
#include <esp32-hal-rmt.h>

namespace imu_matrix {
namespace matrix {
namespace {
constexpr std::uint8_t kMaxChannel = 16;
constexpr int kFrameSymbols = board::kMatrixLedCount * 24;
rmt_data_t signal[kFrameSymbols + 1];

std::uint8_t limit(std::uint8_t value) {
  return value > kMaxChannel ? kMaxChannel : value;
}
}  // namespace

bool Matrix::begin() {
  ready_ = rmtInit(board::kMatrixDataPin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_2, 20000000);
  if (!ready_) return false;
  if (!rmtSetEOT(board::kMatrixDataPin, LOW)) {
    rmtDeinit(board::kMatrixDataPin);
    ready_ = false;
    return false;
  }
  clear();
  return show();
}

void Matrix::clear() { fill({0, 0, 0}); }

void Matrix::fill(Color color) {
  for (int i = 0; i < board::kMatrixLedCount; ++i) setIndex(i, color);
}

void Matrix::setIndex(int index, Color color) {
  if (index < 0 || index >= board::kMatrixLedCount) return;
  pixels_[index] = {limit(color.red), limit(color.green), limit(color.blue)};
}

void Matrix::setPixel(int x, int y, Color color) {
  if (x < 0 || x >= board::kMatrixWidth || y < 0 || y >= board::kMatrixHeight) return;
  for (int turn = 0; turn < rotation_; ++turn) {
    const int previousX = x;
    x = board::kMatrixWidth - 1 - y;
    y = previousX;
  }
  if (serpentine_ && (y % 2 != 0)) x = board::kMatrixWidth - 1 - x;
  setIndex(y * board::kMatrixWidth + x, color);
}

bool Matrix::show() {
  if (!ready_) return false;
  int symbol = 0;
  for (const auto& pixel : pixels_) {
    const Color dimmed = {
        pixel.red > maxChannel_ ? maxChannel_ : pixel.red,
        pixel.green > maxChannel_ ? maxChannel_ : pixel.green,
        pixel.blue > maxChannel_ ? maxChannel_ : pixel.blue};
    const std::uint8_t channels[] = {
        rgbOrder_ ? dimmed.red : dimmed.green,
        rgbOrder_ ? dimmed.green : dimmed.red,
        dimmed.blue};
    for (const auto channel : channels) {
      for (int bit = 7; bit >= 0; --bit) {
        // 20 MHz: 50 ns/tick, 25 ticks/bit = 800 kHz.
        const unsigned highTicks = (channel & (1U << bit)) ? 16U : 8U;
        signal[symbol].val = 0;
        signal[symbol].level0 = 1;
        signal[symbol].duration0 = highTicks;
        signal[symbol].duration1 = 25U - highTicks;
        ++symbol;
      }
    }
  }
  // An explicit 300 us LOW latch interval after every complete frame.
  signal[symbol].val = 0;
  signal[symbol].duration0 = 3000;
  signal[symbol].duration1 = 3000;
  if (!rmtWrite(board::kMatrixDataPin, signal, kFrameSymbols + 1, 100)) {
    ++errors_;
    return false;
  }
  ++frames_;
  return true;
}

}  // namespace matrix
}  // namespace imu_matrix
