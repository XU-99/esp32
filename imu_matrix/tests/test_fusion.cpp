#include "../firmware/src/imu/attitude.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <numbers>

namespace {

using imu_matrix::imu::Attitude;
constexpr float kRadPerDeg = std::numbers::pi_v<float> / 180;

struct Vector {
  float x, y, z;
};

constexpr Vector kUp{0, 0, 1};

Vector gravity(float display_roll, float pitch = 0) {
  const float r = (180 - display_roll) * kRadPerDeg;
  const float p = pitch * kRadPerDeg;
  return {-std::sin(p), std::sin(r) * std::cos(p), std::cos(r) * std::cos(p)};
}

void near(float actual, float expected) {
  if (!(std::abs(actual - expected) < 0.02f)) {
    std::fprintf(stderr, "Expected %.5f deg, got %.5f deg\n", expected, actual);
    std::abort();
  }
}

// Simulate sensor bias and a 100 Hz clock. Time is unsigned for millis() wraparound.
struct Fixture {
  Attitude attitude;
  std::uint32_t time_ms = 0;

  void feed(Vector accel, Vector rate = {}, std::uint32_t step_ms = 10) {
    time_ms += step_ms;
    attitude.update(time_ms, accel.x, accel.y, accel.z, rate.x - 3, rate.y + 1.5f, rate.z - 0.4f);
  }

  void feed_pitch(int roll, int pitch, int step) {
    const float r = (180 - roll) * kRadPerDeg;
    const float rate = step > 0 ? 100.0f : -100.0f;
    feed(gravity(roll, pitch), {0, rate * std::cos(r), -rate * std::sin(r)}, 10 * std::abs(step));
  }

  void calibrate(Vector accel = kUp) {
    for (int i = 0; i < 200; ++i) { feed(accel); }
    assert(!attitude.ready());
    feed(accel);
    assert(attitude.ready());
    near(attitude.yaw_deg(), 0);
  }

  void check_angles(float roll, float pitch, float yaw) const {
    const float shown = attitude.roll_deg();
    assert(shown >= -180 && shown < 180);
    near(std::remainder(shown - roll, 360.0f), 0);
    near(attitude.roll_total_deg(), roll);
    near(attitude.pitch_deg(), pitch);
    near(attitude.yaw_deg(), yaw);
  }
};

void tilted_yaw() {
  Fixture f;
  const Vector up{-0.5f, 0.75f, std::sqrt(3.0f) / 4};
  f.calibrate(up);
  f.check_angles(120, 30, 0);
  int yaw = 0;
  for (int target : {720, -720, 0}) {
    const int direction = target > yaw ? 1 : -1;
    const float rate = 100.0f * direction;
    while (yaw != target) {
      yaw += direction;
      f.feed(up, {rate * up.x, rate * up.y, rate * up.z});
      f.check_angles(120, 30, yaw);
    }
  }
}

void yaw_with_varying_pitch() {
  // Yaw at 100 deg/s while pitch varies twice per turn. The X rate alone
  // would report more than 315 degrees of twist at this inclination.
  for (int direction : {-1, 1}) {
    Fixture f;
    f.calibrate(gravity(0, 75));
    for (int i = 1; i <= 360; ++i) {
      const float mid = (2 * i - 1) * kRadPerDeg;
      const float pitch = 75 + 5 * std::sin(2 * i * kRadPerDeg);
      const float pitch_rate = 1000 * kRadPerDeg * std::cos(mid);
      const Vector u = gravity(0, 75 + 5 * std::sin(mid));
      const float yaw_rate = 100.0f * direction;
      f.feed(gravity(0, pitch), {yaw_rate * u.x, -pitch_rate, yaw_rate * u.z});
      f.check_angles(0, pitch, direction * i);
    }
  }
}

void gravity_recovery_preserves_turns() {
  Fixture f;
  f.calibrate({0, 0, -1});
  // Simulate a gyro that underestimates a real turn by 5 percent.
  for (int i = 1; i <= 370; ++i) { f.feed(gravity(i), {-95, 0, 0}); }
  float previous = f.attitude.roll_total_deg();
  for (int i = 0; i < 400; ++i) {
    f.feed(gravity(370));
    assert(std::abs(f.attitude.roll_total_deg() - previous) < 1);
    previous = f.attitude.roll_total_deg();
  }
  f.check_angles(370, 0, 0);
}

void nonzero_start_and_recalibration() {
  for (int sign : {-1, 1}) {
    Fixture f;
    f.calibrate(gravity(sign * 120));
    near(f.attitude.roll_total_deg(), sign * 120);
    for (int i = 121; i <= 320; ++i) {
      f.feed(gravity(sign * i), {-100.0f * sign, 0, 0});
      near(f.attitude.roll_total_deg(), sign * i);
    }
    near(f.attitude.roll_deg(), -sign * 40);
    f.attitude.recalibrate();
    f.calibrate(gravity(sign * 320));
    near(f.attitude.roll_total_deg(), sign * 320);
    for (int i = 319; i >= 0; --i) {
      f.feed(gravity(sign * i), {100.0f * sign, 0, 0});
      near(f.attitude.roll_total_deg(), sign * i);
    }
  }
}

void roll_turns() {
  Fixture f;
  f.calibrate({0, 0, -1});
  near(f.attitude.roll_deg(), 0);
  int total = 0;
  for (int target : {1080, -1080, 0}) {
    const int direction = target > total ? 1 : -1;
    while (total != target) {
      total += direction;
      const float roll = (180 - total) * kRadPerDeg;
      f.feed({0, std::sin(roll), std::cos(roll)}, {-100.0f * direction, 0, 0});
      f.check_angles(total, 0, 0);
    }
  }
}

void spatial_loops() {
  constexpr float root3 = std::numbers::sqrt3_v<float>;
  for (int direction : {-1, 1}) {
    for (int twist : {0, 60, -60, 300, -300, 360, -360}) {
      Fixture f;
      f.calibrate({0, 0, -1});
      // Rot((1,sqrt(3),0)/2, 2t) Rx(-t) closes with zero body X rate.
      // Adding Rx(-twist) leaves the path of the board's X axis unchanged.
      const float rate = direction * 50.0f;
      const float twist_rate = twist / 7.2f;
      for (int i = 1; i <= 720; ++i) {
        const float t = rate * i * 0.01f * kRadPerDeg;
        const float phase = (rate + twist_rate) * i * 0.01f * kRadPerDeg;
        const float mid = (rate + twist_rate) * (i - 0.5f) * 0.01f * kRadPerDeg;
        const float s = std::sin(2 * t) / 2, c = std::cos(2 * t);
        const Vector up{root3 * s, std::sin(phase) * c - std::cos(phase) * s,
                        -std::cos(phase) * c - std::sin(phase) * s};
        f.feed(up, {-twist_rate, root3 * rate * std::cos(mid), root3 * rate * std::sin(mid)});
        near(f.attitude.roll_total_deg(), twist * i / 720.0f);
      }
      for (int i = 0; i < 300; ++i) { f.feed(gravity(twist)); }
      near(f.attitude.roll_total_deg(), twist);
    }
  }
}

void pitch_crossings() {
  for (int roll : {0, 390, -390}) {
    Fixture f;
    f.calibrate({0, 0, -1});
    const int direction = roll < 0 ? -1 : 1;
    for (int i = 1; i <= std::abs(roll); ++i) {
      f.feed(gravity(direction * i), {-100.0f * direction, 0, 0});
    }
    const Vector up = gravity(roll);
    const int yaw = roll == 0 ? 0 : 370;
    for (int i = 0; i < yaw; ++i) { f.feed(up, {0, 100 * up.y, 100 * up.z}); }

    // A pure pitch turn keeps both roll and heading, even past vertical.
    int pitch = 0;
    const auto pitch_to = [&](int target, int step) {
      assert((target - pitch) % step == 0);
      const int delta = target > pitch ? step : -step;
      while (pitch != target) {
        pitch += delta;
        f.feed_pitch(roll, pitch, delta);
        f.check_angles(roll, pitch, yaw);
      }
    };
    pitch_to(720, 1);
    pitch_to(-720, 1);
    pitch_to(100, 20);  // Skip the entire vertical region between samples.
    pitch_to(80, 20);
    pitch_to(direction * 520, 1);

    // Gravity alone would map +/-520 degrees to +/-20 and shift roll by 180.
    const Vector tilted = gravity(roll, pitch);
    f.attitude.recalibrate();
    f.calibrate(tilted);
    f.check_angles(roll, pitch, 0);
    f.feed(tilted);
    f.check_angles(roll, pitch, 0);
    assert(!f.attitude.roll_held());
    f.attitude.reset();
    f.calibrate({0, 0, -1});
    f.check_angles(0, 0, 0);
  }
}

void twist_near_vertical(int twist, bool recalibrate) {
  Fixture f;
  f.calibrate({0, 0, -1});
  for (int i = 1; i <= 87; ++i) { f.feed(gravity(0, i), {0, -100, 0}); }
  for (int i = 1; i <= twist; ++i) {
    f.feed(gravity(i, 87), {-100, 0, 0});
    assert(f.attitude.roll_held());
    f.check_angles(0, 87, 0);
  }
  if (recalibrate) {
    f.attitude.recalibrate();
    f.calibrate(gravity(twist, 87));
  }
  // Recover the actual twist on either side of vertical.
  for (int i = 88; i <= 96; ++i) { f.feed_pitch(twist, i, 1); }
  f.check_angles(twist, 96, 0);
  for (int i = 95; i >= 0; --i) { f.feed_pitch(twist, i, -1); }
  f.check_angles(twist, 0, 0);
}

void roll_near_vertical() {
  for (int twist : {40, 120}) {
    twist_near_vertical(twist, false);
    twist_near_vertical(twist, true);
  }
  // A vertical start has no heading until the first observable tilt.
  for (int sign : {-1, 1}) {
    Fixture f;
    f.calibrate({-1.0f * sign, 0, 0});
    assert(!f.attitude.has_roll());
    for (int i = 89; i >= 75; --i) { f.feed(gravity(0, sign * i), {0, 100.0f * sign, 0}); }
    assert(f.attitude.has_roll());
    f.check_angles(0, sign * 75, 0);
  }
}

void clock_and_reset() {
  Fixture f;
  f.time_ms = UINT32_MAX - 1000;
  f.calibrate();
  near(f.attitude.roll_deg(), -180);
  f.feed({0, -0.5f, std::sqrt(3.0f) / 2}, {-120, 0, 0}, Attitude::kMaxGapMs);
  near(f.attitude.roll_total_deg(), -150);
  f.feed(kUp, {}, Attitude::kMaxGapMs + 1);
  assert(!f.attitude.ready());
  near(f.attitude.roll_total_deg(), 0);
  for (int i = 0; i < 200; ++i) { f.feed(kUp); }
  assert(f.attitude.ready());
  near(f.attitude.roll_total_deg(), -180);
  f.attitude.reset();
  assert(!f.attitude.ready());
  for (int i = 0; i < 150; ++i) { f.feed(kUp); }
  f.time_ms += 300;
  f.calibrate();
}

void reject_moving_start() {
  Fixture f;
  for (int i = 0; i <= 200; ++i) { f.feed({0, 0, 1.3f}); }
  assert(!f.attitude.ready());
  for (int i = 0; i <= 200; ++i) { f.feed(kUp, {0, 0, 10}); }
  assert(!f.attitude.ready());
  f.attitude.reset();
  for (int i = 0; i <= 200; ++i) { f.feed(kUp, {0, 0, i > 140 ? 15.0f : 0.0f}); }
  assert(!f.attitude.ready());  // The overall rate is low, but the final quarter moved.
  for (int i = 0; i < 300; ++i) { f.feed(kUp, {0, 0, i == 150 ? 90.0f : 0.0f}); }
  assert(!f.attitude.ready());
  f.feed({0.25f, 0, 1});
  for (int i = 0; i < 200; ++i) {
    f.feed(kUp, {0, i % 2 ? 16.0f : -16.0f, 0});
    assert(!f.attitude.ready());
  }
  f.feed(kUp);
  assert(f.attitude.ready());
}

void circle_without_twist() {
  // Horizontal acceleration at 0.3 g still passes a 15% gravity norm check.
  for (int start : {0, 87}) {
    for (int direction : {-1, 1}) {
      Fixture f;
      const auto up = gravity(start);
      f.calibrate(up);
      for (int i = 0; i < 300; ++i) {
        const float phase = 3.6f * i * kRadPerDeg;
        const float a = i < 100 ? 0.3f : 0.0f;
        const float lateral = direction * a * std::sin(phase);
        f.feed({a * std::cos(phase), up.y - lateral * up.z, up.z + lateral * up.y});
        near(f.attitude.roll_total_deg(), start);
        near(f.attitude.pitch_deg(), 0);
      }
    }
  }
}

void acceleration_near_vertical() {
  // A linear push can change apparent up by 24 degrees with no change in
  // magnitude. Even after it ends, a false pole crossing can leave yaw off by 180.
  for (int sign : {-1, 1}) {
    for (int frames : {50, 500}) {
      Fixture f;
      const Vector up = gravity(0, sign * 84);
      f.calibrate(up);
      for (int i = 0; i < frames + 400; ++i) {
        f.feed(i < frames ? gravity(161, sign * 72) : up);
        f.check_angles(0, sign * 84, 0);
        assert(!f.attitude.roll_held());
      }
    }
  }
}

void accelerate_and_brake() {
  Fixture f;
  f.calibrate({0, 0, -1});
  for (float acceleration : {0.5f, -0.5f, 0.0f}) {
    for (int i = 0; i < 100; ++i) {
      f.feed({0, acceleration, -1});
      f.check_angles(0, 0, 0);
    }
  }
}

void fast_flip_with_translation() {
  for (int sign : {-1, 1}) {
    for (bool roll : {false, true}) {
      Fixture f;
      f.calibrate({0, 0, -1});
      for (int i = 1; i <= 40; ++i) {
        const float angle = sign * 4.5f * i;
        const Vector up = gravity(roll ? angle : 0, roll ? 0 : angle);
        const float rate = sign * -450.0f;
        f.feed({up.x + 0.35f, up.y + 0.15f, up.z}, roll ? Vector{rate, 0, 0} : Vector{0, rate, 0});
        if (roll) { near(f.attitude.roll_total_deg(), angle); }
        else { near(f.attitude.pitch_deg(), angle); }
      }
      f.check_angles(roll ? sign * 180 : 0, roll ? 0 : sign * 180, 0);
    }
  }
}

void gravity_correction() {
  Fixture f;
  f.calibrate();
  f.feed({2, 0, 1});
  near(f.attitude.pitch_deg(), 0);
  for (int i = 0; i < 400; ++i) { f.feed({0.5f, 0, std::sqrt(3.0f) / 2}); }
  near(f.attitude.pitch_deg(), -30);
}

}  // namespace

int main() {
  tilted_yaw();
  yaw_with_varying_pitch();
  gravity_recovery_preserves_turns();
  nonzero_start_and_recalibration();
  roll_turns();
  spatial_loops();
  pitch_crossings();
  roll_near_vertical();
  clock_and_reset();
  reject_moving_start();
  circle_without_twist();
  acceleration_near_vertical();
  accelerate_and_brake();
  fast_flip_with_translation();
  gravity_correction();
  std::puts("Fusion tests passed");
}
