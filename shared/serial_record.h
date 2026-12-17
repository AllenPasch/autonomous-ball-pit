#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

// ASCII "1 role connection sequence operation [fields]*CCCC\n".
// Nonzero decimal uint32 IDs. CRC-16/CCITT-FALSE covers bytes before '*'.
// Up to 191 printable bytes plus newline. IDs and sequence use decimal.
// Both: hello -> ready (relay also carries driver and integer percent).
// sonar: read id -> DISTANCE|NO_ECHO id echo_us, or FAULT id.
// relay: driver id, max percent, fw 0|1, stop, hard-stop, upload,
// d|r 16hex-ticket phone-seq speed-percent steer-percent, poll.
// Upload response: granted or denied. Poll response: state driver ticket
// armed blocked-mask reason speed steer left-rpm right-rpm battery-cV
// temperature-tenths-C age-ms(-1 unknown) freewheel-mode still-ms at-rest.
namespace wire {
constexpr size_t capacity = 192;
inline uint16_t crc(const char *s) {
  uint16_t v = 0xffff;
  while (*s) {
    v ^= uint16_t(uint8_t(*s++)) << 8;
    for (int i = 0; i < 8; i++)
      v = (v & 0x8000) ? (v << 1) ^ 0x1021 : v << 1;
  }
  return v;
}
inline size_t encode(char (&line)[capacity], const char *role, uint32_t id, uint32_t seq, const char *op) {
  int n = snprintf(line, capacity, "1 %s %lu %lu %s", role, (unsigned long)id, (unsigned long)seq, op);
  if (!id || !seq || n <= 0 || size_t(n) + 7 > capacity || strpbrk(op, "*\r\n"))
    return 0;
  snprintf(line + n, 7, "*%04X\n", crc(line));
  return n + 6;
}
inline bool number(const char *s, uint32_t &out) {
  if (!s || !*s || s[strspn(s, "0123456789")])
    return false;
  errno = 0;
  unsigned long n = strtoul(s, nullptr, 10);
  if (errno || n > UINT32_MAX)
    return false;
  out = n;
  return true;
}
struct Record {
  char data[capacity], *role, *op, *args[20];
  unsigned count = 0;
  uint32_t id = 0, seq = 0;
  bool parse(const char *line) {
    if (strlen(line) >= capacity)
      return false;
    strcpy(data, line);
    char *c = strchr(data, '*');
    if (!c || strlen(c + 1) != 4 || strspn(c + 1, "0123456789ABCDEF") != 4)
      return false;
    *c++ = 0;
    if (crc(data) != strtoul(c, nullptr, 16))
      return false;
    char *ctx = nullptr;
    auto nextToken = [&]() { return strtok_r(nullptr, " ", &ctx); };
    char *v = strtok_r(data, " ", &ctx);
    if (!v || strcmp(v, "1") || !(role = nextToken()) || !number(nextToken(), id) || !id ||
        !number(nextToken(), seq) || !seq || !(op = nextToken()))
      return false;
    count = 0;
    while (auto token = nextToken()) {
      if (count == 20)
        return false;
      args[count++] = token;
    }
    return true;
  }
  bool is(const char *r, uint32_t link, const char *name, unsigned fields) const {
    return link == id && !strcmp(role, r) && !strcmp(op, name) && count == fields;
  }
  bool get(unsigned i, uint32_t &out) const { return i < count && number(args[i], out); }
};
struct Lines {
  char buf[capacity];
  size_t used = 0;
  // 0 incomplete, -1 damaged, 1 valid. Never parse an overlong record's suffix.
  int feed(char c, Record &r) {
    if (c == '\n') {
      bool complete = used < capacity;
      if (complete)
        buf[used] = 0;
      used = 0;
      return complete && r.parse(buf) ? 1 : -1;
    }
    if (c < 32 || c > 126 || used >= capacity - 1)
      used = capacity;
    else
      buf[used++] = c;
    return 0;
  }
};
} // namespace wire
