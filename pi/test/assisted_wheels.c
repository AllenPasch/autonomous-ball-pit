// Host-only adapter, one real wheel service step per call.
#include "ball_pit_wheel_limits.h"
#include <assert.h>
static WheelLimits wheels;
void wheel_reset(void) {
  bool valid = wheel_limits_init(&wheels, BALL_PIT_FORWARD_RPM_X16, BALL_PIT_FORWARD_RPM_X16);
  assert(valid);
}
void wheel_step(int steer, int speed, unsigned header) {
  assert(header == PIT_DRIVE || (pit_stop(header) && !steer && !speed));
  wheel_limits_update(&wheels, true, steer, speed, pit_stop(header));
}
int wheel_output(int index) {
  return wheels.output_rpm_x16[index];
}
int wheel_done(void) {
  return wheel_complete(&wheels);
}
int wheel_id(void) {
  return pit_profile(BALL_PIT_TRACK_MM);
}
int wheel_slowing_flag(void) {
  return wheel_slowing(&wheels) ? PIT_SLOWING : 0;
}
