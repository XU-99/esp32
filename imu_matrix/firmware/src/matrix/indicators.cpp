#include "indicators.h"

#include <charconv>
#include <cstring>

namespace imu_matrix::matrix {
namespace {

int side(float angle, int limit) {
  if (angle > limit) { return 1; }
  if (angle < -limit) { return -1; }
  return 0;
}

}  // namespace

bool set_limits(const char* command, Limits& limits) {
  if (std::strncmp(command, "!L ", 3) != 0) { return false; }
  Limits candidate{};
  const char* end = command + std::strlen(command);
  const char* p = command + 2;
  for (auto* field : {&candidate.roll_total_deg, &candidate.pitch_deg, &candidate.yaw_deg}) {
    if (p == end || *p != ' ') { return false; }
    const auto result = std::from_chars(p + 1, end, *field);
    if (result.ec != std::errc{}) { return false; }
    p = result.ptr;
  }
  if (p != end || !candidate.valid()) { return false; }
  limits = candidate;
  return true;
}

Edges exceeded(const Limits& limits, float roll_total_deg, float pitch_deg, float yaw_deg) {
  return {side(roll_total_deg, limits.roll_total_deg), side(pitch_deg, limits.pitch_deg),
          side(yaw_deg, limits.yaw_deg)};
}

Frame indicators(Edges edges) {
  Frame frame{};
  // The short side of the trapezoid faces forward (logical row zero).
  frame[3][3] = frame[3][4] = Pixel::White;
  for (int x = 2; x <= 5; ++x) { frame[4][x] = Pixel::White; }

  if (edges.pitch) {
    frame[edges.pitch > 0 ? 0 : 7].fill(Pixel::Yellow);
  }
  // Positive yaw lights the left edge. Keep reported angles and signs unchanged.
  const int yaw_side = -edges.yaw;
  if (yaw_side) {
    const int x = yaw_side > 0 ? 7 : 0;
    for (auto& row : frame) { row[x] = Pixel::Yellow; }
  }
  if (edges.roll) {
    // Reserve the outer column for a simultaneous yaw stripe. A yellow
    // chevron tail may share one pixel with a horizontal yellow line.
    const bool inset = edges.roll == yaw_side;
    int tip = edges.roll > 0 ? 7 : 0;
    if (inset) { tip -= edges.roll; }
    const int upper = inset ? 1 : 2;
    for (int y : {upper, 7 - upper}) {
      frame[y][tip] = Pixel::Yellow;
      frame[y - 1][tip - edges.roll] = frame[y + 1][tip - edges.roll] = Pixel::Yellow;
    }
  }
  return frame;
}

}  // namespace imu_matrix::matrix
