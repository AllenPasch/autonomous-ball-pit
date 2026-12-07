# ESP32 drive controller (milestones 2–3)

Phone, laptop or the [app](../app/README.md) → ESP32 (Wi-Fi hotspot `ballpit` or Bluetooth LE) → UART → hoverboard [FOC firmware](https://github.com/EFeru/hoverboard-firmware-hack-FOC) (`VARIANT_USART`, `SPD_MODE`, `N_MOT_MAX 150`).

No safety sensors yet. The [safety plan](../docs/safety-plan/README.md) still applies: a teammate beside the pit, physical stops, wheels raised for the first tests. Bench findings and decisions: [docs/notes/2026-12-07-wheel-bench.md](../docs/notes/2026-12-07-wheel-bench.md).

Board: ESP32-WROOM DevKit with CH340 USB-C (classic ESP32: Wi-Fi + Bluetooth). Not an ESP32-H2: it has no Wi-Fi.

## Wiring

| ESP32 DevKit | Connects to |
|---|---|
| **D17** (TX2) | hoverboard left sensor cable **RX** (green) |
| **D16** (RX2) | hoverboard left sensor cable **TX** (blue) |
| **GND** | sensor cable **GND** (black), LED supply GND, buck converter OUT− |
| **D4** | LED strip **DIN** (via ~330 Ω) |
| **VIN** | buck converter **OUT+ 5.0 V** (in the vehicle; USB-C on the bench) |

The sensor cable's **red wire is 15 V** (measured 14.4 V). Never connect it to an ESP32 pin; it may only feed a buck converter's input.

### Power

The mainboard's supply pins are too weak for the ESP32 (Wi-Fi/BLE peaks 300–500 mA). Ratings from the [pinout](https://github.com/lucysrausch/hoverboard-firmware-hack/blob/master/pinout.png):

| Mainboard pin | Rating | Use |
|---|---|---|
| 3.3 V (PRG/SWD header) | 50 mA | ST-Link pin 1 reference only |
| 5 V (hall cables) | 100 mA, used by the hall sensors | none |
| 15 V (sensor cables, red) | 200 mA | buck converter → 5 V → ESP32 VIN (~60–100 mA at 15 V) |

**LED strip:** own 5 V converter from the battery (36–42 V in, several amps out). Common ground with the ESP32. Never power it from the ESP32 or the 15 V line.

## Build and flash

```sh
cp include/secrets.example.h include/secrets.h   # Wi-Fi, update password, 6-digit Bluetooth PIN
pio test -e native                                # logic tests (drive gate, ramps, protocol, lights)
pio run -e usb -t upload                          # USB-C (hold BOOT if it won't connect)
```

The partition table (`min_spiffs.csv`, 1.9 MB app slots for Wi-Fi + BLE) only changes with a USB flash. Afterwards, updates work over Wi-Fi when the pit has been at rest for 2 s (or is in freewheel):

- **Browser:** join `ballpit`, open http://192.168.4.1/update (user `ballpit`, password `OTA_PASSWORD`), pick `.pio/build/usb/firmware.bin` after `pio run -e usb`, upload. The ESP32 restarts.
- **Laptop:** join `ballpit`, `export BALLPIT_OTA_PASSWORD=...`, then `pio run -e ota -t upload`.

## Control UI (shared with the app)

[`web/index.html`](web/index.html) is the single source of the controls. `tools/embed_web.py` builds it into the firmware (`src/web_pages.h`, generated), and the app bundles the same file. Join the `ballpit` hotspot; the page opens by itself (captive portal), otherwise open http://192.168.4.1/. Hold the phone sideways.

- **Thumbstick (left):** appears where the thumb lands. Up drives, down reverses, sideways steers; further = faster; let go = stop.
- **Turn (yellow):** hold to pivot on the spot.
- **STOP (red):** works from every phone, also for watchers. Holds the wheels; the driver releases and moves again. Ends freewheel.
- **Speed limit (right in landscape, bottom in portrait):** 10–100 % of `N_MOT_MAX` (150 rpm ≈ 4.7 km/h on 6.5" wheels), reverse is half. **Locked:** hold the lock 1 s to unlock; it locks again 4 s after the last change. Starts at 40 % after every boot.
- **Freewheel:** only at standstill. The ESP32 stops sending, the wheel board times out to zero power (triple beep), the pit can be pushed by hand. Driving is blocked until it is switched off.
- **Lights:** cycles Rainbow → Ball pit → Warm white → Signals only.
- **Edge glow:** the screen edges mirror the LED strip (top = front), synced to the ESP32 clock.
- First phone to connect drives; others watch and get **Take control** when the driver leaves.

## Safety behaviour

- Motion needs fresh input: a numbered message every 50 ms. Older than 250 ms (frozen page, Wi-Fi/BLE drop, hidden app) ends motion, and holding after that is not enough: release first.
- STOP, a driver change, freewheel or an update reset the gate: release before moving.
- ESP32 ramp: 0 → full in 1 s, full → 0 in 0.5 s, on top of the wheel firmware's own ramp.
- The wheel board stops by itself after ~0.8 s without valid frames (ESP32 crash, cable off).
- Bluetooth commands need an encrypted, PIN-paired link; only one driver across Wi-Fi and Bluetooth.

## Protocol

Same text messages over WebSocket (`ws://192.168.4.1:81`) and BLE (service `6b1d0001-5f1a-4d2e-9c55-ba11b17b0a11`, write `…0002`, notify `…0003`):

| Message | Meaning |
|---|---|
| `<seq> <speed%> <steer%>` | drive request, −100..100, seq must increase |
| `stop` | anyone: stop, end freewheel |
| `claim` | take the free driver slot |
| `max <10..100>` | speed limit |
| `fw 0\|1` | freewheel off/on |
| `fx <0..3>` | light effect |

Status (every 200 ms, < 180 bytes for BLE): `{"me","drv","spd","str","arm","max","fw","fx","ms","note","fb","bat","l","r","t"}`.

## LED strip

WS2812B/SK6812 (GRB). Order: from the **front-left corner clockwise** (front, right side, back, left side), counts in `LED_LAYOUT` (`include/config.h`, default 60/120/60/120) and `LAYOUT` in `web/index.html` (keep both in step). Brightness capped at 64/255.

- Turning: amber blink (1.5 Hz) on that side plus its front and back corners.
- Reversing: red blink on the back.
- Front centre never blinks. Freewheel: slow orange breathing.

## Tests with wheels raised (safety plan)

1. Each control moves the right way; releasing stops.
2. Freeze the input while holding the stick (pause the page in dev tools, or switch off Wi-Fi): wheels stop within ~0.3 s plus the ramp. Resuming must not restart them.
3. Unplug the UART cable while driving: wheels stop.
4. Same over Bluetooth in the app: switch Bluetooth off while driving.
5. Power-cycle and repeat.
