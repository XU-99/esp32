#pragma once

#include <cstddef>
#include <cstdint>

namespace imu_matrix::imu {

// Keep this object off the task stack. It holds two seconds of calibration samples.
class Attitude {
 public:
  static constexpr std::uint32_t kMaxGapMs = 250;

  void reset();
  // A stationary bias update preserves roll and pitch turns and resets yaw.
  void recalibrate();
  // Feed each new capture once, in g and degrees/s. A long gap restarts calibration.
  void update(std::uint32_t time_ms, float ax, float ay, float az, float gx, float gy, float gz);
  bool ready() const { return ready_; }

  // Principal display roll for the legacy diagnostic field.
  float roll_deg() const;
  // Continuous angles in degrees. Roll uses the fixed display zero, yaw starts at zero.
  float roll_total_deg() const { return roll_total_deg_; }
  float pitch_deg() const { return pitch_deg_; }
  float yaw_deg() const { return yaw_deg_; }
  bool has_roll() const { return have_roll_; }
  bool roll_held() const { return roll_held_; }

 private:
  struct Vector {
    float x, y, z;

    Vector operator+(Vector v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vector operator-(Vector v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vector operator*(float s) const { return {x * s, y * s, z * s}; }
    Vector cross(Vector v) const {
      return {y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x};
    }
    float norm_squared() const { return x * x + y * y + z * z; }
  };

  struct Capture {
    std::uint32_t time_ms;
    Vector accel, gyro;
  };

  bool calibrate(const Capture& sample);
  void rotate(Vector rate, float dt);
  Vector up() const;
  void update_angles(Vector up, float yaw);
  float gravity_gain(Vector measured, Vector predicted, Vector rate, float norm,
                     std::uint32_t elapsed);
  void track_twist(Vector rate, float dt, bool gravity_consistent);

  static constexpr std::size_t kCapacity = 256;  // 117.5 Hz for 2 s plus margin.
  Capture window_[kCapacity];
  std::size_t start_ = 0, count_ = 0;
  std::uint32_t previous_ms_ = 0;
  bool ready_ = false;
  Vector bias_{}, stable_accel_{};
  bool recovering_tilt_ = false;
  std::uint32_t stable_ms_ = 0;
  float w_ = 1, x_ = 0, y_ = 0, z_ = 0;
  float roll_total_deg_ = 0, pitch_deg_ = 0, yaw_deg_ = 0;
  float twist_deg_ = 0, quiet_seconds_ = 0;
  // Keep branch selection independent of the values held on the display.
  float reference_roll_ = 0, reference_yaw_ = 0, yaw_zero_ = 0;
  bool have_roll_ = false, roll_held_ = false, yaw_dominant_ = false;
};

}  // namespace imu_matrix::imu
