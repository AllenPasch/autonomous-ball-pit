# Ball Pit Controller app (iOS, iPadOS, macOS)

Native SwiftUI shell around the same control UI the ESP32 serves ([`../esp32/web/index.html`](../esp32/web/index.html), bundled at build time). The app adds:

- **Wi-Fi or Bluetooth LE**: tap the connection pill to switch. Wi-Fi needs the phone on the `ballpit` network; Bluetooth asks once for the pit's 6-digit PIN (`BLE_PASSKEY` in `esp32/include/secrets.h`).
- Full screen, haptics on STOP and controls.

App Store Connect: **"Ball Pit Controller"** (the name "Ball Pit" is taken), bundle ID `org.openmates.ballpit`, SKU `ballpit`, team Z9B2YFKN2X. iOS and macOS share the bundle ID.

## Driving with assistance

The [ESP32 profile](../esp32/README.md) selects direct or assisted driving. The matching page uses a short-lived ticket from the ESP32 in direct mode and from the Pi in assisted mode. Stop works independently of the ticket, including for a viewer.

In assisted mode, choose one direction per press. The page shows the Pi's refusal reason and disables affected directions. Lift and press again after a stop. **Stop requested** means the command is pending. **Drive inhibited** means the Pi cancelled the request. The wheels may still be slowing. **Vehicle status unknown** means the page cannot confirm the result. Freewheel stays **requested** until a fresh reply confirms release.

The shell disconnects when inactive. Bluetooth sends one acknowledged write at a time and preserves a release ahead of a new hold. A failed write discards pending movement. Wi-Fi reconnects on send or receive failures. A new connection needs a new gesture.

## Layout

| Path | What |
|---|---|
| `project.yml` | XcodeGen spec: `BallPit` (iOS/iPadOS) and `BallPit_macOS` share all sources |
| `BallPit/Sources/LinkController.swift` | picks Wi-Fi or BLE, forwards status to the page |
| `BallPit/Sources/WiFiLink.swift` | WebSocket to `ws://192.168.4.1:81`, reconnects every second |
| `BallPit/Sources/BLELink.swift` | CoreBluetooth central for the ESP32 GATT service |
| `BallPit/Sources/ControlWebView.swift` | WKWebView + JS bridge (`window.webkit.messageHandlers.ballpit`, `window.ballpit.status/link`) |
| `scripts/testflight.sh` | archive, sign and upload both platforms |

## Build

```sh
cd app && xcodegen generate
xcodebuild -project BallPit.xcodeproj -scheme BallPit_macOS -destination 'platform=macOS' CODE_SIGNING_ALLOWED=NO build
```

## TestFlight (no Xcode UI)

```sh
ASC_KEY_ID=G3X57GB766 ASC_ISSUER_ID=69a6de93-5a1e-47e3-e053-5b8c7c11a4d1 \
ASC_KEY_PATH=~/.appstoreconnect/private_keys/AuthKey_G3X57GB766.p8 app/scripts/testflight.sh
```

The script unlocks the Mac's `openmates-build` keychain with `~/.config/openmates/apple-build-keychain-password` (same as OpenMates `scripts/apple_testflight_release.py`), because the Apple Distribution certificate lives only there. Build number = timestamp. Key `3HU4URB9L8` cannot use cloud signing; `G3X57GB766` works.

Uploaded so far: 202612071949 (speed buttons), 202612071954 (speed slider).
