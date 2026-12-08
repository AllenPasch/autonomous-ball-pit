// Host tests for the pure logic: pio test -e native
#include <unity.h>

#include <initializer_list>

#include "drive_gate.h"
#include "hover_protocol.h"
#include "lights.h"
#include "motion.h"

void setUp() {}
void tearDown() {}

static const Drive ZERO = {0, 0}, FWD = {100, 0}, LEFT = {0, -100};

static bool sample(DriveGate &g, uint64_t ticket, uint32_t seq, Drive drive, uint32_t now, bool held = true) {
  return g.onInput({ticket, seq, drive, held}, now);
}

static DriveGate driving(uint32_t start = 0) {
  DriveGate g;
  Drive d;
  g.feedback(start, start);
  TEST_ASSERT_TRUE(g.issue(11, start));
  TEST_ASSERT_TRUE(sample(g, 11, 1, ZERO, start, false));
  TEST_ASSERT_TRUE(g.takeCommand(start, d) && d.isZero());
  TEST_ASSERT_TRUE(sample(g, 11, 2, FWD, start + 1));
  TEST_ASSERT_TRUE(g.takeCommand(start + 1, d) && d.speed == 100);
  return g;
}

void test_frozen_phone_and_queued_samples_cannot_extend_the_last_ticket() {
  DriveGate g = driving();
  Drive d;
  TEST_ASSERT_TRUE(g.issue(12, 100));  // a new status ping alone cannot renew Forward
  g.feedback(190, 195);
  TEST_ASSERT_TRUE(sample(g, 11, 3, FWD, 249));  // delayed, still has the original deadline
  TEST_ASSERT_TRUE(g.takeCommand(249, d));
  TEST_ASSERT_FALSE(sample(g, 12, 4, FWD, 250)); // expiry before handling waiting messages
  TEST_ASSERT_FALSE(g.takeCommand(250, d));      // no zero frames either
  TEST_ASSERT_FALSE(g.takeCommand(300, d));
  TEST_ASSERT_TRUE(g.issue(13, 300));
  TEST_ASSERT_FALSE(sample(g, 13, 5, ZERO, 301));  // centred stick with finger still down
  TEST_ASSERT_FALSE(g.takeCommand(301, d));
  TEST_ASSERT_TRUE(sample(g, 13, 6, ZERO, 302, false));
  TEST_ASSERT_TRUE(sample(g, 13, 7, LEFT, 303));
  TEST_ASSERT_TRUE(g.takeCommand(303, d) && d.isZero());  // first wire frame must be neutral
  TEST_ASSERT_TRUE(g.takeCommand(323, d) && d.steer == -100);
}

void test_multiple_new_samples_per_ticket_and_ordered_release() {
  DriveGate g = driving();
  Drive d;
  TEST_ASSERT_TRUE(g.issue(12, 100));
  TEST_ASSERT_TRUE(sample(g, 12, 3, LEFT, 110));
  TEST_ASSERT_TRUE(sample(g, 12, 4, ZERO, 120, false));
  TEST_ASSERT_FALSE(sample(g, 12, 3, FWD, 125));
  TEST_ASSERT_FALSE(sample(g, 12, 4, FWD, 128));
  TEST_ASSERT_TRUE(g.takeCommand(130, d) && d.isZero());
  TEST_ASSERT_TRUE(sample(g, 12, 5, FWD, 180));
  g.feedback(220, 220);
  TEST_ASSERT_TRUE(g.takeCommand(349, d) && d.speed == 100);
  TEST_ASSERT_FALSE(g.takeCommand(350, d));
}

void test_lost_feedback_and_backlog_do_not_restart_a_held_control() {
  DriveGate g = driving();
  Drive d;
  TEST_ASSERT_TRUE(g.issue(12, 200));
  TEST_ASSERT_TRUE(sample(g, 12, 3, FWD, 245));
  TEST_ASSERT_TRUE(g.takeCommand(249, d));
  g.feedback(0, 250);  // bytes drained after a stalled main loop
  TEST_ASSERT_FALSE(g.takeCommand(250, d));
  TEST_ASSERT_FALSE(g.issue(13, 251));
  g.feedback(270, 271);
  TEST_ASSERT_TRUE(g.issue(14, 271));
  TEST_ASSERT_FALSE(sample(g, 12, 4, FWD, 272));
  TEST_ASSERT_FALSE(sample(g, 14, 5, FWD, 273));
  TEST_ASSERT_TRUE(sample(g, 14, 6, ZERO, 274, false));
  TEST_ASSERT_TRUE(g.takeCommand(274, d) && d.isZero());
}

void test_stop_reconnect_and_reboot_reject_old_holds() {
  DriveGate g = driving();
  Drive d;
  g.stop(70);  // STOP from a watcher needs no driving ticket
  g.stop(71);
  TEST_ASSERT_FALSE(sample(g, 11, 20, FWD, 72));
  TEST_ASSERT_TRUE(g.takeCommand(73, d) && d.isZero());
  TEST_ASSERT_FALSE(g.takeCommand(93, d));
  g.reset();
  TEST_ASSERT_FALSE(sample(g, 11, 21, ZERO, 95, false));
  DriveGate rebooted;
  rebooted.feedback(0, 0);
  TEST_ASSERT_TRUE(rebooted.issue(99, 0));
  TEST_ASSERT_FALSE(sample(rebooted, 11, 22, ZERO, 3, false));
  TEST_ASSERT_FALSE(sample(rebooted, 99, 23, FWD, 4));
}

void test_deadlines_across_clock_wrap() {
  const uint32_t start = UINT32_MAX - 100;
  DriveGate g = driving(start);
  Drive d;
  TEST_ASSERT_TRUE(g.takeCommand(start + 249, d));
  TEST_ASSERT_FALSE(g.takeCommand(start + 250, d));
}

void test_control_protocol_requires_a_ticket_and_a_physical_release() {
  ControlSample s;
  TEST_ASSERT_TRUE(parseControl("d 0123456789abcdef 4294967295 -100 99", s));
  TEST_ASSERT_EQUAL_INT8(-100, s.drive.speed);
  TEST_ASSERT_TRUE(s.held && s.seq == UINT32_MAX && s.ticket == UINT64_C(0x0123456789abcdef));
  TEST_ASSERT_TRUE(parseControl("r 0123456789abcdef 1 0 0", s));
  TEST_ASSERT_FALSE(s.held);
  for (const char *bad : {"1 100 0", "d 123 1 10 0", "r 0123456789abcdef 2 0 1",
                          "d 0123456789abcdef 4294967296 0 0", "d 0123456789abcdef 3 99999999999 0",
                          "d 0123456789abcdef 3 1 0 extra", "d 0123456789abcdef -1 0 0"})
    TEST_ASSERT_FALSE(parseControl(bad, s));
}

void test_hard_stop_wire_frame_and_deadline() {
  const MotionLimits limits{1000, 500, 1000};
  const Ramp ramp{20, 40};
  WheelWriter writer;
  uint8_t bytes[8];
  const uint8_t expected[] = {0xce, 0xab, 0, 0, 0, 0, 0xce, 0xab};
  DriveGate gate = driving(0);
  gate.stop(10, true);
  gate.stop(11);  // a pending urgent stop takes priority over an ordinary parking brake
  TEST_ASSERT_FALSE(writer.next(20, false, gate, ramp, limits, 100, bytes));
  TEST_ASSERT_TRUE(writer.next(21, true, gate, ramp, limits, 100, bytes));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, bytes, sizeof expected);
  TEST_ASSERT_FALSE(writer.next(41, true, gate, ramp, limits, 100, bytes));
  gate = driving(100);
  gate.stop(110, true);
  TEST_ASSERT_FALSE(writer.next(350, true, gate, ramp, limits, 100, bytes));
}

void test_fresh_released_input_keeps_a_powered_stop_live() {
  const MotionLimits limits{1000, 500, 1000};
  const Ramp ramp{20, 40};
  WheelWriter writer;
  uint8_t bytes[hover::COMMAND_SIZE];
  DriveGate gate = driving();
  gate.stop(5, true);
  uint64_t ticket = 0;
  for (uint32_t t = 20; t <= 2400; t += 20) {
    gate.feedback(t, t);
    if (t % STATUS_MS == 0) {
      ticket = t + 1;
      TEST_ASSERT_TRUE(gate.issue(ticket, t));
      TEST_ASSERT_TRUE(sample(gate, ticket, t, ZERO, t, false));
    }
    bool sent = writer.next(t, true, gate, ramp, limits, 100, bytes);
    TEST_ASSERT_EQUAL(t == 20 || ticket != 0, sent);
    if (sent) {
      TEST_ASSERT_EQUAL_HEX16(t == 20 ? 0xabce : 0xabcd, hover::get16(bytes));
      TEST_ASSERT_EQUAL_HEX32(0, (uint32_t)hover::get16(bytes + 2) | hover::get16(bytes + 4));
    }
  }
  gate.feedback(2650, 2650);
  TEST_ASSERT_FALSE(writer.next(2650, true, gate, ramp, limits, 100, bytes));
}

void test_actual_uart_writer_goes_silent_on_each_sender_fault() {
  const MotionLimits limits{1000, 500, 1000};
  const Ramp ramp{20, 40};
  for (bool frozenPhone : {true, false}) {
    DriveGate gate;
    WheelWriter writer;
    uint8_t frame[hover::COMMAND_SIZE];
    uint64_t ticket = 0;
    uint32_t seq = 0, lastWritten = 0;
    // At 200 ms either the sampler freezes just after reading Forward, or feedback stops.
    for (uint32_t t = 0; t < 800; ++t) {
      if (t % 10 == 0 && (frozenPhone || t <= 200)) gate.feedback(t, t);
      if (t % STATUS_MS == 0 && gate.issue(t + 1, t)) ticket = t + 1;
      if (t % 50 == 0 && (!frozenPhone || t <= 200)) sample(gate, ticket, ++seq, t ? FWD : ZERO, t, t != 0);
      if (!writer.next(t, true, gate, ramp, limits, 100, frame)) continue;
      TEST_ASSERT_TRUE(t - lastWritten >= 20);
      if (t >= 100) TEST_ASSERT_TRUE((int16_t)hover::get16(frame + 4) > 0);
      TEST_ASSERT_TRUE(t < 450); // includes periodic neutrals
      lastWritten = t;
    }
    TEST_ASSERT_EQUAL_UINT32(440, lastWritten);
    TEST_ASSERT_TRUE(writer.out == (Motion{0, 0}));
  }
}

void test_release_drops_the_esp_ramp_and_busy_uart_never_queues() {
  DriveGate gate = driving();
  WheelWriter writer;
  uint8_t frame[hover::COMMAND_SIZE];
  MotionLimits limits{1000, 500, 1000};
  Ramp ramp{20, 40};
  for (uint32_t t = 20; t <= 100; t += 20) TEST_ASSERT_TRUE(writer.next(t, true, gate, ramp, limits, 100, frame));
  TEST_ASSERT_TRUE(writer.out.speed > ramp.decelStep);
  TEST_ASSERT_TRUE(sample(gate, 11, 3, ZERO, 105, false));
  TEST_ASSERT_FALSE(writer.next(120, false, gate, ramp, limits, 100, frame));
  TEST_ASSERT_TRUE(writer.next(140, true, gate, ramp, limits, 100, frame));
  TEST_ASSERT_EQUAL_UINT16(0, hover::get16(frame + 4));
  gate.reset();
  TEST_ASSERT_FALSE(writer.next(200, true, gate, ramp, limits, 100, frame));
}

void test_motion_scales_with_limits_and_speed_limit() {
  MotionLimits l = {1000, 500, 1000};
  Motion f = toMotion({100, 0}, l, 40), b = toMotion({-100, 0}, l, 40), p = toMotion({0, 100}, l, 50),
         h = toMotion({50, -50}, l, 100);
  TEST_ASSERT_EQUAL_INT16(400, f.speed);
  TEST_ASSERT_EQUAL_INT16(-200, b.speed);
  TEST_ASSERT_EQUAL_INT16(500, p.steer);
  TEST_ASSERT_EQUAL_INT16(0, p.speed);
  TEST_ASSERT_EQUAL_INT16(500, h.speed);
  TEST_ASSERT_EQUAL_INT16(-500, h.steer);
  TEST_ASSERT_TRUE(toMotion({0, 0}, l, 100) == (Motion{0, 0}));
}

void test_ramp_accelerates_slowly_and_brakes_faster() {
  Ramp r = {20, 40};
  TEST_ASSERT_EQUAL_INT16(20, r.step(0, 400));
  TEST_ASSERT_EQUAL_INT16(360, r.step(400, 0));
  TEST_ASSERT_EQUAL_INT16(-20, r.step(0, -400));
  TEST_ASSERT_EQUAL_INT16(-360, r.step(-400, 0));
  TEST_ASSERT_EQUAL_INT16(60, r.step(100, -100));  // reversing: brake first
  TEST_ASSERT_EQUAL_INT16(5, r.step(0, 5));
  int16_t v = 0;
  for (int i = 0; i < 50; i++) v = r.step(v, 1000);  // 50 ticks = 1 s
  TEST_ASSERT_EQUAL_INT16(1000, v);
}

void test_freewheel_only_when_still() {
  WheelFeedback f;
  hover::Feedback frame{};
  TEST_ASSERT_FALSE(f.stillFor(5000, 0));
  frame.speedL = 52;
  f.observe(frame, 5000, 5000);
  TEST_ASSERT_FALSE(f.stillFor(5250, 0));  // last reading was full speed, return wire now silent
  frame.speedL = 0;
  frame.speedR = -2;
  f.observe(frame, 5300, 5300);
  TEST_ASSERT_FALSE(f.stillFor(5300, 0));  // a slow pivot is still movement
  frame.speedR = 0;
  frame.cmd1 = 1;
  f.observe(frame, 5310, 5310);
  TEST_ASSERT_FALSE(f.stillFor(5310, 0));
  frame.cmd1 = 0;
  f.observe(frame, 5320, 5320);
  TEST_ASSERT_TRUE(f.stillFor(5320, 0));
  TEST_ASSERT_FALSE(f.stillFor(5570, 0));  // an old zero is also unknown
}

void test_update_needs_two_seconds_of_continuous_standstill() {
  WheelFeedback f;
  hover::Feedback frame{};
  const uint32_t start = UINT32_MAX - 1000;
  for (uint32_t t = 0; t <= 2000; t += 100) {
    if (t == 2000) TEST_ASSERT_FALSE(f.stillFor(start + t, 2000));  // last observed zero is still at 1900
    f.observe(frame, start + t, start + t);
    TEST_ASSERT_EQUAL(t == 2000, f.stillFor(start + t, 2000));
  }
  TEST_ASSERT_FALSE(f.stillFor(start + 2250, 2000));
  f.observe(frame, start + 2100, start + 2500);  // late FIFO contents
  TEST_ASSERT_FALSE(f.stillFor(start + 2500, 0));
  f.observe(frame, start + 2510, start + 2515);
  TEST_ASSERT_FALSE(f.stillFor(start + 2515, 2000));
  frame.speedL = 1;
  f.observe(frame, start + 2600, start + 2600);
  frame.speedL = 0;
  f.observe(frame, start + 2610, start + 2610);
  TEST_ASSERT_FALSE(f.stillFor(start + 2610, 1));
}

void test_freewheel_needs_a_fresh_board_ack_after_the_request() {
  WheelFeedback f;
  hover::Feedback frame{};
  const uint32_t request = UINT32_MAX - 5;
  frame.cmdLed = 0x00ff;  // stock sideboard LED bits
  f.observe(frame, request + 1, request + 1);
  TEST_ASSERT_FALSE(f.releasedSince(request, request + 1));
  frame.cmdLed |= 0x8000;
  f.observe(frame, request + 2, request + 2);
  TEST_ASSERT_FALSE(f.releasedSince(request + 2, request + 3));
  TEST_ASSERT_TRUE(f.releasedSince(request, request + 10));
  TEST_ASSERT_FALSE(f.releasedSince(request, request + 252));
}

void test_command_frame_matches_hoverserial() {
  uint8_t f[hover::COMMAND_SIZE];
  hover::buildCommand(-100, 300, f);
  uint8_t expected[] = {0xCD, 0xAB, 0x9C, 0xFF, 0x2C, 0x01, 0x7D, 0x55};  // checksum ABCD^FF9C^012C = 557D
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, f, 8);
}

static void put(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }

static void makeFeedback(uint8_t *b, int16_t bat) {
  uint16_t v[8] = {0xABCD, 1, 2, (uint16_t)-30, 40, (uint16_t)bat, 315, 0};
  uint16_t sum = 0;
  for (int i = 0; i < 8; i++) { put(b + 2 * i, v[i]); sum ^= v[i]; }
  put(b + 16, sum);
}

void test_feedback_parses_after_noise_and_rejects_bad_checksum() {
  hover::FeedbackParser p;
  hover::Feedback out{};
  uint8_t fr[18];
  makeFeedback(fr, 3820);
  uint8_t noise[] = {0x00, 0xCD, 0x12, 0xAB};
  for (uint8_t b : noise) TEST_ASSERT_FALSE(p.feed(b, out));
  bool done = false;
  for (int i = 0; i < 18; i++) done = p.feed(fr[i], out);
  TEST_ASSERT_TRUE(done);
  TEST_ASSERT_EQUAL_INT16(3820, out.batVoltage);
  TEST_ASSERT_EQUAL_INT16(-30, out.speedR);
  TEST_ASSERT_EQUAL_INT16(40, out.speedL);

  fr[10] ^= 1;
  done = false;
  for (int i = 0; i < 18; i++) done = p.feed(fr[i], out);
  TEST_ASSERT_FALSE(done);
}

// Layout: front 0-9, right 10-29, back 30-39, left 40-59.
static const StripLayout L = {10, 20, 10, 20};
static LightState ls(int8_t speed, int8_t steer, uint32_t ms, bool fw = false) { return {speed, steer, fw, Effect::Calm, ms}; }
static const Rgb CALM = {255, 180, 110};

void test_lights_left_turn_blinks_left_side_and_corners_only() {
  LightState on = ls(50, -60, 100), off = ls(50, -60, 400);
  for (uint16_t i : {0, 1, 38, 39, 40, 59}) {  // front-left corner, back-left corner, left side
    TEST_ASSERT_TRUE(lights::pixel(i, L, on) == lights::AMBER);
    TEST_ASSERT_TRUE(lights::pixel(i, L, off) == lights::OFF);
  }
  for (uint16_t i : {4, 5, 9, 10, 29, 30, 34})  // front centre, front-right, right side, back-right/centre
    TEST_ASSERT_TRUE(lights::pixel(i, L, on) == CALM);
}

void test_lights_right_turn_mirrors() {
  LightState on = ls(0, 100, 0);
  for (uint16_t i : {9, 10, 29, 30}) TEST_ASSERT_TRUE(lights::pixel(i, L, on) == lights::AMBER);
  for (uint16_t i : {0, 5, 39, 40}) TEST_ASSERT_TRUE(lights::pixel(i, L, on) == CALM);
}

void test_lights_reverse_blinks_back_red_and_front_stays_lit() {
  LightState on = ls(-40, 0, 0), off = ls(-40, 0, 400);
  for (uint16_t i = 30; i < 40; i++) {
    TEST_ASSERT_TRUE(lights::pixel(i, L, on) == lights::RED);
    TEST_ASSERT_TRUE(lights::pixel(i, L, off) == lights::OFF);
  }
  TEST_ASSERT_TRUE(lights::pixel(5, L, on) == CALM);
  TEST_ASSERT_TRUE(lights::pixel(20, L, on) == CALM);
}

void test_lights_small_steer_and_forward_show_effect() {
  for (uint16_t i = 0; i < L.total(); i++) TEST_ASSERT_TRUE(lights::pixel(i, L, ls(80, 10, 0)) == CALM);
}

void test_lights_blink_rate_is_safe() {
  TEST_ASSERT_TRUE(1000.0 / lights::BLINK_MS < 3.0);  // below the 3 Hz photosensitivity guideline
}

void test_lights_freewheel_breathes_orange() {
  Rgb a = lights::pixel(5, L, ls(0, 0, 0, true)), b = lights::pixel(5, L, ls(0, 0, 1000, true));
  TEST_ASSERT_TRUE(a.b == 0 && b.b == 0 && b.r > a.r);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_frozen_phone_and_queued_samples_cannot_extend_the_last_ticket);
  RUN_TEST(test_multiple_new_samples_per_ticket_and_ordered_release);
  RUN_TEST(test_lost_feedback_and_backlog_do_not_restart_a_held_control);
  RUN_TEST(test_stop_reconnect_and_reboot_reject_old_holds);
  RUN_TEST(test_deadlines_across_clock_wrap);
  RUN_TEST(test_control_protocol_requires_a_ticket_and_a_physical_release);
  RUN_TEST(test_actual_uart_writer_goes_silent_on_each_sender_fault);
  RUN_TEST(test_release_drops_the_esp_ramp_and_busy_uart_never_queues);
  RUN_TEST(test_motion_scales_with_limits_and_speed_limit);
  RUN_TEST(test_ramp_accelerates_slowly_and_brakes_faster);
  RUN_TEST(test_freewheel_only_when_still);
  RUN_TEST(test_update_needs_two_seconds_of_continuous_standstill);
  RUN_TEST(test_freewheel_needs_a_fresh_board_ack_after_the_request);
  RUN_TEST(test_hard_stop_wire_frame_and_deadline);
  RUN_TEST(test_fresh_released_input_keeps_a_powered_stop_live);
  RUN_TEST(test_command_frame_matches_hoverserial);
  RUN_TEST(test_feedback_parses_after_noise_and_rejects_bad_checksum);
  RUN_TEST(test_lights_left_turn_blinks_left_side_and_corners_only);
  RUN_TEST(test_lights_right_turn_mirrors);
  RUN_TEST(test_lights_reverse_blinks_back_red_and_front_stays_lit);
  RUN_TEST(test_lights_small_steer_and_forward_show_effect);
  RUN_TEST(test_lights_blink_rate_is_safe);
  RUN_TEST(test_lights_freewheel_breathes_orange);
  return UNITY_END();
}
