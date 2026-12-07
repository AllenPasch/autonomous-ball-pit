// Turns a driver request into the hoverboard's steer/speed inputs (range -1000..1000).
// The wheel board mixes them: right = speed - steer/2, left = speed + steer/2
// (STEER_COEFFICIENT 0.5 in the FOC firmware), so steer alone pivots on the spot.
#pragma once
#include <stdint.h>
#include "drive_gate.h"
#include "hover_protocol.h"

struct Motion {
  int16_t steer;
  int16_t speed;
  bool operator==(const Motion &o) const { return steer == o.steer && speed == o.speed; }
};

struct MotionLimits {
  int16_t forward;  // speed input at 100 % forward
  int16_t back;     // speed input at 100 % reverse (positive number)
  int16_t steer;    // steer input at 100 % steer; each wheel turns at half this
};

// maxPct: driver's speed limit (0..100), scales everything.
inline Motion toMotion(Drive d, const MotionLimits &l, uint8_t maxPct) {
  long top = d.speed >= 0 ? l.forward : l.back;
  long speed = (long)d.speed * top / 100 * maxPct / 100;
  long steer = (long)d.steer * l.steer / 100 * maxPct / 100;
  return {(int16_t)steer, (int16_t)speed};
}

// Limits how fast the command may change, per control tick. Braking may be faster than accelerating.
struct Ramp {
  int16_t accelStep;  // max increase in magnitude per tick
  int16_t decelStep;  // max decrease in magnitude per tick

  int16_t step(int16_t cur, int16_t target) const {
    bool speedingUp = (target > cur && cur >= 0) || (target < cur && cur <= 0);
    int16_t lim = speedingUp ? accelStep : decelStep;
    long diff = (long)target - cur;
    if (diff > lim) diff = lim;
    if (diff < -lim) diff = -lim;
    return (int16_t)(cur + diff);
  }

  Motion step(Motion cur, Motion target) const { return {step(cur.steer, target.steer), step(cur.speed, target.speed)}; }
};

// Freewheel is only allowed when nothing is commanded and the wheels are (nearly) still.
inline bool canFreewheel(Motion commanded, bool haveFeedback, int16_t rpmL, int16_t rpmR, int16_t stillRpm) {
  if (!(commanded == Motion{0, 0})) return false;
  if (!haveFeedback) return true;  // board silent: it is not driving anyway
  auto mag = [](int16_t v) { return v < 0 ? -v : v; };
  return mag(rpmL) <= stillRpm && mag(rpmR) <= stillRpm;
}

// The sole producer of motor frames. The caller writes directly into an idle UART FIFO.
constexpr uint32_t HOVER_SEND_MS = 20;
struct WheelWriter {
  Motion out{0, 0};
  uint32_t lastMs = 0;

  bool next(uint32_t now, bool txIdle, DriveGate &gate, const Ramp &ramp,
            const MotionLimits &limits, uint8_t maxPct, uint8_t frame[hover::COMMAND_SIZE]) {
    gate.poll(now);
    if (!gate.armed()) out = {0, 0};
    if (!txIdle || now - lastMs < HOVER_SEND_MS) return false;
    Drive d;
    if (!gate.takeCommand(now, d)) return false;
    out = d.isZero() ? Motion{0, 0} : ramp.step(out, toMotion(d, limits, maxPct));
    hover::buildCommand(out.steer, out.speed, frame);
    lastMs = now;
    return true;
  }
};
