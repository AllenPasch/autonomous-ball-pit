// Turns a driver request into the hoverboard's steer/speed inputs (range -1000..1000).
// Steer alone requests a pivot. The ball-pit motor board sets its physical yaw limit.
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
  int16_t steer;    // steer input at 100 % steer
};

// Inputs are -1000..1000. The installed motor-board profile sets the RPM ceiling.
// 100 % on the page = these values times the driver's speed limit.
constexpr MotionLimits LIMITS = {1000, 500, 1000};  // forward, reverse, steer input ranges
constexpr uint8_t DEFAULT_MAX_PCT = 40;             // speed limit after boot
constexpr uint8_t MIN_MAX_PCT = 10;
constexpr uint32_t IDLE_MS = 2000;          // updates accepted only after this long at rest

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

struct WheelFeedback {
  hover::Feedback last{};
  bool received = false;
  uint32_t sampledAt = 0, stillSince = 0;

  bool fresh(uint32_t now) const { return received && now - sampledAt < FEEDBACK_TIMEOUT_MS; }

  bool stillFor(uint32_t now, uint32_t duration) const {
    // Only observed samples count toward the dwell, including when the latest sample is still fresh.
    return fresh(now) && !last.cmd1 && !last.cmd2 && !last.speedL && !last.speedR &&
           (!duration || now - stillSince >= duration + (now - sampledAt));
  }

  void observe(const hover::Feedback &frame, uint32_t earliest, uint32_t now) {
    // Start the stationary interval when we first see a zero after movement or a feedback gap.
    if (!stillFor(now, 0)) stillSince = now;
    last = frame;
    sampledAt = earliest;
    received = true;
  }

  bool releasedSince(uint32_t requestAt, uint32_t now) const {
    return fresh(now) && now - sampledAt < now - requestAt && (last.cmdLed & hover::FREEWHEEL_RELEASED);
  }
};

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
    bool hard;
    if (!gate.takeCommand(now, d, &hard)) return false;
    out = d.isZero() ? Motion{0, 0} : ramp.step(out, toMotion(d, limits, maxPct));
    if (hard) hover::buildHardStop(frame);
    else hover::buildCommand(out.steer, out.speed, frame);
    lastMs = now;
    return true;
  }
};
