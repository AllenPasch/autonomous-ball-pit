#!/usr/bin/env bash
set -euo pipefail
cd /work
export PYTHONUNBUFFERED=1
config=/opt/assist/share/ball_pit_assist/config
(cd "$config" && sha256sum -c stops.sha256)
/tmp/generate | cmp - "$config/stops.txt"
/tmp/test_manual "$config/stops.txt"
python3 pi/test/timing.py
echo 'Historical control (5869036)'
python3 pi/test/wall_replay.py /tmp/wall_wheels.so
for scene in age clock startup feeds echoes hazards closing rear turn; do
    SCENE=$scene VEHICLE=/work/pi/test/wall_fixture.yaml launch_test pi/test/test_system.py
done
for vehicle in /work/pi/test/wall_fixture.yaml "$config/vehicle.yaml"; do
    echo "ROS and motor UART through $vehicle"
    swap=0
    if [[ $vehicle == "$config/vehicle.yaml" ]]; then swap=1; fi
    SWAP=$swap VEHICLE=$vehicle launch_test pi/test/test_system.py
done
