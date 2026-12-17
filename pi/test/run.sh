#!/usr/bin/env bash
# Build the installed Pi node once for both images. Keep donor data, Git
# directories, credentials and historical sources out of the runtime image.
set -euo pipefail
cd "$(dirname "$0")/../.."
pi/test/devices.sh
wheel_dir=${WHEELS:-../hoverboard-firmware-hack-ball-pit}
context=$(mktemp -d)
trap 'rm -rf "$context"' EXIT
base=586903671b6437bfbdc04ef82a0d93ec5ee3509b
git -C "$wheel_dir" log -1 --format='Wheel base %H'
git -C "$wheel_dir" status --short -- Inc Src tests
mkdir -p "$context"/{Inc,Src,tests,legacy}
cp "$wheel_dir"/Inc/ball_pit*.h "$context/Inc/"
cp "$wheel_dir"/Src/ball_pit_wheel_limits.c "$context/Src/"
cp "$wheel_dir"/tests/stopping_samples.c "$context/tests/"
for file in Inc/ball_pit_wheel_limits.h Src/ball_pit_wheel_limits.c; do
    git -C "$wheel_dir" show "$base:$file" > "$context/legacy/${file##*/}"
done
build=(--platform linux/arm64 --build-context "wheels=$context" -f pi/Dockerfile)
if [[ -n "${ROS_IMAGE:-}" ]]; then build+=(--build-arg "ROS_IMAGE=$ROS_IMAGE"); fi
for target in runtime test; do
    docker build "${build[@]}" --target "$target" -t "ballpit-assist-$target" .
done
run=(--platform linux/arm64 --rm --memory=4g --network none --ipc=private)
docker run "${run[@]}" ballpit-assist-runtime bash -ec '
  ros2 pkg prefix ball_pit_assist
  cd /opt/assist/share/ball_pit_assist/config
  sha256sum -c stops.sha256
  test ! -e /work/pi/test && test ! -e /tmp/paired.so && test ! -e /wheel'
docker run "${run[@]}" ballpit-assist-test
