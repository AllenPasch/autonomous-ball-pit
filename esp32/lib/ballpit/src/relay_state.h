#pragma once
#include "drive_gate.h"
#include "../../../../shared/serial_record.h"

// Only the Pi grants a transfer. In-progress updates cannot expire.
struct Grant {
  static constexpr uint32_t deadline = 10000;
  uint32_t link = 0, seq = 0, since = 0, client = 0;
  bool ota = false, granted = false, active = false;
  bool expired(uint32_t now) const { return link && !active && now - since >= deadline; }
  bool ask(uint32_t connection, uint32_t request, uint32_t now, uint32_t ip, bool platform) {
    if (link || !connection || !request)
      return false;
    link = connection;
    seq = request;
    since = now;
    client = ip;
    ota = platform;
    return true;
  }
  bool grant(uint32_t connection, uint32_t request, uint32_t now) {
    if (!link || link != connection || seq != request || granted || expired(now))
      return false;
    granted = true;
    since = now;
    return true;
  }
  bool consume(uint32_t connection, uint32_t ip, bool platform, uint32_t now) {
    if (link != connection || client != ip || ota != platform || !granted || active || expired(now))
      return false;
    active = true;
    return true;
  }
};

struct RelayState {
  uint32_t pollAt = 0;
  int speed = 0, steer = 0, left = 0, right = 0, bat = 0, temp = 0, fb = -1, fw = 0;
  int armed = 0, mask = 15, rest = 0;
  char reason[32] = "Pi_unavailable", ticket[17] = "";
  int age(uint32_t now) const {
    if (fb < 0 || now - pollAt >= FEEDBACK_TIMEOUT_MS)
      return -1;
    int total = fb + (now - pollAt);
    return total < int(FEEDBACK_TIMEOUT_MS) ? total : -1;
  }
  bool read(const wire::Record &r, uint32_t link, uint32_t poll, uint32_t driver, uint32_t at) {
    uint32_t id, still;
    if (!r.is("relay", link, "state", 15) || poll != r.seq || !r.get(0, id) || id != driver ||
        strlen(r.args[1]) != 16 || strspn(r.args[1], "abcdef0123456789") != 16 ||
        strlen(r.args[4]) >= sizeof reason ||
        r.args[4][strspn(r.args[4], "_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")] ||
        !r.get(13, still))
      return false;
    auto field = [&](int i, int &value, int lo, int hi) {
      char *end;
      errno = 0;
      long v = strtol(r.args[i], &end, 10);
      if (errno || *end || v < lo || v > hi)
        return false;
      value = int(v);
      return true;
    };
    if (!field(2, armed, 0, 1) || !field(3, mask, 0, 15) || !field(5, speed, -500, 1000) ||
        !field(6, steer, -1000, 1000) || !field(7, left, -32768, 32767) || !field(8, right, -32768, 32767) ||
        !field(9, bat, -32768, 32767) || !field(10, temp, -32768, 32767) || !field(11, fb, -1, 249) ||
        !field(12, fw, 0, 2) || !field(14, rest, 0, 1))
      return false;
    strcpy(ticket, strcmp(r.args[1], "0000000000000000") ? r.args[1] : "");
    strcpy(reason, r.args[4]);
    pollAt = at;
    return true;
  }
};
