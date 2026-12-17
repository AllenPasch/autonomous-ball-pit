#pragma once
#include "motion.h"
#include "ball_pit_protocol.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace pit {
constexpr double rpm = 3.141592653589793 * .254 / 60, full = 2.5 / 3.6, back = .5 / 3.6,
                 yaw = 3.8 * M_PI / 180;
enum Direction { Idle = 0, Forward = 1, Reverse = 2, Left = 4, Right = 8 };
inline int direction(Drive d) {
  return d.speed ? (d.speed > 0 ? Forward : Reverse) : d.steer ? (d.steer < 0 ? Left : Right) : Idle;
}
struct Profile {
  double track = 1, nose = 1.95, rear = -.20, half = .60, beam = M_PI / 12;
  double delay = .245, margin = 0, closing = 0;
  struct Pose {
    double x, y, angle;
  };
  Pose sensors[2] = {{1.8, .35, 0}, {1.8, -.35, 0}};
  double radius() const { return hypot(nose, half); }
  double pivotFront() const { return ceil(radius() * 100) / 100; }
  unsigned id() const { return pit_profile(lround(track * 1000)); }
};
struct Observation {
  uint32_t poll;
  int64_t stamp;
  double range;
};
struct Filter {
  Observation recent[3]{};
  unsigned n = 0;
  void add(Observation o);
  Observation selected() const;
  bool fresh(uint32_t now) const { return n && now - recent[0].poll < 350; }
};
struct Row {
  double forward = 0, turn = 0, slowing = 0;
};
struct Lookup {
  explicit Lookup(std::istream &file, Profile p);
  const Profile profile;
  double limit(int mm, bool pivot, bool slowing = false) const {
    auto &r = rows[std::clamp(mm, 0, 4000)];
    return pivot ? r.turn : slowing ? r.slowing : r.forward;
  }
  unsigned brake(int gap, double speed, bool turn, bool &contact) const;
  int distance(double speed, bool turn, unsigned strength) const;

private:
  std::vector<Row> rows;
  std::vector<std::array<int, 3>> stops;
};
struct Decision {
  Motion motion{};
  unsigned strength = 0;
  void encode(uint8_t *bytes) const {
    if (strength)
      hover::buildStop(pit_header(strength), bytes);
    else
      hover::buildCommand(motion.steer, motion.speed, bytes);
  }
};

struct Target {
  double x = 0, z = 0;
  bool moving() const { return x || z; }
  int dir() const { return x ? (x > 0 ? Forward : Reverse) : z ? (z > 0 ? Left : Right) : Idle; }
};
struct Manual {
  explicit Manual(const Lookup &table) : lookup(table) {}
  const Lookup &lookup;
  WheelFeedback wheels;
  Filter sonar[2];
  bool ready = false, freewheel = false, released = false, powered = false, update = false;
  bool rest = false, armed = false, live = false, possibleContact = false, pivot = false;
  uint32_t stillAt = 0, driver = 0;
  int blocked[2]{}, path = 0;
  const char *reason = "Starting";
  Motion sent{};
  unsigned strength = 0;
  bool blockedAll(uint32_t now) const;
  void driverChanged(uint32_t id);
  void issue(uint64_t id, uint32_t now);
  bool sample(const ControlSample &, unsigned pct, uint32_t now);
  void cancel(const char *why);
  void stop(bool urgent);
  void reading(int i, Observation, uint32_t now);
  void fault(int i);
  void feedback(hover::Feedback f, uint32_t earliest, uint32_t now);
  void expire(uint32_t now);
  void lostFeedback();
  int unavailable() const { return blocked[0] | blocked[1] | awaitRelease; }
  bool request(uint32_t now, int64_t stamp, Target &target);
  void checked(uint32_t now, int64_t stamp, Target response);
  void innerStop(uint32_t now);
  bool decide(uint32_t now, Decision &out);
  void submitted(uint32_t now, Decision out);
  bool selectFreewheel(bool on, uint32_t now);
  bool grant(uint32_t now);
  bool compatible() const { return ((wheels.last.cmdLed & PIT_ID_MASK) >> 8) == int(lookup.profile.id()); }
  uint32_t confirmation = 0;

private:
  Tickets tickets;
  Target desired, pending, approved;
  uint32_t issued = 0, asked = 0, validFrom = 0, pivotAt = 0, releaseAt = 0;
  int64_t requestStamp = 0;
  int gesture = 0, clears[2][4]{}, awaitRelease = 0;
  bool confirming = false, drained = false, pivotTiming = false, demand = false;
  bool needNeutral = false, freshRelease = false, submittedStop = false, driverLost = false;
  Row travel{}, transmitted{};
  struct Hazard {
    int gap = INT32_MAX;
    uint32_t since = 0;
  } hazard[2];
  void invalidate();
  void beginConfirmation(uint32_t now);
  void protect(int i, uint32_t now, bool newSample, Target candidate = {});
  void commit(int dir, int gap, uint32_t poll, double speed);
  void sizeBrake(int axis, int gap, double speed);
};
} // namespace pit
