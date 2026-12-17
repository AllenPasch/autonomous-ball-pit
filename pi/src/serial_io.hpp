#pragma once
#include <string>
#include <cstdint>
#include <unistd.h>
namespace pit {
class Port {
  int fd = -1;

public:
  Port() = default;
  ~Port() { closePort(); }
  Port(const Port &) = delete;
  Port &operator=(const Port &) = delete;
  void closePort();
  bool connected() const { return fd >= 0; }
  bool openPort(const std::string &device);
  int receive(uint8_t *buffer, size_t length);
  bool idle() const;
  bool send(const void *buf, size_t n);
  void discard();
};
} // namespace pit
