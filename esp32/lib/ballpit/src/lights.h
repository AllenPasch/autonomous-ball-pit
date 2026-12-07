// LED strip around the vehicle. Pure logic, no Arduino: unit-tested on the host.
//
// Strip order, seen from above, starting at the front-left corner and running clockwise:
//   front (left -> right), right side (front -> back), back (right -> left), left side (back -> front).
// Signals override the effect:
//   turning left/right  amber blink on that side, the matching front and back corners
//   reversing           red blink on the back
//   freewheel           slow orange breathing everywhere else
// The front centre is never part of a signal, so it always shows the effect.
// Blink rate 1.5 Hz (car-like, well below the 3 Hz photosensitivity guideline).
#pragma once
#include <stdint.h>

struct Rgb {
  uint8_t r, g, b;
  bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
};

enum class Effect : uint8_t { Rainbow, BallPit, Calm, SignalsOnly, Count };

struct StripLayout {
  uint16_t front, right, back, left;
  uint16_t total() const { return front + right + back + left; }
};

struct LightState {
  int8_t speed;  // driver request, percent
  int8_t steer;
  bool freewheel;
  Effect effect;
  uint32_t ms;
};

namespace lights {

constexpr Rgb AMBER = {255, 140, 0};
constexpr Rgb RED = {255, 0, 0};
constexpr Rgb OFF = {0, 0, 0};
constexpr uint32_t BLINK_MS = 667;      // 1.5 Hz
constexpr int8_t TURN_THRESHOLD = 15;   // percent steer
constexpr int8_t REVERSE_THRESHOLD = 5; // percent speed
constexpr uint8_t CORNER_PCT = 25;      // share of front/back that blinks with a side

enum class Seg : uint8_t { Front, Right, Back, Left };

struct Where {
  Seg seg;
  uint16_t pos;  // index inside the segment, in strip order
  uint16_t len;
};

inline Where locate(uint16_t i, const StripLayout &l) {
  if (i < l.front) return {Seg::Front, i, l.front};
  i -= l.front;
  if (i < l.right) return {Seg::Right, i, l.right};
  i -= l.right;
  if (i < l.back) return {Seg::Back, i, l.back};
  return {Seg::Left, (uint16_t)(i - l.back), l.left};
}

// Front runs left->right, back runs right->left, so "near the start" means left on the front, right on the back.
inline bool nearStart(const Where &w) { return (uint32_t)w.pos * 100 < (uint32_t)w.len * CORNER_PCT; }
inline bool nearEnd(const Where &w) { return (uint32_t)(w.pos + 1) * 100 > (uint32_t)w.len * (100 - CORNER_PCT); }

inline bool onLeft(const Where &w) {
  return w.seg == Seg::Left || (w.seg == Seg::Front && nearStart(w)) || (w.seg == Seg::Back && nearEnd(w));
}
inline bool onRight(const Where &w) {
  return w.seg == Seg::Right || (w.seg == Seg::Front && nearEnd(w)) || (w.seg == Seg::Back && nearStart(w));
}

inline Rgb wheel(uint8_t h) {  // hue 0..255 -> fully saturated colour
  if (h < 85) return {(uint8_t)(255 - h * 3), (uint8_t)(h * 3), 0};
  if (h < 170) { h -= 85; return {0, (uint8_t)(255 - h * 3), (uint8_t)(h * 3)}; }
  h -= 170;
  return {(uint8_t)(h * 3), 0, (uint8_t)(255 - h * 3)};
}

inline Rgb scale(Rgb c, uint8_t k) { return {(uint8_t)(c.r * k / 255), (uint8_t)(c.g * k / 255), (uint8_t)(c.b * k / 255)}; }

inline Rgb effect(uint16_t i, uint16_t total, const LightState &s) {
  switch (s.effect) {
    case Effect::Rainbow:
      return wheel((uint8_t)(i * 256u / (total ? total : 1) + s.ms / 20));
    case Effect::BallPit: {  // colourful "balls" that slowly swap colours
      static const Rgb palette[] = {{239, 62, 54}, {255, 197, 49}, {61, 123, 255}, {49, 196, 108}, {255, 138, 43}};
      uint32_t ball = i / 6, hash = ball * 2654435761u;
      return palette[((hash >> 7) + s.ms / 3000) % 5];
    }
    case Effect::Calm:
      return {255, 180, 110};
    default:
      return OFF;
  }
}

inline Rgb pixel(uint16_t i, const StripLayout &l, const LightState &s) {
  Where w = locate(i, l);
  bool blinkOn = s.ms % BLINK_MS < BLINK_MS / 2;
  bool left = s.steer <= -TURN_THRESHOLD, right = s.steer >= TURN_THRESHOLD;
  if ((left && onLeft(w)) || (right && onRight(w))) return blinkOn ? AMBER : OFF;
  if (s.speed <= -REVERSE_THRESHOLD && w.seg == Seg::Back) return blinkOn ? RED : OFF;
  if (s.freewheel) {  // 2 s breathing in orange
    uint32_t p = s.ms % 2000;
    uint8_t k = (uint8_t)(40 + (p < 1000 ? p : 2000 - p) * 215 / 1000);
    return scale({255, 120, 0}, k);
  }
  return effect(i, l.total(), s);
}

}  // namespace lights
