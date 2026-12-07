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

static DriveGate armedGate() {
  DriveGate g(250);
  g.onInput(ZERO, 1, 0);
  return g;
}

void test_starts_stopped_and_needs_release_first() {
  DriveGate g(250);
  g.onInput(FWD, 1, 0);
  TEST_ASSERT_TRUE(g.current(10).isZero());
  g.onInput(ZERO, 2, 20);
  g.onInput(FWD, 3, 30);
  TEST_ASSERT_EQUAL_INT8(100, g.current(40).speed);
}

void test_fresh_input_keeps_driving() {
  DriveGate g = armedGate();
  for (uint32_t s = 2, t = 50; s < 10; s++, t += 50) g.onInput(FWD, s, t);
  TEST_ASSERT_EQUAL_INT8(100, g.current(450 + 200).speed);
}

void test_stale_input_stops_and_disarms() {
  DriveGate g = armedGate();
  g.onInput(FWD, 2, 100);
  TEST_ASSERT_FALSE(g.current(350).isZero());
  TEST_ASSERT_TRUE(g.current(351).isZero());
  TEST_ASSERT_FALSE(g.armed());
  g.onInput(FWD, 3, 400);  // still held after the freeze: not enough
  TEST_ASSERT_TRUE(g.current(410).isZero());
}

void test_repeated_sequence_does_not_renew() {
  DriveGate g = armedGate();
  g.onInput(FWD, 5, 100);
  TEST_ASSERT_FALSE(g.onInput(FWD, 5, 300));
  TEST_ASSERT_FALSE(g.onInput(FWD, 4, 300));
  TEST_ASSERT_TRUE(g.current(351).isZero());
}

void test_input_after_now_was_read_is_not_a_timeout() {
  DriveGate g = armedGate();
  g.onInput(LEFT, 2, 1000);
  TEST_ASSERT_EQUAL_INT8(-100, g.current(999).steer);
}

void test_reset_requires_release() {
  DriveGate g = armedGate();
  g.onInput(FWD, 2, 10);
  g.reset();
  TEST_ASSERT_TRUE(g.current(11).isZero());
  g.onInput(FWD, 1, 20);  // numbering may restart, still needs release
  TEST_ASSERT_TRUE(g.current(21).isZero());
}

void test_clamp_percent() {
  TEST_ASSERT_EQUAL_INT8(100, clampPct(250));
  TEST_ASSERT_EQUAL_INT8(-100, clampPct(-1000));
  TEST_ASSERT_EQUAL_INT8(42, clampPct(42));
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
  TEST_ASSERT_TRUE(canFreewheel({0, 0}, true, 2, -3, 5));
  TEST_ASSERT_FALSE(canFreewheel({0, 20}, true, 0, 0, 5));
  TEST_ASSERT_FALSE(canFreewheel({0, 0}, true, 40, 0, 5));
  TEST_ASSERT_FALSE(canFreewheel({0, 0}, true, 0, -6, 5));
  TEST_ASSERT_TRUE(canFreewheel({0, 0}, false, 99, 99, 5));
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
  RUN_TEST(test_starts_stopped_and_needs_release_first);
  RUN_TEST(test_fresh_input_keeps_driving);
  RUN_TEST(test_stale_input_stops_and_disarms);
  RUN_TEST(test_repeated_sequence_does_not_renew);
  RUN_TEST(test_input_after_now_was_read_is_not_a_timeout);
  RUN_TEST(test_reset_requires_release);
  RUN_TEST(test_clamp_percent);
  RUN_TEST(test_motion_scales_with_limits_and_speed_limit);
  RUN_TEST(test_ramp_accelerates_slowly_and_brakes_faster);
  RUN_TEST(test_freewheel_only_when_still);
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
