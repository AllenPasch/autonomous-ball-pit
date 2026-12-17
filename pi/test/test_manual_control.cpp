#include "ball_pit_assist/manual_control.hpp"
#include <cassert>
#include <cstdio>
#include <sstream>
using namespace pit;
static hover::Feedback report(int left = 0, int right = 0, uint16_t flags = PIT_SETTLED) {
  return {0, 0, int16_t(right), int16_t(left), 4000, 250, uint16_t(0x100 | flags)};
}
static Decision write(Manual &m, unsigned t) {
  Decision d;
  assert(m.decide(t, d));
  m.submitted(t, d);
  return d;
}
static void neutral(Decision d) {
  assert(!d.strength && !d.motion.speed && !d.motion.steer);
}
static Manual startup(const Lookup &bounds) {
  Manual m(bounds);
  Decision d;
  m.ready = true;
  m.driverChanged(11);
  assert(!m.decide(1, d));
  m.feedback({}, 2, 3);
  assert(!m.decide(3, d));
  m.feedback(report(), 4, 5);
  for (int i : {0, 1})
    m.reading(i, {5, 5, INFINITY}, 5);
  neutral(write(m, 5));
  m.issue(1, 6);
  m.feedback(report(), 10, 11);
  assert(!m.rest);
  m.feedback(report(), 15, 16);
  assert(m.rest);
  assert(m.sample({1, 1, {}, false}, 100, 17));
  neutral(write(m, 18));
  assert(!m.armed);
  m.issue(2, 20);
  assert(m.sample({2, 2, {}, false}, 100, 21));
  neutral(write(m, 22));
  assert(m.armed);
  return m;
}
static void press(Manual &m, Drive input = {100, 0}, double x = full, double z = 0) {
  Target t;
  assert(m.sample({2, 3, input, true}, 100, 23));
  assert(m.request(24, 2222, t));
  assert(!m.request(25, 3333, t));
  m.checked(26, 2222, {x, z});
}
static void permissions(const Lookup &bounds) {
  auto m = startup(bounds);
  press(m);
  assert(write(m, 27).motion.speed == 1000);
  assert(!m.sample({2, 3, {}, false}, 100, 28));
  assert(!m.sample({2, 4, {-100, 0}, true}, 100, 29));
  neutral(write(m, 32));
  assert(!m.armed && !m.selectFreewheel(true, 32));
  auto axis = startup(bounds);
  assert(!axis.sample({2, 3, {1, -1}, true}, 100, 24));
  neutral(write(axis, 26));
  for (auto v : {Target{full + 1, 0}, Target{NAN, 0}, Target{-1, 0}, Target{0, yaw}, Target{0, 0}}) {
    auto u = startup(bounds);
    press(u, {100, 0}, v.x, v.z);
    neutral(write(u, 27));
    assert(!u.armed);
  }
  auto pending = startup(bounds);
  press(pending);
  assert(write(pending, 30).motion.speed == 1000);
  Target t;
  assert(pending.request(31, 2, t));
  assert(pending.sample({2, 4, {50, 0}, true}, 100, 32));
  neutral(write(pending, 35));
  pending.checked(38, 2, {full, 0});
  assert(pending.request(40, 3, t));
  assert(t.x == full / 2);
  pending.checked(45, 3, t);
  assert(write(pending, 45).motion.speed == 500);
  assert(pending.request(46, 4, t));
  assert(write(pending, 139).motion.speed == 500);
  neutral(write(pending, 140));
  pending.checked(146, 4, t);
  neutral(write(pending, 146));
  assert(!pending.armed);
  auto missing = startup(bounds);
  press(missing);
  write(missing, 30);
  missing.issue(3, 240);
  missing.sample({3, 4, {100, 0}, true}, 100, 244);
  neutral(write(missing, 265));
  assert(!missing.armed && !missing.rest);
  missing.feedback(report(), 300, 301);
  assert(!missing.rest);
  missing.feedback(report(), 306, 307);
  assert(missing.rest && !missing.armed);
  assert(!missing.sample({3, 5, {100, 0}, true}, 100, 310));
  assert(!missing.selectFreewheel(true, 310));
  auto lost = startup(bounds);
  press(lost);
  write(lost, 30);
  lost.feedback(report(20, -19, 0), 260, 261);
  neutral(write(lost, 270));
  lost.feedback(report(), 280, 281);
  neutral(write(lost, 282));
  lost.feedback(report(), 290, 291);
  Decision ignored;
  assert(!lost.decide(292, ignored));
}
static void hazards(const Lookup &bounds) {
  auto m = startup(bounds);
  press(m);
  write(m, 30);
  m.stop(false);
  neutral(write(m, 35));
  m.reading(1, {40, 40, .20}, 40);
  assert(m.strength == PIT_MAX && m.possibleContact);
  m.reading(1, {120, 120, INFINITY}, 120);
  assert(m.blocked[1] & Forward);
  m.reading(0, {140, 140, INFINITY}, 140);
  assert(m.blocked[1] & Forward);
  m.reading(1, {200, 200, INFINITY}, 200);
  assert(!(m.blocked[1] & Forward));
  m.driverChanged(0);
  m.fault(1);
  assert(write(m, 202).strength == PIT_MAX);
  assert(write(m, 500).strength == PIT_MAX);
  auto a = startup(bounds);
  press(a);
  write(a, 30);
  a.reading(0, {32, 32, 1.22}, 32);
  assert(a.strength > PIT_B90 && a.strength < PIT_MAX);
  a.reading(0, {115, 115, INFINITY}, 115);
  assert(write(a, 800).strength == PIT_MAX);
  auto b = startup(bounds);
  press(b);
  b.reading(1, {28, 28, .65}, 28);
  neutral(write(b, 30)); // stale clear approval against a now-unsafe start
  assert(!b.armed && (b.blocked[1] & Forward));
  auto c = startup(bounds);
  press(c, {-100, 0}, -back);
  write(c, 30);
  c.stop(false);
  c.reading(0, {33, 33, .20}, 33);
  c.innerStop(34);
  neutral(write(c, 35)); // stationary zone ahead is unrelated to reverse
  c.reading(1, {38, 38, .10}, 38);
  assert(write(c, 40).strength == PIT_MAX);
  auto d = startup(bounds);
  press(d);
  write(d, 30);
  d.innerStop(32);
  assert(write(d, 35).strength == PIT_MAX);
  auto e = startup(bounds);
  press(e);
  write(e, 30);
  e.fault(0);
  neutral(write(e, 35));
  e.feedback(report(48, -47, 0), 300, 301);
  e.reading(1, {305, 305, .65}, 306);
  assert(write(e, 310).strength == PIT_MAX);
}
static void boundaries(const Lookup &bounds) {
  for (auto hit : {0, 1}) {
    for (auto t : {40u, 120u}) {
      auto m = startup(bounds);
      press(m);
      write(m, 30);
      m.reading(hit, {t, t, .5}, t);
      assert(m.strength == PIT_MAX && (m.blocked[hit] & Forward));
      assert(write(m, t + 5).strength == PIT_MAX);
    }
    auto r = startup(bounds);
    r.reading(hit, {30, 30, .1}, 31);
    assert(r.blocked[hit] == 15);
    r.reading(hit, {110, 110, INFINITY}, 111);
    r.fault(hit);
    r.reading(hit, {191, 191, INFINITY}, 192);
    assert(r.blocked[hit] == 15);
  }
  for (bool withBit : {false, true})
    for (unsigned age : {0u, 29u, 30u, 250u}) {
      auto m = startup(bounds);
      press(m, {100, 0}, .49);
      write(m, 30);
      m.feedback(report(48, -47, withBit ? PIT_SLOWING : 0), 40, 40);
      m.expire(40 + age);
      m.reading(0, {40 + age, 40 + age, 1.175}, 40 + age);
      assert(bool(m.strength) == (!withBit || age >= 30));
    }
  for (auto f : {report(52, -52, 0), report(-10, 10, 0), report(2, 2, 0), report(-2, -2, 0), report(5, 5, 0),
                 report(-6, -6, 0), report(1, 0, 0)}) {
    auto m = startup(bounds);
    m.feedback(f, 30, 31);
    assert(!m.rest);
    int expected = f.speedL * f.speedR > 0 ? Left | Right : f.speedL > 0 ? Forward : Reverse;
    assert(m.path == expected);
    neutral(write(m, 35));
  }
  for (int bad : {61, 32767}) {
    auto m = startup(bounds);
    press(m);
    write(m, 30);
    m.feedback(report(bad, -bad, 0), 40, 41);
    neutral(write(m, 45)); // unknown motion alone is not an obstacle
    m.reading(0, {50, 50, .50}, 51);
    assert(write(m, 55).strength == PIT_MAX);
  }
  for (auto t : {79u, 80u}) {
    auto m = startup(bounds);
    press(m);
    m.reading(0, {30, 30, INFINITY}, 30 + t);
    assert(m.armed == (t < 80));
  }
  for (auto ms : {249u, 250u}) {
    auto m = startup(bounds);
    press(m);
    m.feedback(report(1, 0, 0), 210, 211);
    m.expire(20 + ms);
    assert(m.live == (ms < 250));
  }
  for (auto t : {349u, 350u}) {
    Filter sonar;
    sonar.add({22, 28, .2});
    assert(sonar.fresh(22 + t) == (t < 350));
  }
  auto m = startup(bounds);
  press(m);
  write(m, 30);
  m.reading(0, {40, 40, .35}, 41);
  assert(m.strength);
  m.expire(8600);
  assert(write(m, 8601).strength == PIT_MAX);
}
// Reproduce the 75 ms reply example using the same controller and tickets
// as the UART writer. Driver samples precede replies at the same instant.
static void joystick(const Lookup &bounds) {
  auto m = startup(bounds);
  Target pending{};
  unsigned issued = 0;
  for (unsigned elapsed = 0; elapsed < 400; elapsed += 5) {
    unsigned now = 30 + elapsed;
    m.feedback(report(), now - 1, now);
    if (elapsed % 80 == 0)
      for (int i : {0, 1})
        m.reading(i, {now, now, INFINITY}, now);
    if (elapsed % 50 == 0) {
      auto pct = int8_t(std::min(100u, 20 + elapsed / 50 * 20));
      m.issue(now, now);
      assert(m.sample({now, now, {pct, 0}, true}, 100, now));
    }
    if (issued && now - issued == 75) {
      m.checked(now, issued, pending);
      issued = 0;
    }
    if (m.request(now, now, pending)) {
      assert(!issued);
      issued = now;
    }
    auto d = write(m, now);
    if ((elapsed >= 300 && elapsed < 325) || elapsed >= 375)
      assert(d.motion.speed == 1000 && !d.strength);
    else
      neutral(d);
    assert(m.armed);
  }
}

// While only the return wire is silent, keep ordinary neutral flowing even
// past the motor watchdog duration. No cached press survives the outage.
static void feedbackLoss(const Lookup &bounds) {
  for (bool emergency : {false, true}) {
    auto m = startup(bounds);
    press(m);
    write(m, 30);
    m.feedback(report(52, -52, 0), 40, 41);
    m.issue(4, 240);
    assert(m.sample({4, 4, {100, 0}, true}, 100, 245));
    Target goal;
    assert(m.request(249, 1, goal));
    m.checked(250, 1, goal);
    assert(write(m, 289).motion.speed == 1000);
    if (emergency)
      m.stop(true);
    for (unsigned t = 290; t <= 1300; t += 5) {
      if ((t - 290) % 80 == 0)
        for (int i : {0, 1})
          m.reading(i, {t, t, INFINITY}, t);
      Decision d = write(m, t);
      assert(!m.armed && !m.rest);
      if (emergency)
        assert(d.strength == PIT_MAX);
      else
        neutral(d);
    }
    m.feedback(report(), 1305, 1306);
    assert(!m.rest);
    m.feedback(report(), 1310, 1311);
    assert(m.rest && !m.strength);
    m.issue(8, 1315);
    assert(!m.sample({8, 5, {100, 0}, true}, 100, 1316));
    neutral(write(m, 1317));
    assert(m.sample({8, 6, {}, false}, 100, 1318));
    neutral(write(m, 1322));
    assert(m.armed);
    assert(m.sample({8, 7, {100, 0}, true}, 100, 1323));
    assert(m.request(1324, 2, goal));
    m.checked(1325, 2, goal);
    assert(write(m, 1327).motion.speed == 1000);
  }
}
static void dwell(const Lookup &bounds) {
  auto p = startup(bounds);
  press(p, {0, -100}, 0, yaw);
  assert(write(p, 30).motion.steer == -1000);
  p.stop(false);
  neutral(write(p, 35));
  p.feedback(report(), 39, 40);
  for (unsigned t = 45; t < 1715; t += 10) {
    p.feedback(report(), t, t);
    assert(!p.rest && !p.selectFreewheel(true, t));
  }
  p.feedback(report(), 1715, 1715);
  assert(p.rest);
  auto m = startup(bounds);
  for (unsigned t = 50; t < 2050; t += 50) {
    m.feedback(report(), t, t);
    for (int i : {0, 1})
      m.reading(i, {t, t, INFINITY}, t);
    m.issue(t, t);
    assert(m.sample({t, t, {}, false}, 100, t));
    assert(!m.grant(t));
  }
  m.feedback(report(), 2050, 2050);
  assert(m.grant(2050));
  Decision d;
  assert(!m.decide(2051, d));
  auto fw = startup(bounds);
  assert(fw.selectFreewheel(true, 25));
  assert(!fw.decide(30, d));
  fw.feedback(report(0, 0, PIT_RELEASED), 35, 36);
  assert(!fw.released);
  fw.feedback(report(0, 0, PIT_RELEASED), 45, 46);
  assert(fw.released);
  fw.expire(295);
  assert(!fw.released && fw.freewheel && !fw.decide(300, d));
  fw.feedback(report(0, 0, PIT_RELEASED), 305, 306);
  fw.feedback(report(0, 0, PIT_RELEASED), 315, 316);
  assert(fw.released);
  fw.selectFreewheel(false, 320);
  fw.issue(9, 320);
  assert(fw.sample({9, 9, {}, false}, 100, 321));
  neutral(write(fw, 321));
}
int main(int argc, char **argv) {
  assert(argc == 2);
  for (auto bad : {"", "1 1000 0", "nan", "2 600 0"}) {
    std::istringstream src(bad);
    try {
      Lookup invalid(src, {});
      assert(false);
    } catch (const std::runtime_error &) {
    }
  }
  std::ifstream in(argv[1]);
  Lookup bounds(in, {});
  assert(bounds.limit(0, false) == 0);
  assert(bounds.limit(0, true) == 0);
  for (int m = 1; m <= 4000; ++m)
    for (bool turn : {true, false})
      assert(bounds.limit(m, turn) >= bounds.limit(m - 1, turn));
  for (int m = 1; m <= 4000; ++m) {
    assert(bounds.limit(m, false, true) >= bounds.limit(m - 1, false, true));
    assert(bounds.limit(m, false, true) >= bounds.limit(m, false));
  }
  assert(bounds.limit(494, false) >= .875 / 3.6 && bounds.limit(494, false) < 2.5 / 3.6);
  assert(bounds.limit(97, false) >= .175 / 3.6);
  for (int i = 1; i <= 960; i++) {
    double speed = i * rpm / 16;
    int last = INT32_MAX;
    for (unsigned b = 1; b <= PIT_MAX; b++) {
      int distance = bounds.distance(speed, false, b);
      assert(distance <= last);
      last = distance;
    }
  }
  Profile closing;
  closing.closing = .2;
  std::ifstream obstacle(argv[1]);
  Lookup negative(obstacle, closing);
  assert(negative.limit(97, false) < .175 / 3.6);
  permissions(bounds);
  hazards(bounds);
  dwell(bounds);
  joystick(bounds);
  feedbackLoss(bounds);
  boundaries(bounds);
  Filter f;
  f.add({0, 1, .65});
  f.add({80, 81, INFINITY});
  assert(f.selected().stamp == 1);
  f.add({160, 161, INFINITY});
  assert(std::isinf(f.selected().range));
  f.add({240, 241, .5});
  f.add({320, 321, .5});
  assert(f.selected().stamp == 321);
  f.add({400, 401, .2});
  assert(f.selected().stamp == 321);
  puts("PASS thresholds, signed wheel feedback, age, direction, veto, pivot, Freewheel and updates");
}
