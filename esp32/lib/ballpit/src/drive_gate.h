// Both transports use the ESP32's clock. A ticket must reach the page before it can sample a control.
#pragma once
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

constexpr uint32_t INPUT_TIMEOUT_MS = 250, FEEDBACK_TIMEOUT_MS = 250, STATUS_MS = 100;

struct Drive {
  int8_t speed, steer;
  bool isZero() const { return speed == 0 && steer == 0; }
};

struct ControlSample {
  uint64_t ticket;
  uint32_t seq;
  Drive drive;
  bool held;  // A centred stick under a thumb is still held.
};

inline bool parseControl(const char *p, ControlSample &s) {
  if ((*p != 'd' && *p != 'r') || p[1] != ' ') return false;
  bool held = *p == 'd';
  p += 2;
  if (strspn(p, "0123456789abcdef") != 16 || p[16] != ' ') return false;
  uint64_t ticket = strtoull(p, nullptr, 16);
  p += 17;
  if (*p < '0' || *p > '9') return false;
  char *end;
  errno = 0;
  unsigned long seq = strtoul(p, &end, 10);
  if (!ticket || !seq || errno || seq > UINT32_MAX || *end != ' ') return false;
  p = end + 1;
  long speed = strtol(p, &end, 10);
  if (end == p || speed < -100 || speed > 100 || *end != ' ') return false;
  p = end + 1;
  long steer = strtol(p, &end, 10);
  if (end == p || *end || steer < -100 || steer > 100 || (!held && (steer || speed))) return false;
  s = {ticket, (uint32_t)seq, {(int8_t)speed, (int8_t)steer}, held};
  return true;
}

class Tickets {
  struct Ticket { uint64_t id; uint32_t issued; };
  static constexpr unsigned ticketCount = 1 + (INPUT_TIMEOUT_MS - 1) / STATUS_MS;
  Ticket tickets_[ticketCount]{};
  unsigned next_ = 0;
  uint32_t seq_ = 0;
 public:
  void issue(uint64_t id, uint32_t now) {
    tickets_[next_] = {id, now};
    next_ = (next_ + 1) % ticketCount;
  }
  bool consume(const ControlSample &s, uint32_t now, uint32_t &issued) {
    if (!s.ticket || s.seq <= seq_) return false;
    for (const auto &t : tickets_) {
      if (s.ticket != t.id || now - t.issued >= INPUT_TIMEOUT_MS) continue;
      seq_ = s.seq;
      issued = t.issued;
      return true;
    }
    return false;
  }
};

class DriveGate {
 public:
  void reset() {
    tickets_ = {};
    armed_ = neutralDue_ = stopDue_ = hardDue_ = false;
    drive_ = {0, 0};
  }

  void loseFeedback() { feedbackLive_ = false; reset(); }

  void poll(uint32_t now) {
    if (feedbackLive_ && now - feedbackAt_ >= FEEDBACK_TIMEOUT_MS) loseFeedback();
    if ((armed_ || stopDue_) && now - sampleAt_ >= INPUT_TIMEOUT_MS) reset();
  }

  void feedback(uint32_t earliestArrival, uint32_t now) {
    poll(now);  // a new frame cannot hide an outage in the old session
    if (now - earliestArrival >= FEEDBACK_TIMEOUT_MS) return;
    feedbackAt_ = earliestArrival;
    feedbackLive_ = true;
  }

  bool issue(uint64_t id, uint32_t now) {
    poll(now);
    if (!feedbackLive_ || !id) return false;
    tickets_.issue(id, now);
    return true;
  }

  bool onInput(const ControlSample &s, uint32_t now) {
    poll(now);
    uint32_t issued;
    if (!feedbackLive_ || !tickets_.consume(s, now, issued) || (!armed_ && s.held)) return false;
    if (!s.held) neutralDue_ = true;
    armed_ = true;
    drive_ = s.drive;
    sampleAt_ = issued;
    return true;
  }

  void stop(uint32_t now, bool hard = false) {
    poll(now);
    bool sendNeutral = armed_ || stopDue_;
    bool sendHard = sendNeutral && (hard || hardDue_);
    reset();
    stopDue_ = sendNeutral;  // one explicit STOP frame, only within the original deadline
    hardDue_ = sendHard;
  }

  bool takeCommand(uint32_t now, Drive &d, bool *hard = nullptr) {
    poll(now);
    d = {0, 0};
    if (hard) *hard = hardDue_;
    if (stopDue_ || neutralDue_) {
      stopDue_ = neutralDue_ = hardDue_ = false;
      return true;
    }
    if (!armed_) return false;  // silence lets the stock motor timeout expire
    d = drive_;
    return true;
  }

  Drive current() const { return drive_; }
  bool armed() const { return armed_; }

 private:
  Tickets tickets_;
  uint32_t sampleAt_ = 0, feedbackAt_ = 0;
  bool feedbackLive_ = false, armed_ = false, neutralDue_ = false, stopDue_ = false, hardDue_ = false;
  Drive drive_{0, 0};
};
