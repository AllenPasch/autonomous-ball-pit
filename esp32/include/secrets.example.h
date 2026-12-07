// Copy to secrets.h (git-ignored) and change all three.
#pragma once

#define AP_PASSWORD "change-me-wifi"   // Wi-Fi hotspot, at least 8 characters
#define OTA_PASSWORD "change-me-ota"   // firmware updates; also export BALLPIT_OTA_PASSWORD for `pio run -e ota`
#define BLE_PASSKEY 123456             // 6-digit PIN for Bluetooth pairing in the app (no leading zero)
