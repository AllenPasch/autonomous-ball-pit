#pragma once
#include <stdint.h>
#include <initializer_list>
enum Result { FAULT, DISTANCE, NO_ECHO };
constexpr uint32_t deadlineUs = 45000;
inline Result classify(uint32_t us, uint32_t low = 37000, uint32_t high = 39000) {
  if (us >= deadlineUs)
    return FAULT;
  if (us * 343 >= 40000 && us * 343 <= 8000000)
    return DISTANCE;
  return us >= low && us <= high ? NO_ECHO : FAULT;
}
inline Result measure(bool busy, uint32_t start, uint32_t rise, uint32_t fall, uint32_t low = 37000,
                      uint32_t high = 39000) {
  if (busy || rise - start >= deadlineUs || fall - start >= deadlineUs)
    return FAULT;
  return classify(fall - rise, low, high);
}
template <unsigned N> struct Schedule {
  bool fired[N]{}, started = false;
  unsigned previous = 0;
  uint32_t at[N]{};
  bool ready(unsigned i, uint32_t now) const {
    return i < N && (!started || now - at[previous] >= 40000) && (!fired[i] || now - at[i] >= 80000);
  }
  void start(unsigned i, uint32_t now) {
    previous = i;
    started = fired[i] = true;
    at[i] = now;
  }
};
