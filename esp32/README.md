# ESP32 drive controller (milestones 2–3)

iPhone app (Wi-Fi or Bluetooth LE) or hotspot browser → ESP32 → UART → wheel board. The milestone 2 raised-wheel run used a 150 RPM speed-mode image. The separate milestone 3 candidate limits forward travel to 2.5 km/h, reverse to 0.5 km/h, turns to 3.8°/s and wheel acceleration to 5 RPM/s. The board does not report its installed speed setting. [Bench record](../docs/milestone-2/notes/2026-12-07-wheel-bench.md) · [Safety plan](../docs/safety-plan/README.md)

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

The partition table (`min_spiffs.csv`, 1.9 MB app slots for Wi-Fi + BLE) only changes with a USB flash. Browser and laptop Wi-Fi updates require two continuous seconds of fresh wheel reports with both speeds and both command echoes at zero. Driving input must be released or centred. The same check applies in Freewheel. Missing feedback resets the interval. USB flashing also works with the wheel board disconnected.

- **Browser:** join `ballpit`, open http://192.168.4.1/update (user `ballpit`, password `OTA_PASSWORD`), pick `.pio/build/usb/firmware.bin` after `pio run -e usb`, upload. The ESP32 restarts.
- **Laptop:** join `ballpit`, `export BALLPIT_OTA_PASSWORD=...`, then `pio run -e ota -t upload`.

## Control UI (shared with the app)

[`web/index.html`](web/index.html) is the single source of the controls. `tools/embed_web.py` builds it into the firmware (`src/web_pages.h`, generated), and the app bundles the same file. Join the `ballpit` hotspot; the page opens by itself (captive portal), otherwise open http://192.168.4.1/. Hold the phone sideways.

- **Thumbstick (left):** appears where the thumb lands. Up drives, down reverses, sideways steers; further = faster; let go = stop.
- **Turn (yellow):** hold to pivot on the spot.
- **STOP (red):** works for the driver and watchers. Cancels the current driving session and ends freewheel. It can send one neutral while the previous input and feedback are fresh. Release and a new press restore driving.
- **Speed limit (right in landscape, bottom in portrait):** 10–100 % of the configured command range. With the milestone 3 firmware, 50 % allows about 1.25 km/h forward or 0.25 km/h backward. The ESP32 uses −500 for full reverse. The speed readout converts the mean absolute wheel RPM estimates using the nominal 254 mm tyre diameter. Both wheels also spin during a pivot. **Locked:** hold the lock 1 s to unlock; it locks again 4 s after the last change. Starts at 40 % after every boot.
- **Freewheel** requires fresh zero wheel speeds and neutral commands. The ESP32 stops sending motor commands. The page shows **Freewheel requested** until fresh feedback confirms both wheel controllers have released speed control. It returns to **requested** if feedback expires. Earlier firmware cannot confirm release on screen.
- **Lights:** cycles Rainbow → Ball pit → Warm white → Signals only.
- **Edge glow:** the screen edges mirror the LED strip (top = front), synced to the ESP32 clock.
- First phone to connect drives; others watch and get **Take control** when the driver leaves.

## Safety behaviour

The ESP32 gives the current driver a random ticket every 100 ms while motor feedback is fresh. The iPhone or browser samples its touch controls every 50 ms. A sample is eligible only until **250 ms after the ESP32 issued that ticket**. Several fresh samples may share a ticket. Lost input or 250 ms without new, checksum-valid wheel feedback ends the session and all motor transmissions, including zeros. A delayed packet or continued status traffic cannot extend the old hold.

Normal movement goes through the ESP32 ramp. A physical control release requests neutral immediately. Startup, Stop, driver changes and sender-detected outages invalidate old tickets and require fresh feedback, a released control, neutral on the motor wire, and a new press. Closing the page or switching links also discards its gesture. Explicit Stop works without a driving ticket. About 0.8 s after the last valid UART frame, the milestone 3 wheel board starts a local hard stop. The ESP32 can stay silent throughout. [Milestone 3 fault timings](../docs/milestone-3/wheel-limits-and-timeout.md#what-to-record-on-the-raised-wheel-rig)

## Protocol

WebSocket and paired BLE use the same commands. The web page and the native app bundle need the matching ESP32 protocol for driving. Existing clients can still send Stop. BLE service `6b1d0001-5f1a-4d2e-9c55-ba11b17b0a11` uses write characteristic `…0002` and status characteristic `…0003`.

| Message | Meaning |
|---|---|
| `d <ticket> <seq> <speed%> <steer%>` | Physical control is held, including a centred stick. Signed axes are −100 through 100. |
| `r <ticket> <seq> 0 0` | Physical controls released. The next eligible frame is neutral even if a new press arrives first. |
| `stop` | Any connected controller can cancel movement. |
| `hard-stop` | The current driver can issue one urgent zero-motion frame on a live session. Normal Stop and releasing a control use ordinary neutral. |
| `claim` | Take the free driver slot. |
| `max <10..100>` · `fw 0\|1` · `fx <0..3>` | Driver speed limit, freewheel setting or light effect. |

The ticket is 16 lowercase hex digits. The positive 32-bit sequence increases across tickets within a session. Status includes `key` for the authorised driver, `arm` for observed release, `spd/str` for the accepted driver request in percent, `fb` for conservative feedback age in milliseconds, and `l/r` for board-estimated RPM. A short BLE notification `!` means read the complete status characteristic. Status `fw` is 0 for off, 1 for requested and 2 for a fresh release confirmation after the request. The 18-byte UART feedback frame carries confirmation in bit 15 of `cmdLed`. Older firmware leaves that bit clear. The ball-pit firmware also recognises the eight-byte hard stop `CE AB 00 00 00 00 CE AB`. The ESP32 sends no further frames once input or wheel feedback expires. [UART format and powered braking](../docs/milestone-3/wheel-limits-and-timeout.md#motor-uart-commands)

## LED strip

WS2812B/SK6812 (GRB). Order: from the **front-left corner clockwise** (front, right side, back, left side), counts in `LED_LAYOUT` (`include/config.h`, default 60/120/60/120) and `LAYOUT` in `web/index.html` (keep both in step). Brightness capped at 64/255.

- Turning: amber blink (1.5 Hz) on that side plus its front and back corners.
- Reversing: red blink on the back.
- Front centre never blinks. Freewheel: slow orange breathing.

## Verification

`pio test -e native` exercises the real frame writer with a fake clock and UART, alongside the protocol and other controller tests. The shared-page test (`node --test test/web/control.cjs`) uses Playwright and Chromium. The motor fault test (`python3 tools/test_motor_faults.py path/to/hover.elf`) uses Unicorn and pyelftools with a symbol-bearing candidate ELF from the firmware Makefile. The [optional bench procedure](../docs/milestone-3/wheel-limits-and-timeout.md#what-to-record-on-the-raised-wheel-rig) covers the four physical faults. Software delivery proceeds independently.
