# Milestone 5 — Sonar assistance for manual driving

**Author** Ball pit build team · **Status** Goals approved, technical plan in review · **Date** 8 December 2026

## Overview

A person still drives the pit. Two HC-SR04 sonars report obstacles to Nav2’s Collision Monitor. The Raspberry Pi uses the result to pass, limit or stop a manual command from the ESP32. Only the Pi sends drive commands to the wheel board. This works locally without a map. [Existing control path](../codex-initial-plan/concepts_brief.md#build-milestones) · [Nav2 Collision Monitor](https://api.nav2.org/nav2-jazzy/html/md_nav2_collision_monitor_README.html)

| What the driver encounters while holding Forward | What the pit should do |
|---|---|
| Both front sonars give usable readings and Nav2 sees no obstacle close enough to limit Forward | Allow the requested speed up to **2.5 km/h**, including when part of the path lies outside the beams. |
| An obstacle is getting closer, with room to continue | Nav2’s `approach` progressively reduces the forward speed target based on predicted time to contact. The same press stays active. A fresh press can start a slow approach from rest. The target never exceeds the driver’s request. |
| Either sonar detects an obstacle inside the fixed inner `stop` zone | The stop takes priority, even if the obstacle first appears inside this zone. The Pi immediately sends the wheel board’s hard-stop UART command and cancels the held press. Driving again requires clearance and a fresh press after release. |
| A required sonar has no usable echo, a reading goes stale, or Nav2’s decision is missing | Inhibit assisted movement. A held button cannot restart the pit when readings return. |

Letting go of Forward during an otherwise permitted approach requests normal braking. A fresh reading by itself never starts the pit. The physical stop buttons and the motor board’s independent serial timeout still work. [Motor UART commands](../milestone-3/wheel-limits-and-timeout.md#motor-uart-commands) · [Stopping rules](../safety-plan/stopping-and-tests.md)

## The problem

A person a few metres ahead can leave room to creep closer. Waiting until they are at the step leaves too little room to brake. At 2.5 km/h the pit travels about 7 cm per 100 ms of delay. The milestone 3 firmware model adds 0.67 m of commanded travel **after** hard braking starts. The loaded chassis may travel farther. Size the inner zone from the foremost padding, step or guard, allowing for sensing and command delay, travel during braking and the gap to leave in front of a person. The vehicle’s lookahead time and inner zone dimensions are still open. [Wheel braking model](../milestone-3/wheel-limits-and-timeout.md#overview)

Milestone 5 allows supervised manual driving through the two front sonars’ blind spots. For example, a left pivot swings the rear corner right, outside both beams. The Pi may pass that turn when the inputs are healthy and no known obstacle blocks it. The same rule covers Forward, either pivot and reverse wherever reverse is already enabled. The attending supervisor watches the areas the sonars miss. If either required sonar stops providing usable readings or Nav2 drops out, the Pi inhibits assisted driving.

## Goals

**Milestone 5 software verification is automated in Docker.** Implementation and delivery proceed independently of team-run tests and hardware measurements.

- **Test environment.** Run the real Nav2 Collision Monitor in ARM64 Docker on the laptop with the Ubuntu 24.04 and ROS 2 Jazzy user space targeted for the Raspberry Pi 5 (4 GB). Simulate both sonars, driver commands and wheel-board replies. Keep simulated devices and their launch tools out of the Pi production image. [ROS 2 on Raspberry Pi](https://github.com/ros2/ros2_documentation/blob/jazzy/source/How-To-Guides/Installing-on-Raspberry-Pi.rst)
- **Automated driving and braking tests.** In Docker, exercise full speed, a slow start from rest and progressively lower targets as an obstacle gets closer during one hold. At the simulated wheel board, check that a close detection on either sonar sends the hard-stop frame and a normal release sends neutral. Check that clearing an inner stop requires a fresh press. Verify that the driver receives the reason for a refusal and that it is available beside their entry when the supervisor list is fitted.
- **Automated blind-spot and sensor-loss tests.** Configure only the two simulated front sonars. With both healthy and no known obstacle, pass both pivots and an otherwise-enabled reverse. Have the simulator stop one sonar’s messages during a pivot. Check that the held command is cancelled and stays cancelled when messages resume.
- **Sensor reader.** Support the two HC-SR04s on an Arduino or ESP32 that can connect to the laptop. Give each sensor its own identity and mounting position. Additional sensors use the same reader and Nav2 input format. The modules’ Echo voltage is unknown. Choose an input interface that accepts both 3.3 V and 5 V Echo signals and keeps the controller pin within its voltage rating. [HC-SR04 wiring](https://learn.adafruit.com/ultrasonic-sonar-distance-sensors/pinouts)

**Laptop result, 8 December.** Nav2 Collision Monitor 1.3.14 ran in an offline ARM64 Ubuntu 24.04 container limited to 4 GB. The simulation used a two-second lookahead and a stop zone extending 0.75 m beyond the front edge. At full Forward, simulated echoes at 1.20, 1.00 and 0.85 m produced successively lower speed targets of 2.13, 1.78 and 1.50 km/h. A 0.50 m echo on either sonar produced zero speed and the explicit `STOP` action. Releasing Forward outside the zone produced zero with no stop action. A missing, stale or out-of-range reading also inhibited motion. Once clear, Nav2 accepted the still-held request again, so the Pi must enforce the fresh-press rule. The [technical plan experiment](#automated-verification) follows that decision to a simulated motor UART.

With just two healthy front sonar inputs, the same monitor passed Forward, both pivots and a reverse request. When one sonar stopped reporting during a pivot, the monitor commanded zero rotation and zero forward speed.

## Non-goals

Milestone 7 requires mounting and wiring the remaining sonars and C1 lidar so they cover the whole area the pit sweeps until it stops, for every enabled movement. If a fault or broken data link removes coverage, withhold any movement that depends on it. Milestone 7 also adds the entrance hold. Milestone 11 adds autonomous navigation. Milestone 5 sets no venue stopping distance from simulation alone. Hardware trials in later milestones are optional. [Sensor placement and fault behaviour](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see)

## Technical plan

```mermaid
flowchart LR
    phone["Driver's phone"] <-->|Wi-Fi or paired BLE| esp[ESP32]
    esp <-->|USB serial| gate
    sonar[Two front sonars] --- reader[Arduino or ESP32]
    reader <-->|USB serial| ranges
    subgraph pi[Raspberry Pi 5]
        ranges[Sonar readings] -->|Left and right ranges| nav[Nav2 Collision Monitor]
        gate[Manual control] -->|Requested motion| nav
        nav -->|Checked motion| gate
    end
    gate -->|Drive or brake over UART| motor[Wheel board]
    motor -->|Wheel feedback| gate
```

Only the Pi is wired to the motor UART in this build. It runs one control process and the stock Nav2 Collision Monitor. The ESP32 keeps the phone connection. Switching to the earlier direct-drive build requires different wiring.

### From the driver's hand to Nav2

The ESP32 relays driver samples, release, Stop and driver changes. The Pi issues each control ticket and expires it **250 ms later**, including time on both links. Several samples may share a ticket if their sequence numbers advance. Wheel feedback must also be less than **250 ms** old. Replayed samples and keepalives cannot renew either deadline. Any connected viewer can still press Stop without a driving ticket. [Phone protocol](../../esp32/README.md#protocol) · [Existing drive gate](../../esp32/lib/ballpit/src/drive_gate.h)

The proposed assisted layout uses the stick for straight travel and the existing buttons for pivots. Stop works during any hold. The Pi rejects mixed inputs and applies the slider once. Full demand is **2.5 km/h forward**, **0.5 km/h reverse** where enabled, or **3.8°/s** about the axle. The Pi sends a `TwistStamped` on `/manual/request`. A reply on `/manual/checked` must match the request timestamp and current press, preserve the axis and direction, and stay within the requested speed. Release, Stop, an input fault, a driver change or a restart invalidates pending checks. [Shared control page](../../esp32/web/index.html)

### Two sonar readings and the area they protect

The Pi polls one HC-SR04 at a time. The reader returns the sensor ID, poll number and echo duration or timeout. It spaces triggers **65 ms** apart, revisiting each sonar about every **130 ms**. Its inputs must recognise a 3.3 V high and tolerate a 5 V Echo. The Pi dates each reading from poll start, discards late or duplicate replies and publishes one `sensor_msgs/msg/Range` topic per sensor with metres, beam width, valid range and mounting frame. A missing, non-finite or out-of-range echo makes that sensor unavailable. Even an empty aisle can inhibit driving if it gives no echo. [HC-SR04 timing](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf#page=2) · [ROS Range message](https://github.com/ros2/common_interfaces/blob/jazzy/sensor_msgs/msg/Range.msg)

Place one forward-facing sonar on each side of the step, looking past the padding. Use the **drive axle midpoint** as the origin for their fixed poses and the outline of the 1 × 2 m deck, step and guards. This gives Nav2 the correct pivot point. Both ranges feed Collision Monitor directly in local coordinates. Its `approach` polygon follows the padded outline. A fixed inner `stop` polygon across the front and projecting corners takes priority on **one detection from either sonar** (`min_points: 1`). A pivot through a blind spot is permitted with two healthy sonars. Losing either reading inhibits every assisted direction. [Platform geometry](../codex-initial-plan/platform-and-wheels.md#rear-axle-position) · [Nav2 range source](https://github.com/ros-navigation/navigation2/blob/1.3.14/nav2_collision_monitor/src/range.cpp)

At full speed the pit travels **9 cm** between looks from one sonar. Add **67 cm** of modelled hard braking and the total already exceeds the experiment's 75 cm zone. Size the vehicle zone from the outermost moving edge, allowing for software delay, grip and pedestrian clearance. Motor-link loss adds watchdog delay. Keep the two-second lookahead and 0.75 m zone in the test configuration.

### What the Pi sends to the wheels

| What the Pi observes | Motor output |
|---|---|
| Current, permitted motion | Send the checked target, rounding toward zero. At full command, forward is +1000, reverse −500, left pivot −1000 steer and right pivot +1000 steer. Positive ROS yaw means left. |
| Driver releases or taps ordinary Stop with a clear path and live links | Send ordinary neutral, header `0xABCD`. Keep checking the sensors while the pit slows. |
| Nav2 reduces a live movement request to zero, or reports an inner stop while the pit is already slowing | Send hard brake, header `0xABCE` with both axes zero. Cancel the press. A release arriving during hard braking cannot downgrade it. |
| A required sensor fails, Nav2 becomes inactive, or a motion check expires | Cancel the press. With live driver input and wheel feedback, send hard brake. At startup, withhold drive until all inputs are ready. |
| Driver input or wheel feedback expires, the Pi restarts, or Freewheel takes effect | Stop sending motor frames, including zeros. The powered board starts or continues hard braking locally about **0.8 s after the last valid frame**. Both physical buttons cut traction independently. |

Nav2's separate state topic reports **changes**. It can remain silent throughout a clear run or a sustained stop. A stop event can escalate braking immediately. After a veto, require clearance, healthy inputs, an actual release, neutral on the wire and a fresh press that passes its own check. A centred stick still held down counts as held. Show the reason, such as “Right sonar unavailable”, on the driver's phone and attach it to their session for the milestone 8 supervisor list. [Nav2 state publication](https://github.com/ros-navigation/navigation2/blob/1.3.14/nav2_collision_monitor/src/collision_monitor_node.cpp#L444-L481)

Start with **100 ms** from Nav2 request and **350 ms** from sonar poll as Docker deadlines. Recheck them on the Pi's monotonic clock before every motor write. Send one eight-byte frame at a time at 115200 baud, at least 20 ms apart. Discard buffered data of unknown age after a reset or scheduling gap. Freewheel confirmation and wireless updates require fresh wheel feedback relayed to the ESP32. Pass speed reductions directly to the wheel firmware, which enforces acceleration and both braking profiles. [Motor UART and feedback](../milestone-3/wheel-limits-and-timeout.md#motor-uart-commands)

### Automated verification

Put the Pi process, Nav2 configuration and launch in `pi/`, and the configurable reader in `sonar/`. Adapt the ESP32 and shared control page. Reuse the ticket checks and wheel frame codec. Both Docker images use ARM64 Ubuntu 24.04 and ROS 2 Jazzy. Only the test image adds simulated devices, connected to the production serial interfaces through virtual ports. [ESP32 control code](../../esp32/src/main.cpp) · [Wheel frame codec](../../esp32/lib/ballpit/src/hover_protocol.h)

**Design experiment, 8 December.** Nav2 1.3.14 preserved each request timestamp in the 4 GB container. Using the existing codec and a temporary bridge, the simulated wheel board received a **2.50 km/h** target on a clear path, **1.775 km/h** with a 1 m echo, ordinary neutral on release, and hard braking for a 0.50 m echo. An obstacle appearing after release also escalated braking.

Use a simulated clock and echo pulses to check the reader's trigger spacing, range conversion and timeout. The production integration suite will cover both sonars, pivots, permitted reverse, delayed decisions, recovery after a veto, process restarts and refusal reasons. Freezing the simulated phone and interrupting wheel feedback must each silence the motor UART. An image check will confirm that simulated devices are absent from production. Physical beam coverage, on-vehicle timing and loaded stopping distance remain unmeasured.
