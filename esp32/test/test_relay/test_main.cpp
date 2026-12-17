#include <unity.h>
#include "relay_state.h"
void setUp() {
}
void tearDown() {
}
static void upload_deadlines() {
  Grant g;
  TEST_ASSERT_TRUE(g.ask(4, 5, 20, 77, false));
  TEST_ASSERT_FALSE(g.ask(4, 5, 21, 77, false));
  TEST_ASSERT_FALSE(g.grant(4, 6, 40));
  TEST_ASSERT_TRUE(g.grant(4, 5, 40));
  TEST_ASSERT_FALSE(g.consume(5, 77, false, 100));
  TEST_ASSERT_FALSE(g.consume(4, 77, true, 100));
  TEST_ASSERT_FALSE(g.consume(4, 78, false, 100));
  TEST_ASSERT_TRUE(g.consume(4, 77, false, 10039));
  TEST_ASSERT_FALSE(g.consume(4, 77, false, 10039));
  TEST_ASSERT_FALSE(g.expired(20000));
  g = {};
  TEST_ASSERT_TRUE(g.ask(4, 6, 0, 77, false));
  TEST_ASSERT_TRUE(g.expired(10000));
  TEST_ASSERT_FALSE(g.grant(4, 6, 10000));
  g = {};
  TEST_ASSERT_TRUE(g.ask(4, 7, 0, 77, true));
  TEST_ASSERT_TRUE(g.grant(4, 7, 5));
  TEST_ASSERT_FALSE(g.consume(4, 77, true, 10005));
}
static void accepts_only_matching_poll() {
  RelayState s;
  char line[wire::capacity];
  size_t n = wire::encode(line, "relay", 99, 23,
                          "state 7 1234567890abcdef 1 4 Obstacle 1000 0 52 -52 4020 260 40 0 0 0");
  wire::Record r;
  line[n - 1] = 0;
  TEST_ASSERT_TRUE(r.parse(line));
  TEST_ASSERT_FALSE(s.read(r, 99, 22, 7, 100));
  TEST_ASSERT_FALSE(s.read(r, 99, 23, 8, 100));
  TEST_ASSERT_TRUE(s.read(r, 99, 23, 7, 100));
  TEST_ASSERT_EQUAL(4, s.mask);
  TEST_ASSERT_EQUAL(249, s.age(309));
  TEST_ASSERT_EQUAL(-1, s.age(310));
  TEST_ASSERT_EQUAL_STRING("1234567890abcdef", s.ticket);
  r.args[2] = (char *)"2";
  TEST_ASSERT_FALSE(s.read(r, 99, 23, 7, 100));
}
int main() {
  UNITY_BEGIN();
  RUN_TEST(upload_deadlines);
  RUN_TEST(accepts_only_matching_poll);
  return UNITY_END();
}
