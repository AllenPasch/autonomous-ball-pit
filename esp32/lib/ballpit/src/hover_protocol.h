// Serial protocol of EFeru/hoverboard-firmware-hack-FOC (see Arduino/hoverserial/hoverserial.ino).
// All fields little-endian. Pure logic, no Arduino: unit-tested on the host.
#pragma once
#include <stdint.h>

namespace hover {

constexpr uint16_t START_FRAME = 0xABCD;
constexpr uint16_t HARD_STOP_FRAME = 0xABCE;  // Ball-pit firmware only; both motion words must be zero.
constexpr uint16_t FREEWHEEL_RELEASED = 0x8000;  // cmdLed bit set when both motor controllers have released speed control.
constexpr int COMMAND_SIZE = 8;    // start, steer, speed, checksum
constexpr int FEEDBACK_SIZE = 18;  // start, cmd1, cmd2, speedR, speedL, batVoltage, boardTemp, cmdLed, checksum

struct Feedback {
  int16_t cmd1, cmd2, speedR, speedL, batVoltage, boardTemp;  // batVoltage in V*100, boardTemp in °C*10
  uint16_t cmdLed;
};

inline void put16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
inline uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

inline void buildCommand(int16_t steer, int16_t speed, uint8_t out[COMMAND_SIZE]) {
  uint16_t checksum = START_FRAME ^ (uint16_t)steer ^ (uint16_t)speed;
  put16(out, START_FRAME);
  put16(out + 2, (uint16_t)steer);
  put16(out + 4, (uint16_t)speed);
  put16(out + 6, checksum);
}

inline void buildStop(uint16_t header, uint8_t out[COMMAND_SIZE]) {
  put16(out, header);
  put16(out + 2, 0);
  put16(out + 4, 0);
  put16(out + 6, header);
}

inline void buildHardStop(uint8_t out[COMMAND_SIZE]) {
  buildStop(HARD_STOP_FRAME, out);
}

// Byte-wise parser. Resyncs on the start frame; drops frames with a bad checksum.
class FeedbackParser {
 public:
  bool partial() const { return idx_ || prevValid_; }
  bool feed(uint8_t b, Feedback &out) {
    if (idx_ == 0) {
      if (prevValid_ && (uint16_t)(prev_ | (b << 8)) == START_FRAME) {
        buf_[0] = prev_;
        buf_[1] = b;
        idx_ = 2;
        prevValid_ = false;
        return false;
      }
      prev_ = b;
      prevValid_ = true;
      return false;
    }
    buf_[idx_++] = b;
    if (idx_ < FEEDBACK_SIZE) return false;
    idx_ = 0;
    uint16_t sum = 0;
    for (int i = 0; i < FEEDBACK_SIZE - 2; i += 2) sum ^= get16(buf_ + i);
    if (sum != get16(buf_ + FEEDBACK_SIZE - 2)) return false;
    out.cmd1 = (int16_t)get16(buf_ + 2);
    out.cmd2 = (int16_t)get16(buf_ + 4);
    out.speedR = (int16_t)get16(buf_ + 6);
    out.speedL = (int16_t)get16(buf_ + 8);
    out.batVoltage = (int16_t)get16(buf_ + 10);
    out.boardTemp = (int16_t)get16(buf_ + 12);
    out.cmdLed = get16(buf_ + 14);
    return true;
  }

 private:
  uint8_t buf_[FEEDBACK_SIZE] = {};
  int idx_ = 0;
  uint8_t prev_ = 0;
  bool prevValid_ = false;
};

}  // namespace hover
