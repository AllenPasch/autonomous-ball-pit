// Test-only adapter for the unchanged Milestone 3 limiter. No device I/O.
#include "ball_pit_wheel_limits.h"
#include <assert.h>

_Static_assert(WHEEL_TICK_MS == 5, "Keep the replay and wheel tick in sync");
static WheelLimits wheels;
static unsigned time_ms;

static void advance(int steer, int speed, int hard) {
    time_ms += WHEEL_TICK_MS;
    wheel_limits_update(&wheels, time_ms, true, steer, speed, hard);
}

void replay_step(int demand, int hard) {
    advance(0, demand, hard);
}

double replay_pivot(int steer) {
    advance(steer, 0, 0);
    int left = wheels.output_rpm_x16[0], right = wheels.output_rpm_x16[1];
    assert(left == -right);
    return (right - left) * WHEEL_MPS_PER_RPM / (16. * BALL_PIT_TRACK_MM / 1000.);
}

void replay_reset(int demand) {
    bool ok = wheel_limits_init(&wheels, BALL_PIT_FORWARD_RPM_X16, BALL_PIT_FORWARD_RPM_X16);
    assert(ok);
    time_ms = 0;
    wheel_limits_update(&wheels, time_ms, true, 0, demand, false);
    while (time_ms < 14000) replay_step(demand, false);  // Start at steady speed.
}

double replay_speed(void) {
    assert(wheels.output_rpm_x16[0] == wheels.output_rpm_x16[1]);
    return wheels.output_rpm_x16[0] * WHEEL_MPS_PER_RPM / 16.;
}

int replay_settled(void) {
    return !wheels.ramp.sum[0] && !wheels.ramp.sum[1];
}
