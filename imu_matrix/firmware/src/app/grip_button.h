#pragma once

#include <cstdint>

namespace imu_matrix {

class GripButton {
 public:
  void update(bool pressed, std::uint32_t now) {
    if (pressed != observed_) {
      observed_ = pressed;
      changed_at_ = now;
    }
    if (now - changed_at_ >= kDebounceMs) {
      pressed_ = observed_;
    }
  }

  int angle_deg() const { return pressed_ ? 60 : 0; }

  // Retry the latest state until sent, then refresh it for late USB readers.
  bool report_due(std::uint32_t now) const {
    return angle_deg() != last_sent_deg_ || now - last_sent_at_ >= kRefreshMs;
  }

  void mark_sent(std::uint32_t now) {
    last_sent_deg_ = angle_deg();
    last_sent_at_ = now;
  }

 private:
  static constexpr std::uint32_t kDebounceMs = 30;
  static constexpr std::uint32_t kRefreshMs = 50;
  bool observed_ = false;
  bool pressed_ = false;
  std::uint32_t changed_at_ = 0;
  int last_sent_deg_ = -1;
  std::uint32_t last_sent_at_ = 0;
};

}  // namespace imu_matrix
