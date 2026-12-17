#include <unity.h>
#include "sonar_reader.h"
#include "../../../shared/serial_record.h"
void setUp() {
}
void tearDown() {
}
void invalid() {
  for (uint32_t t : {0u, 116u, 23324u, 36999u, 39001u, 45000u})
    TEST_ASSERT_EQUAL(FAULT, classify(t));
  TEST_ASSERT_EQUAL(FAULT, measure(true, 100, 200, 600));
  TEST_ASSERT_EQUAL(FAULT, measure(false, 100, 300, 45100));
  TEST_ASSERT_EQUAL(FAULT, measure(false, 100, 0, 0));
  TEST_ASSERT_EQUAL(FAULT, measure(false, 100, 200, 0));
  TEST_ASSERT_EQUAL(DISTANCE, measure(false, 0xffffff00u, 0xffffff10u, 400));
  for (uint32_t t : {117u, 23323u})
    TEST_ASSERT_EQUAL(DISTANCE, classify(t));
  for (uint32_t t : {37000u, 38000u, 39000u})
    TEST_ASSERT_EQUAL(NO_ECHO, classify(t));
  Schedule<2> s;
  TEST_ASSERT_TRUE(s.ready(0, 0));
  s.start(0, 0);
  TEST_ASSERT_FALSE(s.ready(0, 40000));
  TEST_ASSERT_FALSE(s.ready(1, 39999));
  TEST_ASSERT_TRUE(s.ready(1, 40000));
  s.start(1, 41000);
  TEST_ASSERT_FALSE(s.ready(0, 80000));
  TEST_ASSERT_TRUE(s.ready(0, 81000));
}
void records() {
  TEST_ASSERT_EQUAL_HEX16(0x29b1, wire::crc("123456789"));
  wire::Record r;
  TEST_ASSERT_FALSE(r.parse("1 sonar 4 9 read 1*0000"));
  char line[wire::capacity];
  size_t n = wire::encode(line, "sonar", 4, 9, "read 1");
  TEST_ASSERT_TRUE(n > 0 && line[n - 1] == '\n');
  line[n - 1] = 0;
  TEST_ASSERT_TRUE(r.parse(line));
  TEST_ASSERT_TRUE(r.is("sonar", 4, "read", 1));
  TEST_ASSERT_EQUAL(9, r.seq);
  TEST_ASSERT_FALSE(r.is("relay", 4, "read", 1));
}
int main() {
  UNITY_BEGIN();
  RUN_TEST(invalid);
  RUN_TEST(records);
  return UNITY_END();
}
