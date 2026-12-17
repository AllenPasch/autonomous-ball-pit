#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=.pio/build/assisted_usb/guarded
# Test the installed parser and the actual authenticated OTA entry through
# Update.begin(). The host substitutes the client socket, flash and time.
{
  sed '/^#include/d' "$d/Parsing.cpp"
  sed -n '/^void ArduinoOTAClass::_runUpdate()/,/Update.setMD5/{ /Update.setMD5/!p; }' "$d/ArduinoOTA.cpp"
  echo '}'
  grep '^void otaGuardLinked' "$d/ArduinoOTA.cpp"
} > "$d/pinned.h"
c++ -std=c++17 -I"$d" -Isrc -Ilib/ballpit/src test/host/relay.cpp -o "$d/relay"
"$d/relay"
