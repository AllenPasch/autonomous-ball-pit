# Milestone 5 — Sonar assistance for manual driving

**Author** Ball pit build team · **Status** Draft · **Date** 8 December 2026

## Overview

A person still drives the pit. Two HC-SR04 sonars report obstacles to Nav2’s Collision Monitor. The Raspberry Pi uses the result to pass, limit or stop a manual command from the ESP32. Only the Pi sends drive commands to the wheel board. This works locally without a map. [Existing control path](../concepts_brief.md#build-milestones) · [Nav2 Collision Monitor](https://api.nav2.org/nav2-jazzy/html/md_nav2_collision_monitor_README.html)

| What the driver encounters while holding Forward | What the pit should do |
|---|---|
| Both sonars give usable readings and there is enough clearance ahead to stop from full speed | Allow the requested speed up to **2.5 km/h**. |
| An obstacle is getting closer, with room to continue | Nav2’s `approach` progressively reduces the forward speed target based on predicted time to contact. The same press stays active. A fresh press can start a slow approach from rest. The target never exceeds the driver’s request. |
| Either sonar detects an obstacle inside the fixed inner `stop` zone | The stop takes priority, even if the obstacle first appears inside this zone. The Pi immediately sends the wheel board’s hard-stop UART command and cancels the held press. Driving again requires clearance and a fresh press after release. |
| A required sonar has no usable echo, a reading goes stale, or Nav2’s decision is missing | Inhibit assisted movement. A held button cannot restart the pit when readings return. |

Letting go of Forward during an otherwise permitted approach requests normal braking. A fresh reading by itself never starts the pit. The physical stop buttons and the motor board’s independent serial timeout still work. [Motor UART commands](../../milestone-3/wheel-limits-and-timeout.md#motor-uart-commands) · [Stopping rules](../../safety-plan/stopping-and-tests.md)

## The problem

A person a few metres ahead can leave room to creep closer. Waiting until they are at the step leaves too little room to brake. At 2.5 km/h the pit travels about 7 cm per 100 ms of delay. The milestone 3 firmware model adds 0.67 m of commanded travel **after** hard braking starts. The loaded chassis may travel farther. Size the inner zone from the foremost padding, step or guard, allowing for sensing and command delay, travel during braking and the gap to leave in front of a person. The vehicle’s lookahead time and inner zone dimensions are still open. [Wheel braking model](../../milestone-3/wheel-limits-and-timeout.md#overview)

Two front-facing sonars are the proposed first placement. Their beams cover only part of the space around the deck. A person between beams can be missed, and an open hall can produce no echo even when the path is clear. Treat that silence as unknown. A pivot also swings the rear corner on the opposite side. Withhold an assisted movement whose swept area the installed sensors cannot cover, including reverse and either pivot with a front-only pair. The attending supervisor still watches the vehicle.

## Goals

- Use the **real Nav2 Collision Monitor** on the laptop, in Linux ARM64 Docker with the same Ubuntu 24.04 and ROS 2 Jazzy user space targeted for the Raspberry Pi 5 (4 GB). Exercise both sonar inputs, driver commands and wheel-board replies without physical hardware. Keep simulated devices and their launch tools out of the Pi production image. [ROS 2 on Raspberry Pi](https://github.com/ros2/ros2_documentation/blob/jazzy/source/How-To-Guides/Installing-on-Raspberry-Pi.rst)
- Exercise full speed, a slow start from rest and progressively lower targets as an obstacle gets closer during one hold. In the complete system, check that a close detection on either sonar sends the hard-stop frame to the simulated wheel board and that a normal release sends neutral. A sensor fault or inner stop cancels the press through recovery. Give the driver the reason for a refusal and make it available beside their entry when the supervisor list is fitted.
- Use the two HC-SR04s already on hand with an Arduino or ESP32 that can also connect to the laptop. Give each sensor a separate identity and mounting position. Adding the remaining sensors should reuse the same reader and Nav2 input format. The existing modules’ Echo voltage is unknown. A 3.3 V input needs protection from a 5 V Echo. [HC-SR04 wiring](https://learn.adafruit.com/ultrasonic-sonar-distance-sensors/pinouts)

**Laptop result, 8 December.** Nav2 Collision Monitor 1.3.14 ran in an offline ARM64 Ubuntu 24.04 container limited to 4 GB. The simulation used a two-second lookahead and a stop zone extending 0.75 m beyond the front edge. At full Forward, simulated echoes at 1.20, 1.00 and 0.85 m produced successively lower speed targets of 2.13, 1.78 and 1.50 km/h. A 0.50 m echo on either sonar produced zero speed and the explicit `STOP` action. Releasing Forward outside the zone produced zero with no stop action. A missing, stale or out-of-range reading also inhibited motion. Once clear, Nav2 accepted the still-held request again, so the Pi must enforce the fresh-press rule. This test observed Nav2’s outputs. The Pi-to-wheel command is a separate integration check.

## Non-goals

Milestone 7 adds the remaining sonars, the C1 lidar, their mounting and wiring, and the entrance hold. Milestone 11 adds autonomous navigation. Milestone 5 sets no venue stopping distance from simulation alone. All team-run hardware checks are optional. [Project milestones](../concepts_brief.md#build-milestones)
