# Wheel bench, 7 Dec 2026 (milestone 2)

Phone → `ballpit` hotspot → ESP32 → UART → hoverboard board drives both wheels, wheels raised. [Safety plan](../safety-plan/README.md) · [ESP32 firmware](../../esp32/README.md)

## Setup that worked

| Part | Detail |
|---|---|
| Wheel board | Single mainboard, **GD32F103RCT6** (STM32F103 clone), labelled -15105A R1.1 |
| Firmware | [EFeru FOC](https://github.com/EFeru/hoverboard-firmware-hack-FOC) @ `4f141cb`: `VARIANT_USART`, `CTRL_MOD_REQ SPD_MODE`, `N_MOT_MAX 150`. Everything else default. Flash 11 % |
| Programmer | Genuine ST-LINK/V2 (V2J46S7), OpenOCD 0.12 on macOS, `interface/stlink.cfg` + `target/stm32f1x.cfg`. No `CPUTAPID` override needed |
| ESP32 | ESP32-WROOM DevKit, CH340 USB-C. D17 → board RX (green), D16 → board TX (blue), GND (black). Red 15 V wire not connected (measured 14.4 V) |
| Power | Bench supply 38–40 V, 0.5 A limit |

## Lessons

- **A genuine ST-LINK/V2 needs pin 1 (VAPP) on the board's 3V3.** Without it OpenOCD reports `Target voltage: 0.46` and cannot connect. Pin 1 is a sense input (measured ~0 V with nothing attached), so it does not power the board. The hoverboard guides' "don't connect 3.3 V" warning is about clones, which output 3.3 V. Never use pin 19.
- **Pinout, connector notch down, looking in:** top row even pins (2…20), bottom row odd (1…19), both counted from the left. GND pin 4 = top 2nd, SWDIO pin 7 = bottom 4th, SWCLK pin 9 = bottom 5th, VAPP pin 1 = bottom 1st. Confirm with a continuity test: pins 4–20 are all ground.
- Hold the power button during probe, unlock and flash. `stm32f1x unlock 0` worked first time (256 KiB flash). Power-cycle before flashing.
- **Idle current:** about 110–150 mA at 38 V before and after flashing, including before the power button is pressed. Unexplained, not rising; keep watching.
- **Beep codes:** 3 low beeps repeating = serial timeout (no valid frames). Stops once the ESP32 sends.
- **Speed mode holds 0 rpm actively.** The wheels resist being turned by hand when the command is zero. Good for boarding, bad for pushing.
- **Serial timeout gives near-freewheel.** With the UART line off, the board drops to zero power and the wheels turn by hand. The ESP32 freewheel toggle uses this (it stops sending), so no wheel firmware change was needed.
- Measured 40.5 V on the board's feedback with the supply at 40 V; feedback battery reading is usable.
- First PlatformIO ESP32 build needs ~2 GB of disk for toolchains.

## Load

Platform 35 kg + wooden panels + three adults ≈ **300 kg**. A hoverboard is built for ~100–120 kg. Expect longer stopping distances, high motor current and heat on long runs. The plan's ballast tests (140 kg seated, 210 kg standing) must come before riders.

## Open: wheel firmware changes (one reflash, decide after loaded tests)

- `N_MOT_MAX`: hard speed ceiling. 150 rpm ≈ 4.7 km/h on 6.5" wheels; the page's slider scales below it.
- `I_MOT_MAX` / `I_DC_MAX`: current limits for 300 kg; check torque on start and board temperature.
- `DEFAULT_RATE` (ramp): set the board's own acceleration limit so it holds even if the ESP32 misbehaves.
- Consider `TRQ_MODE` (+ `STANDSTILL_HOLD_ENABLE`) if speed mode feels harsh with people on board (README recommends torque mode for seated humans).
- Motor directions: verify, then `INVERT_L/R_DIRECTION` if needed.

## Decisions (7 Dec)

| Decision | Why | Where |
|---|---|---|
| ESP32-WROOM DevKit (USB-C) as controller, not the ESP32-P4 board or ESP32-H2 | Wi-Fi + BLE, USB flashing, enough for milestones 2–3. The H2 has no Wi-Fi | [esp32/](../../esp32/README.md) |
| FOC firmware in **speed mode**, `N_MOT_MAX 150` | Teammate's choice; low hard ceiling for bench and first loaded tests | wheel firmware config |
| Hold-to-drive with sequence numbers, 250 ms expiry, release-before-move | Safety plan: a frozen or repeated input must never renew motion | `lib/ballpit/src/drive_gate.h` |
| ESP32-side ramp (1 s up, 0.5 s down) on top of the board's ramp | Smooth with ~300 kg; the board ramp stays the hard limit | `include/config.h` |
| **Freewheel = stop sending frames** | Wheel board's serial timeout drops to zero power and the pit can be pushed. No wheel-firmware change needed. Only at standstill, STOP ends it | `src/main.cpp` |
| Speed limit slider 10–100 %, **locked by default** (hold 1 s, relocks after 4 s) | Prevent accidental speed changes while driving | `web/index.html` |
| One control UI file for ESP32 page and app | Single source; embedded at build time | `web/index.html`, `tools/embed_web.py` |
| **BLE directly on the ESP32**, PIN pairing, one driver across Wi-Fi + BLE | Owner's request for a native app with Bluetooth | `src/ble_link.h`, [app/](../../app/README.md) |
| LED strip on D4 with turn/reverse signals and effects; screen edges mirror it | Owner's request | `lib/ballpit/src/lights.h` |
| Native app: SwiftUI shell + WKWebView, iOS/iPadOS/macOS, TestFlight "Ball Pit Controller" | Same UI everywhere; "Ball Pit" was taken in the App Store | [app/](../../app/README.md) |
| ESP32 power from the sensor cable's 15 V via a 5 V buck converter into VIN | Mainboard 3.3 V (50 mA) and 5 V (100 mA) are too weak; 15 V allows 200 mA | [esp32/](../../esp32/README.md#power) |

### For review: differences from the safety plan

- **Milestone 10** plans the Bluetooth handheld via the **Raspberry Pi**. This build connects the app's BLE straight to the ESP32. Fine while the ESP32 is the only UART sender (milestones 2–4); at milestone 5 the ESP32 must forward requests to the Pi instead of driving the board.
- **Milestone 8** (website and app) arrived early as a supervisor-style controller: no guest roles, waypoints or supervisor list yet. Whoever connects first drives.
- **Milestone 9** (intention lights): the LED strip currently shows driving signals and effects, not the plan's red/yellow/green/blue permission colours. Decide whether to merge both.
- The BLE PIN and Wi-Fi password live in `esp32/include/secrets.h` (not committed). Anyone with them can drive; rotate them before the event.

## Ideas for later

- Show measured km/h from wheel rpm on the strip/edge glow.
- Captive portal: check iOS behaviour inside the captive-portal sheet vs. Safari.
- Real LED counts and start corner, then update `LED_LAYOUT` and the page's `LAYOUT`.
- Wi-Fi auto-join in the app (needs the Hotspot Configuration capability).
