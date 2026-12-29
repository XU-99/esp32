#include "../firmware/src/matrix/indicators.h"

#include <cassert>
#include <cstdio>

using namespace imu_matrix::matrix;

int main() {
  Limits limits{315, 75, 80};
  for (int sign : {-1, 1}) {
    const auto at = exceeded(limits, sign * 315, sign * 75, sign * 80);
    assert(!at.roll && !at.pitch && !at.yaw);
    const auto beyond = exceeded(limits, sign * 315.1f, sign * 75.1f, sign * 80.1f);
    assert(beyond.roll == sign && beyond.pitch == sign && beyond.yaw == sign);
  }
  for (const auto* cmd : {"!L 0 75 80", "!L 600 0 80", "!L 120 75 65536", "!L -5 6 7",
                          "!L 65536 33 40", "!L 100 40", "!L 100 40 4x", "!X 10 20 30"}) {
    assert(!set_limits(cmd, limits));
    assert(limits.roll_total_deg == 315 && limits.pitch_deg == 75 && limits.yaw_deg == 80);
  }
  assert(set_limits("!L 500 60 70", limits));
  const auto changed = exceeded(limits, 400, 65, -71);
  assert(changed.roll == 0 && changed.pitch == 1 && changed.yaw == -1);
  assert(set_limits("!L 315 360 540", limits));
  const auto turns = exceeded(limits, 0, -361, 541);
  assert(turns.pitch == -1 && turns.yaw == 1);

  constexpr const char* marker[] = {
      "........", "........", "........", "...WW...",
      "..WWWW..", "........", "........", "........",
  };
  // Column of each lit pixel for the two right-facing triangles, mirrored for left.
  constexpr int right[8] = {-1, 6, 7, 6, 6, 7, 6, -1};
  constexpr int right_inset[8] = {5, 6, 5, -1, -1, 5, 6, 5};
  const auto center = indicators({});
  assert(mounted_pixel(center, 5, 4) == Pixel::Off);
  assert(mounted_pixel(center, 5, 3) == Pixel::White);
  for (int r : {-1, 0, 1}) {
    for (int p : {-1, 0, 1}) {
      for (int y : {-1, 0, 1}) {
        const auto frame = indicators({r, p, y});
        const auto& triangle = r == -y ? right_inset : right;
        for (int row = 0; row < 8; ++row) {
          for (int col = 0; col < 8; ++col) {
            const auto pixel = frame[row][col];
            assert(mounted_pixel(frame, 7 - col, 7 - row) == pixel);
            assert((pixel == Pixel::White) == (marker[row][col] == 'W'));
            const bool roll = r && (r > 0 ? col : 7 - col) == triangle[row];
            const bool pitch = p && row == (p > 0 ? 0 : 7);
            const bool yaw = y && col == (y > 0 ? 0 : 7);
            assert((pixel == Pixel::Yellow) == (roll || pitch || yaw));
          }
        }
      }
    }
  }
  std::puts("Indicator tests passed (27 combinations)");
}
