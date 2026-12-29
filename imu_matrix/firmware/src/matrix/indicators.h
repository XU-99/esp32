#pragma once

#include <array>
#include <cstdint>

namespace imu_matrix::matrix {

struct Limits {
  std::uint16_t roll_total_deg, pitch_deg, yaw_deg;

  constexpr bool valid() const {
    return roll_total_deg > 0 && pitch_deg > 0 && yaw_deg > 0;
  }
};

// All three fields are replaced together after validating the whole USB command.
bool set_limits(const char* command, Limits& limits);

struct Edges {
  int roll, pitch, yaw;  // Sign of the exceeded angle, 0 inside the limit.
};

Edges exceeded(const Limits& limits, float roll_total_deg, float pitch_deg, float yaw_deg);

enum class Pixel : std::uint8_t { Off, White, Yellow };
using Frame = std::array<std::array<Pixel, 8>, 8>;
Frame indicators(Edges edges);

// The forward edge on this board is opposite the first physical LED row.
constexpr Pixel mounted_pixel(const Frame& frame, int x, int y) {
  return frame[7 - y][7 - x];
}

}  // namespace imu_matrix::matrix
