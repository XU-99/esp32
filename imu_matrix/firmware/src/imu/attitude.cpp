#include "attitude.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace imu_matrix::imu {
namespace {

constexpr float kRadPerDeg = std::numbers::pi_v<float> / 180;
constexpr float kGravityToleranceG = 0.15f;
// Chord length between unit vectors, approximately 1.15 degrees.
constexpr float kGravityErrorScale = 0.020f;
constexpr float kStillAccelToleranceG = 0.025f;
// A 0.05 chord corresponds to about 2.9 degrees of unexplained tilt.
constexpr float kMaxInnovation = 0.05f;
constexpr float kRecoveryNormToleranceG = 0.06f;
constexpr float kRecoveryGain = 5.0f;  // 1/s
constexpr float kMaxRecoveryDps = 60;
constexpr float kRecoveryEnd = 0.001f;  // About 0.06 degrees.
constexpr std::uint32_t kStillAccelMs = 220;
constexpr float kGravityGain = 2.0f;  // 1/s
constexpr std::uint32_t kCalibrationMs = 2000;
constexpr float kHoldPitchDeg = 85;
constexpr float kPolePitchDeg = 88;
// Hysteresis on the fraction of angular velocity perpendicular to world up.
constexpr float kEnterYaw = 0.30f;
constexpr float kLeaveYaw = 0.42f;
constexpr float kQuietRateDps = 2;
constexpr float kQuietSeconds = 0.2f;
constexpr float kRollCorrectionDps = 90;

float wrap_deg(float angle) {
  if (angle >= 180) { return angle - 360; }
  if (angle < -180) { return angle + 360; }
  return angle;
}

float nearest_turn(float angle, float reference) {
  return angle + 360 * std::round((reference - angle) / 360);
}

struct Angles {
  float roll, pitch, yaw;

  Angles near(Angles last) const {
    return {nearest_turn(roll, last.roll), nearest_turn(pitch, last.pitch),
            nearest_turn(yaw, last.yaw)};
  }

  float distance_squared(Angles last) const {
    const float dr = roll - last.roll, dp = pitch - last.pitch, dy = yaw - last.yaw;
    return dr * dr + dp * dp + dy * dy;
  }
};

float sensor_roll(float display_roll) {
  return (180 - std::remainder(display_roll, 360.0f)) * kRadPerDeg;
}

}  // namespace

void Attitude::reset() {
  recalibrate();
  have_roll_ = roll_held_ = false;
  reference_roll_ = roll_total_deg_ = twist_deg_ = pitch_deg_ = 0;
}

void Attitude::recalibrate() {
  ready_ = false;
  count_ = start_ = 0;
  yaw_deg_ = reference_yaw_ = yaw_zero_ = 0;
  quiet_seconds_ = 0;
  yaw_dominant_ = false;
  stable_ms_ = 0;
  stable_accel_ = {};
  recovering_tilt_ = false;
}

float Attitude::roll_deg() const {
  return wrap_deg(std::remainder(roll_total_deg_, 360.0f));
}

bool Attitude::calibrate(const Capture& sample) {
  const auto at = [this](std::size_t index) -> const Capture& {
    return window_[(start_ + index) % kCapacity];
  };
  // Keep the shortest trailing window spanning at least two seconds.
  while (count_ == kCapacity ||
         (count_ > 1 && sample.time_ms - at(1).time_ms >= kCalibrationMs)) {
    start_ = (start_ + 1) % kCapacity;
    --count_;
  }
  window_[(start_ + count_) % kCapacity] = sample;
  ++count_;
  if (sample.time_ms - at(0).time_ms < kCalibrationMs) { return false; }

  Vector accel{}, bias{};
  for (std::size_t i = 0; i < count_; ++i) {
    accel = accel + at(i).accel;
    bias = bias + at(i).gyro;
  }
  accel = accel * (1.0f / count_);
  bias = bias * (1.0f / count_);
  if (std::abs(std::sqrt(accel.norm_squared()) - 1) > kGravityToleranceG ||
      bias.norm_squared() > 6 * 6) {
    return false;
  }

  // Allow short desk vibrations. A sustained yaw turn shifts a quarter's mean
  // rate even when the accelerometer sees no change in gravity.
  for (std::size_t part = 0; part < 4; ++part) {
    const auto begin = part * count_ / 4;
    const auto end = (part + 1) * count_ / 4;
    Vector rate{};
    for (auto i = begin; i < end; ++i) {
      const auto& s = at(i);
      if ((s.accel - accel).norm_squared() > 0.1f * 0.1f ||
          (s.gyro - bias).norm_squared() > 25 * 25) {
        return false;
      }
      rate = rate + s.gyro;
    }
    if ((rate * (1.0f / (end - begin)) - bias).norm_squared() > 1.5f * 1.5f) {
      return false;
    }
  }

  // Select the same pitch branch before rebuilding a zero-yaw quaternion.
  update_angles(accel, 0);
  const float pitch = std::remainder(pitch_deg_, 360.0f) * kRadPerDeg;
  // Rebuild from measured gravity even if displayed roll is held near vertical.
  float roll = std::atan2(accel.y, accel.z);
  if (std::abs(std::cos(pitch)) < 1e-5f && have_roll_) {
    roll = sensor_roll(reference_roll_);
  } else if (std::abs(pitch) > std::numbers::pi_v<float> / 2) {
    roll += std::numbers::pi_v<float>;
  }
  const float cr = std::cos(roll / 2), sr = std::sin(roll / 2);
  const float cp = std::cos(pitch / 2), sp = std::sin(pitch / 2);
  w_ = cr * cp;
  x_ = sr * cp;
  y_ = cr * sp;
  z_ = -sr * sp;
  bias_ = bias;
  return true;
}

void Attitude::rotate(Vector rate, float dt) {
  const float speed = std::sqrt(rate.norm_squared());
  if (speed == 0) { return; }
  const float half_angle = speed * dt / 2;
  const float c = std::cos(half_angle);
  const Vector d = rate * (std::sin(half_angle) / speed);
  const float w = w_ * c - x_ * d.x - y_ * d.y - z_ * d.z;
  const float x = x_ * c + w_ * d.x + y_ * d.z - z_ * d.y;
  const float y = y_ * c + w_ * d.y + z_ * d.x - x_ * d.z;
  const float z = z_ * c + w_ * d.z + x_ * d.y - y_ * d.x;
  const float scale = 1 / std::sqrt(w * w + x * x + y * y + z * z);
  w_ = w * scale;
  x_ = x * scale;
  y_ = y * scale;
  z_ = z * scale;
}

Attitude::Vector Attitude::up() const {
  return {2 * (x_ * z_ - w_ * y_), 2 * (y_ * z_ + w_ * x_), 1 - 2 * (x_ * x_ + y_ * y_)};
}

void Attitude::track_twist(Vector rate, float dt, bool gravity_consistent) {
  if (!have_roll_) { return; }
  const Vector u = up();
  const Vector tilt_rate = u.cross(rate);
  const float speed2 = rate.norm_squared();
  const float threshold = yaw_dominant_ ? kLeaveYaw : kEnterYaw;
  yaw_dominant_ = tilt_rate.norm_squared() < threshold * threshold * speed2;
  float twist_rate = -rate.x;
  if (yaw_dominant_) {
    // A world yaw projects onto body X at nonzero pitch. Estimate its rate
    // from the Y/Z components at mid-step, away from the pitch singularity.
    const Vector mid = u + tilt_rate * (0.5f * dt * kRadPerDeg);
    const float yz2 = mid.y * mid.y + mid.z * mid.z;
    const float min_cos = std::cos(kPolePitchDeg * kRadPerDeg);
    if (yz2 > min_cos * min_cos) {
      const float yaw_rate = (rate.y * mid.y + rate.z * mid.z) / yz2;
      const float corrected = twist_rate + yaw_rate * mid.x;
      // Removing yaw may reduce a twist, but must never manufacture one.
      if (std::abs(corrected) < std::abs(twist_rate)) { twist_rate = corrected; }
    } else {
      twist_rate = 0;
    }
  }
  twist_deg_ += twist_rate * dt;

  if (!gravity_consistent || roll_held_ || speed2 > kQuietRateDps * kQuietRateDps) {
    quiet_seconds_ = 0;
    return;
  }
  quiet_seconds_ += dt;
  if (quiet_seconds_ < kQuietSeconds) { return; }
  // At rest recover the fixed gravity zero without importing whole Euler turns.
  const float target = nearest_turn(reference_roll_, twist_deg_);
  const float limit = kRollCorrectionDps * dt;
  twist_deg_ += std::clamp(target - twist_deg_, -limit, limit);
}

void Attitude::update_angles(Vector u, float yaw) {
  const float pitch = std::atan2(-u.x, std::hypot(u.y, u.z)) / kRadPerDeg;
  roll_held_ = std::abs(pitch) >= kHoldPitchDeg;
  if (!have_roll_ && roll_held_) {
    pitch_deg_ = pitch;
    return;
  }
  if (std::abs(pitch) >= kPolePitchDeg) {
    // Roll and yaw are coupled here. Project onto the last roll direction to
    // keep the sign of cos(pitch) as the board travels through vertical.
    const float r = sensor_roll(reference_roll_);
    const float c = u.y * std::sin(r) + u.z * std::cos(r);
    pitch_deg_ = nearest_turn(c < 0 ? 180 - pitch : pitch, pitch_deg_);
    return;
  }

  // A vertical startup has no usable heading until the first observable frame.
  if (!have_roll_) { yaw_zero_ = yaw; }
  yaw -= yaw_zero_;
  const float roll = wrap_deg(-(std::atan2(u.y, u.z) / kRadPerDeg + 180));
  Angles next{roll, pitch, yaw};
  if (have_roll_) {
    // Both ZYX solutions describe this orientation. Choose the closer triple
    // after unwrapping each axis. During recalibration yaw has a new origin.
    const Angles last{reference_roll_, pitch_deg_, reference_yaw_};
    const Angles alternate{roll + 180, 180 - pitch, ready_ ? yaw + 180 : 0};
    next = next.near(last);
    const auto other = alternate.near(last);
    if (other.distance_squared(last) < next.distance_squared(last)) { next = other; }
  }
  reference_roll_ = next.roll;
  reference_yaw_ = next.yaw;
  pitch_deg_ = next.pitch;
  if (roll_held_) { return; }
  if (!have_roll_) {
    twist_deg_ = next.roll;
  } else if (!ready_) {
    twist_deg_ = nearest_turn(next.roll, twist_deg_);
  }
  roll_total_deg_ = twist_deg_;
  yaw_deg_ = next.yaw;
  have_roll_ = true;
}

float Attitude::gravity_gain(Vector measured, Vector predicted, Vector rate, float norm,
                             std::uint32_t elapsed) {
  const Vector accel = measured * norm;
  const float mismatch = (measured - predicted).norm_squared();
  const bool consistent = mismatch <= kMaxInnovation * kMaxInnovation;
  // A sustained push can also be steady. Check the full acceleration vector
  // and require a calibration-length quiet window for unexplained tilt.
  if (rate.norm_squared() > kQuietRateDps * kQuietRateDps ||
      (accel - stable_accel_).norm_squared() > kStillAccelToleranceG * kStillAccelToleranceG ||
      (!consistent && std::abs(norm - 1) > kRecoveryNormToleranceG)) {
    stable_accel_ = accel;
    stable_ms_ = 0;
    recovering_tilt_ = false;
  } else if (stable_ms_ < kCalibrationMs) {
    stable_ms_ += elapsed;
  }
  if (!consistent) {
    // An acceleration-only correction must not reverse the projected roll
    // direction. Near vertical even a small tilt can imply a half turn.
    const float roll_dot = measured.y * predicted.y + measured.z * predicted.z;
    if (stable_ms_ < kCalibrationMs || roll_dot < 0) { return 0; }
    recovering_tilt_ = true;
  }
  if (recovering_tilt_) {
    // Bound recovery even if the gyro missed a large rotation.
    const float error = std::sqrt(measured.cross(predicted).norm_squared());
    if (error > kRecoveryEnd) {
      return std::min(kRecoveryGain, kMaxRecoveryDps * kRadPerDeg / error);
    }
    recovering_tilt_ = false;
  }
  if (stable_ms_ >= kStillAccelMs) { return kGravityGain; }
  const float weight = 1 / (1 + mismatch / (kGravityErrorScale * kGravityErrorScale));
  return kGravityGain * weight * weight;
}

void Attitude::update(std::uint32_t time_ms, float ax, float ay, float az,
                      float gx, float gy, float gz) {
  const auto elapsed = time_ms - previous_ms_;
  if (ready_ || count_ != 0) {
    if (elapsed == 0) { return; }
    if (elapsed > kMaxGapMs) { reset(); }
  }
  previous_ms_ = time_ms;
  const Vector accel{ax, ay, az}, gyro{gx, gy, gz};
  if (!ready_) {
    ready_ = calibrate({time_ms, accel, gyro});
    return;
  }

  const float dt = elapsed * 0.001f;
  const float norm = std::sqrt(accel.norm_squared());
  const bool near_gravity = std::abs(norm - 1) <= kGravityToleranceG;
  const Vector rate = gyro - bias_;
  const Vector measured = near_gravity ? accel * (1 / norm) : Vector{};
  const bool consistent =
      near_gravity && (measured - up()).norm_squared() <= kMaxInnovation * kMaxInnovation;
  track_twist(rate, dt, consistent);
  rotate(rate * kRadPerDeg, dt);
  if (near_gravity) {
    const Vector predicted = up();
    const float gain = gravity_gain(measured, predicted, rate, norm, elapsed);
    rotate(measured.cross(predicted) * gain, dt);
  } else {
    stable_ms_ = 0;
    recovering_tilt_ = false;
  }
  const float yaw = std::atan2(2 * (w_ * z_ + x_ * y_),
                               1 - 2 * (y_ * y_ + z_ * z_)) / kRadPerDeg;
  update_angles(up(), yaw);
}

}  // namespace imu_matrix::imu
