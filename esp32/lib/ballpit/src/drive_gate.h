// Decides which drive request is live. Pure logic, no Arduino: unit-tested on the host.
//
// Rules (docs/safety-plan/stopping-and-tests.md):
// - Motion needs a fresh input. A repeated or older sequence number never renews it.
// - Input older than timeoutMs ends motion.
// - After a timeout, STOP or driver change, motion needs a release (zero request) first.
#pragma once
#include <stdint.h>

// Driver request in percent of the current limits: speed + forward, steer + right.
struct Drive {
  int8_t speed;
  int8_t steer;
  bool isZero() const { return speed == 0 && steer == 0; }
};

inline int8_t clampPct(long v) { return (int8_t)(v > 100 ? 100 : (v < -100 ? -100 : v)); }

class DriveGate {
 public:
  explicit DriveGate(uint32_t timeoutMs) : timeoutMs_(timeoutMs) {}

  // A message from the current driver. Returns false if ignored as stale.
  bool onInput(Drive d, uint32_t seq, uint32_t nowMs) {
    if (haveSeq_ && seq <= lastSeq_) return false;
    haveSeq_ = true;
    lastSeq_ = seq;
    lastMs_ = nowMs;
    if (d.isZero()) armed_ = true;
    drive_ = armed_ ? d : Drive{0, 0};
    return true;
  }

  Drive current(uint32_t nowMs) {
    // Signed age: a nowMs read just before an input arrived must not look like a timeout.
    if (!drive_.isZero() && (int32_t)(nowMs - lastMs_) > (int32_t)timeoutMs_) {
      drive_ = {0, 0};
      armed_ = false;
    }
    return drive_;
  }

  // STOP, driver change or mode change: stop and require a release before moving.
  void reset() {
    drive_ = {0, 0};
    armed_ = false;
    haveSeq_ = false;
  }

  uint32_t lastInputMs() const { return lastMs_; }
  bool armed() const { return armed_; }

 private:
  uint32_t timeoutMs_;
  uint32_t lastMs_ = 0;
  uint32_t lastSeq_ = 0;
  bool haveSeq_ = false;
  bool armed_ = false;
  Drive drive_ = {0, 0};
};
