#include "ball_pit_assist/manual_control.hpp"

namespace pit {
void Filter::add(Observation o) {
  if (!fresh(o.poll))
    n = 0;
  while (n && o.poll - recent[n - 1].poll >= 350)
    --n;
  for (unsigned i = std::min(n, 2u); i; i--)
    recent[i] = recent[i - 1];
  recent[0] = o;
  n = std::min(3u, n + 1);
}
Observation Filter::selected() const {
  if (!n)
    throw std::logic_error("empty sonar history");
  auto copy = std::array<Observation, 3>{recent[0], recent[1], recent[2]};
  std::sort(copy.begin(), copy.begin() + n, [](auto a, auto b) { return a.range < b.range; });
  double value = copy[n == 3 ? 1 : 0].range;
  if (!std::isfinite(value) && n >= 2 && std::isfinite(recent[1].range))
    return recent[1];
  for (unsigned i = 0; i < n; i++)
    if (recent[i].range == value)
      return recent[i];
  throw std::logic_error("invalid sonar history");
}

constexpr int samples = 961;
Lookup::Lookup(std::istream &file, Profile p) : profile(p), rows(4001), stops(samples * PIT_MAX) {
  unsigned version, id, mm, tyre, tick, levels;
  if (!(file >> version >> id >> mm >> tyre >> tick >> levels) || version != 2 || !id || id != p.id() ||
      mm != p.track * 1000 || tyre != 254 || tick != 5 || levels != PIT_MAX ||
      !(p.delay >= .245 && p.delay < 10 && p.margin >= 0 && p.margin <= 4 && p.closing >= 0 &&
        p.closing < 10 && p.radius() > 0 && p.radius() < 10))
    throw std::runtime_error("invalid stopping profile");
  for (int i = 0; i < samples; i++) {
    for (unsigned b = 1; b <= levels; b++) {
      int index, steps, sum, decreasing;
      unsigned strength;
      if (!(file >> index >> strength >> sum >> steps >> decreasing) || decreasing > sum || decreasing < 0 ||
          (i && !decreasing) || index != i || b != strength || sum < 0 || steps < 0 || steps > 1200 ||
          sum > steps * i || (i && !sum))
        throw std::runtime_error("incomplete or inconsistent wheel samples");
      auto &d = stops[i * levels + b - 1];
      for (int turn : {0, 1, 2}) {
        double scale = rpm / 16 * (turn == 1 ? 2 * p.radius() / p.track : 1);
        d[turn] = ceil(1000 * (scale * ((turn == 2 ? decreasing : sum) * .005 + i * p.delay) + p.margin +
                               p.closing * (steps * .005 + p.delay)));
        if (i)
          d[turn] = std::max(d[turn], stops[(i - 1) * levels + b - 1][turn]);
      }
    }
    // A one-count rounding difference must never reward a weaker brake.
    for (unsigned b = levels - 1; b; b--)
      for (int axis : {0, 1, 2}) {
        auto &v = stops[i * levels + b - 1][axis];
        v = std::max(v, stops[i * levels + b][axis]);
      }
  }
  file >> std::ws;
  if (!file.eof())
    throw std::runtime_error("trailing stopping data");
  for (int axis : {0, 1, 2}) {
    int i = 0;
    for (int gap = 1; gap <= 4000; ++gap) {
      while (i + 1 < samples && stops[(i + 1) * levels][axis] < gap)
        ++i;
      (axis == 1   ? rows[gap].turn
       : axis == 2 ? rows[gap].slowing
                   : rows[gap].forward) = i * rpm / 16 * (axis == 1 ? 2 / p.track : 1);
    }
  }
}
int Lookup::distance(double speed, bool turn, unsigned strength) const {
  double units = speed / rpm * 16 * (turn ? profile.track / 2 : 1);
  if (!(units >= 0 && units < samples) || !strength || strength > PIT_MAX)
    return INT32_MAX;
  int i = int(ceil(units));
  return i >= samples ? INT32_MAX : stops[i * PIT_MAX + strength - 1][turn];
}
unsigned Lookup::brake(int gap, double speed, bool turn, bool &contact) const {
  for (unsigned b = PIT_B90; b <= PIT_MAX; b++)
    if (distance(speed, turn, b) < gap)
      return b;
  contact = true;
  return PIT_MAX;
}

bool Manual::blockedAll(uint32_t now) const {
  return !ready || !wheels.fresh(now) || !compatible() || !sonar[0].fresh(now) || !sonar[1].fresh(now) ||
         freewheel || update || !powered;
}
void Manual::invalidate() {
  confirming = drained = rest = released = pivotTiming = false;
  stillAt = 0;
}
void Manual::beginConfirmation(uint32_t now) {
  invalidate();
  confirmation = now;
  confirming = true;
}
void Manual::cancel(const char *why) {
  if (desired.moving() || armed || requestStamp) {
    invalidate();
    submittedStop = false;
  }
  if (!strength)
    reason = why;
  armed = needNeutral = freshRelease = false;
  gesture = 0;
  desired = pending = approved = {};
  requestStamp = 0;
}
void Manual::driverChanged(uint32_t id) {
  cancel("Driver_changed");
  driverLost = live || powered;
  live = demand = false;
  tickets = {};
  driver = id;
}
void Manual::issue(uint64_t id, uint32_t now) {
  if (driver && wheels.fresh(now) && compatible() && !update)
    tickets.issue(id, now);
}
void Manual::stop(bool urgent) {
  cancel(urgent ? "Emergency" : "Stop");
  if (freewheel)
    return;
  if (urgent) {
    strength = PIT_MAX;
    invalidate();
    submittedStop = false;
  }
}
void Manual::fault(int i) {
  sonar[i] = {};
  for (auto &c : clears[i])
    c = 0;
  cancel(i ? "Right_sonar_fault" : "Left_sonar_fault");
}
bool Manual::sample(const ControlSample &s, unsigned pct, uint32_t now) {
  expire(now);
  uint32_t ticket;
  if (!driver || !tickets.consume(s, now, ticket))
    return false;
  live = true;
  driverLost = false;
  issued = ticket;
  demand = !s.drive.isZero();
  if (demand)
    stillAt = 0;
  if (s.drive.steer && s.drive.speed) {
    cancel("Mixed_input");
    return false;
  }
  if (!s.held) {
    if (gesture || desired.moving())
      cancel("Released");
    if (rest && !blockedAll(now) && int32_t(ticket - releaseAt) > 0 && (!armed || awaitRelease)) {
      freshRelease = needNeutral = true;
    }
    return true;
  }
  if (!armed || blockedAll(now)) {
    freshRelease = needNeutral = false;
    return false;
  }
  int dir = direction(s.drive);
  if (needNeutral || (gesture && gesture != dir)) {
    cancel("Lift_finger");
    return false;
  }
  if (!dir)
    return true;
  gesture = dir;
  if (unavailable() & dir) {
    cancel("Obstacle");
    return false;
  }
  if (pct < MIN_MAX_PCT || pct > 100) {
    cancel("Invalid_limit");
    return false;
  }
  Motion m = toMotion(s.drive, LIMITS, pct);
  Target t{m.speed >= 0 ? full * m.speed / 1000 : back * m.speed / 500, -yaw * m.steer / 1000};
  if (!t.moving()) {
    cancel("Lift_finger");
    return false;
  }
  if (t.x != desired.x || t.z != desired.z) {
    approved = {};
    if (requestStamp)
      pending = {};
  }
  desired = t;
  reason = "Driving";
  return true;
}
void Manual::lostFeedback() {
  if (wheels.received) {
    invalidate();
    wheels.received = false;
    tickets = {};
  }
  cancel("Wheel_feedback_lost");
}
void Manual::expire(uint32_t now) {
  if (!wheels.fresh(now))
    lostFeedback();
  if (live && now - issued >= INPUT_TIMEOUT_MS) {
    live = false;
    driverLost = true;
    demand = false;
    tickets = {};
    cancel("Driver_timeout");
  }
  for (int i : {0, 1})
    if (sonar[i].n && !sonar[i].fresh(now))
      fault(i);
  if (!ready)
    cancel("Nav2_unavailable");
  if (requestStamp && now - asked >= 100)
    cancel("Nav2_timeout");
  if (now - validFrom >= 100)
    approved = {};
}
void Manual::feedback(hover::Feedback f, uint32_t earliest, uint32_t now) {
  expire(now);
  if (now - earliest >= FEEDBACK_TIMEOUT_MS)
    return;
  wheels.observe(f, earliest, now);
  if (!compatible()) {
    invalidate();
    tickets = {};
    cancel("Wheel_profile");
    return;
  }
  if (freewheel && !confirming)
    beginConfirmation(now);
  double l = f.speedL, r = -double(f.speedR);
  double v = std::max(fabs(l), fabs(r)) * rpm;
  if (l * r < 0) {
    travel.turn = std::max(transmitted.turn, abs(l - r) * rpm / lookup.profile.track);
    path |= Left | Right;
  } else if (l || r) {
    if (l + r > 0) {
      travel.forward = std::max(v, transmitted.forward);
      path |= Forward;
    } else
      path |= Reverse;
    if (pivot)
      travel.turn = std::max(travel.turn, v * 2 / lookup.profile.track);
  }
  if (v > 60 * rpm) {
    invalidate();
    cancel("Speed_unknown");
    return;
  }
  if (!confirming)
    return;
  if (!drained) {
    drained = true;
    return;
  }
  if (int32_t(earliest - confirmation) <= 0)
    return;
  bool neutral = !f.cmd1 && !f.cmd2;
  if (!neutral)
    pivotTiming = false;
  if (pivot && neutral && !pivotTiming) {
    pivotTiming = true;
    pivotAt = earliest;
  }
  released = freewheel && wheels.releasedSince(confirmation, now);
  bool ok = wheels.stillFor(now, 0) && (freewheel ? released : (powered && (f.cmdLed & PIT_SETTLED))) &&
            (!pivot || (pivotTiming && earliest - pivotAt >= 1670 && wheels.stillFor(now, 500)));
  if (!ok) {
    if (rest && !desired.moving()) {
      armed = freshRelease = false;
      needNeutral = false;
    }
    rest = false;
    stillAt = 0;
    return;
  }
  if (!rest)
    releaseAt = now;
  rest = true;
  if (demand)
    stillAt = 0;
  else if (!stillAt)
    stillAt = now;
  path = 0;
  pivot = false;
  travel = transmitted = {};
  if (submittedStop) {
    strength = 0;
    submittedStop = false;
    hazard[0] = {};
    hazard[1] = {};
  }
}
bool Manual::request(uint32_t now, int64_t stamp, Target &target) {
  expire(now);
  if (requestStamp)
    return false;
  target = desired;
  if (!target.moving())
    return powered && !rest;
  pending = target;
  requestStamp = stamp;
  asked = now;
  return true;
}
void Manual::checked(uint32_t now, int64_t stamp, Target reply) {
  expire(now);
  if (!requestStamp || requestStamp != stamp)
    return;
  requestStamp = 0;
  if (pending.x != desired.x || pending.z != desired.z)
    return;
  if (!std::isfinite(reply.x) || !std::isfinite(reply.z) || reply.x * pending.x < 0 ||
      reply.z * pending.z < 0 || fabs(reply.x) > fabs(pending.x) || fabs(reply.z) > fabs(pending.z)) {
    cancel("Invalid_Nav2_reply");
    return;
  }
  if (!reply.moving()) {
    cancel("Nav2_stopped");
    return;
  }
  approved = reply;
  validFrom = asked;
}
void Manual::sizeBrake(int axis, int gap, double speed) {
  unsigned b = lookup.brake(gap, speed, axis, possibleContact);
  if (b > strength) {
    strength = b;
    submittedStop = false;
    invalidate();
  }
}
void Manual::commit(int dir, int gap, uint32_t poll, double speed) {
  int axis = dir == Left || dir == Right;
  cancel("Obstacle");
  path |= dir;
  if (!strength)
    possibleContact = false;
  if (!submittedStop) {
    auto &hit = hazard[axis];
    if (hit.gap == INT32_MAX || int32_t(poll - hit.since) < 0)
      hit.since = poll;
    hit.gap = std::min(hit.gap, gap);
  }
  sizeBrake(axis, gap, speed);
  reason = possibleContact ? "Possible_contact" : "Obstacle";
}
void Manual::protect(int i, uint32_t now, bool newSample, Target candidate) {
  if (!sonar[i].n)
    return;
  auto o = sonar[i].recent[0];
  const Profile &p = lookup.profile;
  const auto &s = p.sensors[i];
  int gap = INT32_MAX, turnGap = INT32_MAX;
  bool overlap = false, fixedTurn = false;
  if (std::isfinite(o.range))
    for (int k = -8; k <= 8; k++) {
      double angle = s.angle + p.beam * k / 16;
      double x = s.x + o.range * cos(angle), y = fabs(s.y + o.range * sin(angle));
      if (x < p.rear)
        continue;
      if (y <= p.half) {
        if (x <= p.nose)
          overlap = true;
        gap = std::min(gap, int(floor((x - p.nose) * 1000)));
        if (x <= p.pivotFront())
          fixedTurn = true;
      }
      if (hypot(x, y) <= p.radius() || (x <= p.pivotFront() && y <= p.half))
        turnGap =
            std::min(turnGap, int(floor(1000 * hypot(std::max(0., x - p.nose), std::max(0., y - p.half)))));
    }
  double forward = std::max(travel.forward, candidate.x), turn = std::max(travel.turn, fabs(candidate.z));
  // Only a fresh paired-board report can exclude the initial positive
  // slope. Any higher, mixed, unknown or stale demand uses the full bound.
  const auto &f = wheels.last;
  bool slowing = compatible() && wheels.fresh(now) && now - wheels.sampledAt < 30 &&
                 (f.cmdLed & PIT_SLOWING) && f.speedL > 0 && f.speedR < 0 && !f.cmd1 &&
                 std::max(candidate.x, transmitted.forward) < std::min(int(f.speedL), -int(f.speedR)) * rpm;
  int unsafe =
      (gap != INT32_MAX && (gap <= 60 || forward > lookup.limit(gap, false, slowing)) ? Forward : 0) |
      (fixedTurn || (turnGap != INT32_MAX && turn > lookup.limit(turnGap, true)) ? Left | Right : 0) |
      (overlap ? Reverse : 0);
  int active = path | desired.dir() | candidate.dir();
  for (int j = 0; j < 4; j++) {
    int bit = 1 << j;
    if (unsafe & bit) {
      blocked[i] |= bit;
      clears[i][j] = 0;
      if ((active & bit) && !(path & bit) && rest) {
        cancel("Obstacle");
      } else if (active & bit && (newSample || !strength || std::isfinite(o.range))) {
        bool pivoting = bit == Left || bit == Right;
        commit(bit, pivoting ? turnGap : gap, o.poll, pivoting ? turn : forward);
      }
    } else if (newSample && (blocked[i] & bit) && ++clears[i][j] >= 2) {
      blocked[i] &= ~bit;
      clears[i][j] = 0;
      if (rest && !desired.moving()) {
        releaseAt = now;
        awaitRelease |= bit;
        needNeutral = freshRelease = false;
      }
    }
  }
}
void Manual::reading(int i, Observation o, uint32_t now) {
  if (now - o.poll >= 80 || !(o.range >= .02 && (o.range <= 4 || o.range == INFINITY))) {
    fault(i);
    return;
  }
  sonar[i].add(o);
  protect(i, now, true);
}
void Manual::innerStop(uint32_t now) {
  int active = path | desired.dir();
  if (!active || freewheel)
    return;
  if (active == Reverse && !desired.moving() && !((blocked[0] | blocked[1]) & Reverse))
    return;
  for (int i : {0, 1})
    protect(i, now, false);
  if (!strength && !path && rest) {
    cancel("Obstacle");
    return;
  }
  if (!strength) {
    possibleContact = true;
    cancel("Obstacle");
    strength = PIT_MAX;
    submittedStop = false;
    invalidate();
  }
}
bool Manual::decide(uint32_t now, Decision &out) {
  expire(now);
  out = {};
  if (freewheel || update)
    return false;
  if (!powered) {
    if (!compatible() || !wheels.fresh(now) || (driverLost && !live))
      return false;
    return true;
  }
  if (blockedAll(now) && armed)
    cancel("Inputs_unavailable");
  for (int i : {0, 1})
    protect(i, now, false, approved);
  if (!submittedStop)
    for (int axis : {0, 1}) {
      auto h = hazard[axis];
      if (h.gap == INT32_MAX)
        continue;
      double speed = axis ? travel.turn : travel.forward;
      double extra = std::max(0., (now - h.since) * .001 - lookup.profile.delay);
      double lost = extra * (speed * (axis ? lookup.profile.radius() : 1) + lookup.profile.closing);
      sizeBrake(axis, h.gap - int(std::min(5000., ceil(1000 * lost))), speed);
    }
  if (strength) {
    out.strength = compatible() ? strength : PIT_MAX;
    return true;
  }
  if (driverLost && !live && rest) {
    powered = false;
    invalidate();
    return false;
  }
  if (armed && live && approved.moving() && !needNeutral && !blockedAll(now)) {
    out.motion = {int16_t(-approved.z / yaw * 1000),
                  int16_t(approved.x >= 0 ? approved.x / full * 1000 : approved.x / back * 500)};
  }
  return true;
}
void Manual::submitted(uint32_t now, Decision out) {
  powered = true;
  sent = out.motion;
  if (sent.steer || sent.speed) {
    invalidate();
    path |= approved.dir();
    pivot |= sent.steer != 0;
    transmitted = {std::max(0., approved.x), fabs(approved.z)};
    travel.forward = std::max(travel.forward, transmitted.forward);
    travel.turn = std::max(travel.turn, transmitted.turn);
  } else if (!desired.moving()) {
    transmitted = {};
    if (!confirming)
      beginConfirmation(now);
    if (out.strength)
      submittedStop = true;
    else if (freshRelease && rest && !blockedAll(now)) {
      armed = true;
      needNeutral = freshRelease = false;
      awaitRelease = 0;
      reason = "Ready";
    }
  }
}
bool Manual::selectFreewheel(bool on, uint32_t now) {
  expire(now);
  if (update)
    return false;
  if (!on) {
    if (freewheel) {
      freewheel = false;
      invalidate();
    }
    return true;
  }
  if (!rest || demand || !powered || strength || sent.steer || sent.speed)
    return false;
  cancel("Freewheel");
  powered = false;
  freewheel = true;
  beginConfirmation(now);
  return true;
}
bool Manual::grant(uint32_t now) {
  expire(now);
  if (update || !rest || !stillAt || demand || !wheels.stillFor(now, IDLE_MS) ||
      wheels.sampledAt - stillAt < IDLE_MS || int32_t(wheels.sampledAt - stillAt) < 0)
    return false;
  cancel("Update");
  update = true;
  return true;
}
} // namespace pit
