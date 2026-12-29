#include "../firmware/src/app/grip_button.h"

#include <cassert>
#include <cstdio>

int main() {
  imu_matrix::GripButton grip;
  assert(grip.angle_deg() == 0 && grip.report_due(0));
  grip.mark_sent(0);
  assert(!grip.report_due(49) && grip.report_due(50));
  grip.mark_sent(50);

  // A bouncing press must be stable for 30 ms before commanding 60 degrees.
  grip.update(true, 51);
  grip.update(false, 55);
  grip.update(true, 60);
  grip.update(true, 89);
  assert(grip.angle_deg() == 0 && !grip.report_due(89));
  grip.update(true, 90);
  assert(grip.angle_deg() == 60 && grip.report_due(90));
  grip.mark_sent(90);
  grip.update(true, 140);
  assert(grip.angle_deg() == 60 && grip.report_due(140));
  grip.mark_sent(140);

  // Release takes priority over the next refresh, even if USB was busy.
  grip.update(false, 141);
  grip.update(true, 143);
  grip.update(false, 145);
  grip.update(false, 174);
  assert(grip.angle_deg() == 60 && !grip.report_due(174));
  grip.update(false, 175);
  assert(grip.angle_deg() == 0 && grip.report_due(175));
  assert(grip.report_due(176));
  grip.mark_sent(176);
  assert(!grip.report_due(177));

  // The millisecond counter can wrap during a press or a refresh interval.
  grip.mark_sent(UINT32_MAX - 15);
  assert(!grip.report_due(33) && grip.report_due(34));
  grip.update(true, UINT32_MAX - 10);
  grip.update(true, 18);
  assert(grip.angle_deg() == 0);
  grip.update(true, 19);
  assert(grip.angle_deg() == 60 && grip.report_due(19));
  std::puts("Grip tests passed (debounce, hold, release, retries, rollover)");
}
