#!/usr/bin/env bash
# Host clients, embedded cross-builds and a CPU-only ARM firmware emulator.
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
wheel_dir=${WHEELS:-../hoverboard-firmware-hack-ball-pit}
export PYTHONDONTWRITEBYTECODE=1
mkdir -p "$work"/{sonar,esp32/include,firmware}
cp -R shared "$work/"
cp -R sonar/{platformio.ini,include,src,test} "$work/sonar/"
cp -R esp32/{platformio.ini,lib,src,tools,web,test} "$work/esp32/"
cp esp32/include/config.h "$work/esp32/include/"
cp esp32/include/secrets.example.h "$work/esp32/include/secrets.h"
pio test -d "$work/sonar" -e native
pio run -d "$work/sonar" -e sonar_s3
pio test -d "$work/esp32" -e native
pio run -d "$work/esp32" -e usb -e ota -e assisted_usb -e assisted_ota
"$work/esp32/test/host/run.sh"
python3 esp32/test/host/test_upload.py
node --test esp32/test/web/control.cjs
swiftc -typecheck app/BallPit/Sources/{WiFiLink,BLELink,BLESendQueue}.swift
for test in WiFiLink BLESendQueue; do
    swiftc "app/BallPit/Sources/$test.swift" "app/Tests/${test}Tests.swift" -o "$work/$test"
    "$work/$test"
done

cp -R "$wheel_dir"/{Drivers,Inc,Src,Makefile,STM32F103RCTx_FLASH.ld,startup_stm32f103xe.s,tests,tools} "$work/firmware/"
cp esp32/tools/test_motor_faults.py "$work/firmware/tests/"
docker build --platform linux/arm64 --build-arg "BASE=${TOOLS_BASE:-ubuntu:26.04}" \
    -t ballpit-wheel-tests - <pi/test/board.Dockerfile
docker run --platform linux/arm64 --network none --ipc=private --memory=4g --rm \
    -v "$work/firmware:/fw" -w /fw ballpit-wheel-tests bash -ec '
      make test-wheel-limits
      make test-ball-pit-settings
      python3 tests/test_motor_faults.py build/settings-tests/BALL_PIT_USART/hover.elf'
