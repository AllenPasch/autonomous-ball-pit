# Milestone 5 — Sonar assistance for manual driving

**Author** Ball pit build team · **Status** Draft · **Date** 8 December 2026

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

**Laptop result, 8 December.** Nav2 Collision Monitor 1.3.14 ran in an offline ARM64 Ubuntu 24.04 container limited to 4 GB. The simulation used a two-second lookahead and a stop zone extending 0.75 m beyond the front edge. At full Forward, simulated echoes at 1.20, 1.00 and 0.85 m produced successively lower speed targets of 2.13, 1.78 and 1.50 km/h. A 0.50 m echo on either sonar produced zero speed and the explicit `STOP` action. Releasing Forward outside the zone produced zero with no stop action. A missing, stale or out-of-range reading also inhibited motion. Once clear, Nav2 accepted the still-held request again, so the Pi must enforce the fresh-press rule. This test observed Nav2’s outputs. The automated test of the Pi-to-wheel command with a simulated wheel board is still pending.

With just two healthy front sonar inputs, the same monitor passed Forward, both pivots and a reverse request. When one sonar stopped reporting during a pivot, the monitor commanded zero rotation and zero forward speed.

## Non-goals

Milestone 7 requires mounting and wiring the remaining sonars and C1 lidar so they cover the whole area the pit sweeps until it stops, for every enabled movement. If a fault or broken data link removes coverage, withhold any movement that depends on it. Milestone 7 also adds the entrance hold. Milestone 11 adds autonomous navigation. Milestone 5 sets no venue stopping distance from simulation alone. Hardware trials in later milestones are optional. [Sensor placement and fault behaviour](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see)
