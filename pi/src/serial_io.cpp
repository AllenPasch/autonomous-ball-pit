#include "serial_io.hpp"
#include <cerrno>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <termios.h>
namespace pit {
void Port::closePort() {
  if (fd >= 0)
    close(fd);
  fd = -1;
}
bool Port::openPort(const std::string &device) {
  fd = open(device.c_str(), O_RDWR | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
  if (fd < 0)
    return false;
  termios t{};
  if (tcgetattr(fd, &t) < 0) {
    closePort();
    return false;
  }
  cfmakeraw(&t);
  t.c_cflag = CS8 | CLOCAL | CREAD;
  cfsetspeed(&t, B115200);
  if (tcsetattr(fd, TCSANOW, &t) < 0) {
    closePort();
    return false;
  }
  discard();
  return true;
}
void Port::discard() {
  if (fd >= 0)
    tcflush(fd, TCIFLUSH);
}
int Port::receive(uint8_t *buf, size_t n) {
  pollfd p{fd, POLLIN, 0};
  if (fd < 0 || poll(&p, 1, 0) < 0 || (p.revents & (POLLERR | POLLNVAL | POLLHUP)))
    return -1;
  if (!p.revents)
    return 0;
  int got = read(fd, buf, n);
  if (got < 0 && errno == EAGAIN)
    return 0;
  return got > 0 ? got : -1;
}
bool Port::idle() const {
  int queued;
  return fd >= 0 && ioctl(fd, TIOCOUTQ, &queued) == 0 && !queued;
}
bool Port::send(const void *buf, size_t n) {
  return n > 0 && write(fd, buf, n) == ssize_t(n);
}
} // namespace pit
