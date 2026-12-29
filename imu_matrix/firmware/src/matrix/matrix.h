#pragma once

#include <cstdint>
#include "../board/board_config.h"

namespace imu_matrix {
namespace matrix {

struct Color {
  std::uint8_t red, green, blue;
};

class Matrix {
 public:
  bool begin();
  void clear();
  void fill(Color color);
  void setIndex(int index, Color color);
  void setPixel(int x, int y, Color color);
  bool show();
  void setMaxChannel(std::uint8_t value) { maxChannel_ = value > 16 ? 16 : value; }
  std::uint8_t maxChannel() const { return maxChannel_; }
  void toggleColorOrder() { rgbOrder_ = !rgbOrder_; }
  void toggleSerpentine() { serpentine_ = !serpentine_; }
  void rotate() { rotation_ = (rotation_ + 1) % 4; }
  const char* colorOrder() const { return rgbOrder_ ? "RGB" : "GRB"; }
  bool serpentine() const { return serpentine_; }
  int rotation() const { return rotation_; }
  std::uint32_t frames() const { return frames_; }
  std::uint32_t errors() const { return errors_; }

 private:
  Color pixels_[board::kMatrixLedCount]{};
  bool ready_ = false;
  std::uint8_t maxChannel_ = 1;
  bool rgbOrder_ = true;  // Official Color/Game demo; visually confirm on device.
  bool serpentine_ = false;
  int rotation_ = 0;
  std::uint32_t frames_ = 0, errors_ = 0;
};

}  // namespace matrix
}  // namespace imu_matrix
