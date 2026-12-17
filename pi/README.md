# Sonar-assisted manual driving

The driver selects a direction. One **Nav2 1.5.3 Collision Monitor** sets a speed. The Pi separately checks each raw echo against stopping room before sending a command to the wheels. The wheels calculate the 5 ms trajectory locally.

```text
phone ─ Wi-Fi or BLE ─ drive ESP32 ─ USB ─┐
                                           Pi 5 ─ 3.3 V UART ─ wheel board
two front sonars ───── ESP32-S3 ─── USB ─┘
```

**Software prototype.** Front beams leave blind spots, including the rear. The [vehicle profile](config/vehicle.yaml) assumes stationary obstacles, 245 ms response time, ideal wheel tracking and no extra margin. The reference build and [wall fixture](test/wall_fixture.yaml) initially use identical dimensions. These are assumptions. No physical braking distance, human tolerance, loaded traction or sonar coverage has been established. A sudden obstacle at 50 cm still resulted in contact in the simulation.

[Design](../docs/milestone-5/sonar-assisted-manual-driving.md) · [Brake selection](../docs/milestone-5/stopping-lookup.md) · [Test results](#simulation-results)

## Build and run the automated suite

Run from the root of `autonomous-ball-pit` with the paired `hoverboard-firmware-hack-ball-pit` checkout alongside it. `WHEELS` overrides the sibling path. The historical comparison reads wheel revision `5869036`. The paired build uses the current sources, including uncommitted changes.

```sh
./pi/test/run.sh
```

The host checks use PlatformIO, Python 3, Swift on macOS, Node with Playwright and Chrome or Chromium. `CHROME_BIN` can select the browser. The embedded builds use example secrets in temporary directories. The script does no uploads.

Docker with BuildKit builds Linux ARM64 images. Package installation needs network access or cached dependencies. `ROS_IMAGE` can select a prepared ROS 2 Lyrical base and `TOOLS_BASE` the ARM compiler test base. The build checks Ubuntu 26.04, ARM64 and the Nav2 version. It compiles the paired wheel limiter to generate stopping samples, then installs one Pi program into both images.

- `ballpit-assist-test` runs the [ROS simulations](test/test_system.py) with three virtual serial ports and the real wheel target calculation. The separate ARM tests exercise the firmware binary. The historical replay uses the previous limiter.
- `ballpit-assist-runtime` contains the installed program, launch file, vehicle profile and checksummed stopping samples. The test tools, fake hardware and wheel simulator stay outside this installation.

To repeat just the Pi checks after a build, use `docker run --rm --platform linux/arm64 --memory=4g --network none --ipc=private ballpit-assist-test`.

## Assisted installation

| Container path | Host connection at 115200 baud, 8N1 |
|---|---|
| `/dev/relay` | `RELAY_PORT` · [ESP32 with assisted USB firmware](../esp32/README.md#assisted-build-and-updates) |
| `/dev/sonar` | `SONAR_PORT` · [ESP32-S3 wiring, firmware and upload](../sonar/README.md) |
| `/dev/motor` | `MOTOR_PORT` · wheel board on its own serial interface |

Use separate stable Linux device paths for both USB devices such as `/dev/serial/by-id/…` or `/dev/serial/by-path/…`. A handshake identifies each USB role. Only the Pi owns the motor UART. With the serial console disabled and hardware UART enabled, the [Pi 5 primary UART](https://www.raspberrypi.com/documentation/computers/configuration.html#configure-uarts) is on the debug header (UART10, typically `/dev/ttyAMA10`). Cross 3.3 V TX to RX in both directions. Share ground. Isolate the harness's **15 V conductor** from the Pi.

The paired [wheel build](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit) is `BALL_PIT_USART` with the receive-idle fix, local trajectory and [protocol v1](../docs/milestone-5/braking.md#motor-uart). It uses the wheel repository's guarded PlatformIO or Make uploader. The default 1,000 mm track reports profile 1. The 600 mm test image reports 2. A matching identifier establishes compatibility only. The installed revision remains unknown. Regenerate samples for any change of model, track or strength encoding.

The runtime starts **`ros2 launch ball_pit_assist assist.launch.py`** headlessly. Its isolated ROS graph needs no external network. The ESP32 hosts the phone connection separately. The following launch form requires all three device paths. It can control real motors.

```sh
docker run --rm --platform linux/arm64 --memory=4g --network none --ipc=private \
  --device="${RELAY_PORT:?}:/dev/relay" \
  --device="${SONAR_PORT:?}:/dev/sonar" \
  --device="${MOTOR_PORT:?}:/dev/motor" ballpit-assist-runtime
```

**Rollback to direct drive.** With traction powered down, stop the Pi service and disconnect its motor data lines. The [direct installation](../esp32/README.md#direct-wiring) uses the drive ESP32's `usb` or `ota` image and its own motor UART. The paired wheel board still accepts ordinary direct commands. Direct drive has no Pi obstacle assistance. There is no automatic switch between installations.

## Simulation results

Wall distance is measured from the outside of the padded step. Each test holds the reading fixed while the driver requests full Forward. The actual Nav2 reply must be within 0.0005 km/h of the design. The test also reads the motor command after the independent check.

The last column comes from a **separate moving run** on 17 December 2026. It shows the wheel controller's target when crossing each mark from a steady full-speed start 3.50 m away. Timing and integer feedback rounding affect these values.

| Gap | Fixed Nav2 target | Motor speed word | Wheel target during travel |
|---:|---:|---:|---:|
| 2.00 m | 2.500 km/h | 1000 | 2.490 km/h |
| 1.00 m | 1.775 km/h | 710 | 2.208 km/h |
| 0.50 m | 0.875 km/h | 350 | 1.065 km/h |
| 0.10 m | 0.175 km/h | 70 | 0.174 km/h |

All four cases passed with the left sensor alone, the right alone and both together. The other sensor reported fresh `NO_ECHO` in single-sensor cases. During continuous travel the wheel targets lag a decreasing request. At 100% and the 40% startup setting the simulated pit still moved at 10 cm and finished on ordinary neutral about 8 cm from the wall without a second press.

A separate run with 0.2 m/s assumed closing speed vetoed the 10 cm start despite the same Nav2 target. Sudden full-speed obstacles led to emergency braking. An 80 cm gap left some clearance in the nominal replay. A 50 cm gap was insufficient. The virtual serial ports, synthetic pulses and ideal wheel tracking cannot establish timing or stopping room on the vehicle.

The paired firmware began from `5869036` with the receive-idle fix and current working-tree changes. From steady 52 RPM, integrated targets after the first command travelled **89.4 cm on B90** and **67.6 cm at maximum**. In the [timing stress test](test/timing.py), a sustained 10 ms wheel service interval doubled those distances. These numbers exclude time before the command arrives.

The [extra failure cases](test/test_system.py) include a lone leg crossing on either side, loss of one raw or filtered ROS feed, a clock reset, swapped USB roles, incompatible wheel reports, an obstacle during normal braking and an attempted update while moving. A rear-facing simulated sensor checks reverse approach separately. The installed configuration has two front sensors.
