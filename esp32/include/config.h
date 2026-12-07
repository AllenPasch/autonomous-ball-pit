// Tunable settings. Secrets (Wi-Fi and update passwords) live in secrets.h.
#pragma once
#include "lights.h"
#include "motion.h"

// UART2 to the hoverboard's left sensor cable (USART2, 3.3 V only). Never connect its 15 V wire.
constexpr int HOVER_RX_PIN = 16;  // to hoverboard TX (blue)
constexpr int HOVER_TX_PIN = 17;  // to hoverboard RX (green)
constexpr uint32_t HOVER_BAUD = 115200;
constexpr uint32_t HOVER_SEND_MS = 20;  // wheel board drops to zero power after ~0.8 s without a valid frame

// Inputs are -1000..1000; the wheel firmware maps 1000 to N_MOT_MAX (150 rpm, the hard ceiling).
// 100 % on the page = these values times the driver's speed limit.
constexpr MotionLimits LIMITS = {1000, 500, 1000};  // forward, reverse, steer (pivot: each wheel half)
constexpr uint8_t DEFAULT_MAX_PCT = 40;             // speed limit after boot
constexpr uint8_t MIN_MAX_PCT = 10;
// ESP32-side ramp per 20 ms tick, on top of the wheel firmware's own: 0 -> full in 1 s, full -> 0 in 0.5 s.
constexpr Ramp RAMP = {20, 40};

constexpr uint32_t INPUT_TIMEOUT_MS = 250;  // page sends every 50 ms while open
constexpr uint32_t STATUS_MS = 200;         // status push to browsers
constexpr uint32_t IDLE_MS = 2000;          // updates accepted only after this long at rest
constexpr int16_t STILL_RPM = 5;            // wheels count as still below this

constexpr const char *AP_SSID = "ballpit";
constexpr const char *HOSTNAME = "ballpit";

// LED strip (WS2812B/SK6812-style, GRB). Data on GPIO4 = "D4" on the DevKit.
// Order: from the front-left corner clockwise (front, right side, back, left side). Set the real counts.
constexpr int LED_PIN = 4;
constexpr StripLayout LED_LAYOUT = {60, 120, 60, 120};  // 1 x 2 m platform at 60 LEDs/m. Keep LAYOUT in web/index.html in step
constexpr uint8_t LED_BRIGHTNESS = 64;                   // 0..255; caps current draw (~25 %)
constexpr uint32_t LED_FRAME_MS = 33;                    // ~30 fps
