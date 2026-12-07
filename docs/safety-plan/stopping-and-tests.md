# What stops the pit

[Back to the illustrated overview and milestones](README.md)

| What happens | Vehicle response | What permits motion again |
|---|---|---|
| Anyone presses the front or rear physical stop | Cut power from the battery to the drive. The chassis can coast. | Reset each pressed button locally. Reset alone cannot start motion. Recheck all permissions. |
| Operator input freezes, Wi-Fi drops, or the motor-board keepalive expires | End the drive command. From milestone 3 the wheel firmware itself enforces expiry, speed and ramp limits. | A fresh authorised command through the live path. Repeating the last held input cannot renew it. |
| Last supervisor drops out during phone or autonomous driving | Stop on the short onboard supervisor timeout. The driver also has a separate timeout. | A healthy supervisor round trip and all other permissions. An old manual press cannot restart. |
| Assisted movement is blocked, or required sensor data goes stale | Refuse or cancel movement. Check ahead for Forward and the **whole swept body** for each turn. Losing a required input inhibits assisted driving. | For manual driving, the driver releases and presses again once clear. For a blocked autonomous route, retain the queue and replan when a safe path returns. |
| Someone uses the front entrance | With the entrance sensor fitted, stop and hold while anyone occupies it. A sensor fault inhibits movement. | Proposed timing is **10 continuous clear seconds at rest**. Re-entry restarts the count. The other brakes still apply. |

The motor board sees its serial sender. A sender that keeps repeating the last valid frame can look alive after its operator has gone. Each link must expire stale upstream permission. In milestone 3, freeze the laptop input while the ESP32 keeps transmitting. Repeat with the Pi in the path in milestone 5. The safe timeout and acceleration settings depend on **measured travel to rest**. [Candidate firmware timeout](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h) · [Valid-frame handling](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1294)

## Where the sensors need to see

![Top-down sketch with the front step at the top. An entrance zone covers the full width of the step. The trial lidar shelf is beside the opening. During a left pivot the front moves left and the rear moves right. Red buttons are accessible at both ends.](figures/sensing-zones.svg)

| Reserve space in milestone 6 | Check the installed sensors in milestone 7 |
|---|---|
| Keep both approaches to the front step visible across its full width. Reserve mounts at both edges and protected cable routes. | A shoe entering, leaving or staying still triggers the hold. A loose ball alone should pass. A ball beside a foot must still trigger the hold. |
| Reserve a rigid, adjustable lidar shelf beside the opening, outside the net and inside the bumper. Keep padding and people clear of its scan plane where possible. | If lidar is fitted, move a soft leg target around the pit. Check below the scan plane, behind the net posts and at the far rear corner. |
| Leave mounting space low on the projecting corners and flanks, with clear views past the guards. Keep both red buttons reachable and the entrance clear. | If sonar is fitted, trial the front pair and step-edge pair. Check missed echoes and cross-talk. Repeat both pivot directions with all sensors running. |

Milestone 6 reserves mounting space and cable routes even if milestone 5 is skipped. In **milestone 7**, mount the remaining sensors, including the front entrance sensor, and route their power and signal wiring clear of the step and moving wheels. Confirm readings from each installed position, then test the automatic entrance hold. Until the hold is verified, keep drive disabled for loading and unloading in trials.

Nav2’s Collision Monitor can use either sonar ranges or laser scans to veto commands independently of a route planner. It is a software check. Actual coverage depends on the mounted sensors. [Nav2 Collision Monitor](https://api.nav2.org/nav2-jazzy/html/md_nav2_collision_monitor_README.html)

## Personal brakes and boarding

![Guest Stop replaces the map with a round green Release Brake button. On arrival the guest sees a boarding invitation, countdown and Release Brake. With 45 seconds left, the +1 minute control is visible.](figures/guest-brakes.svg)

- **Personal Stop** inhibits drive and clears only that user’s waypoint. Each person releases their own brake. Supervisors can release a guest’s brake. Each supervisor controls their own. Blocking a guest ends their command, clears their brake and waypoint, and disables all their web commands, including Stop. Anyone can still press a physical button.
- **Two continuous minutes offline** clear that user’s personal brake and waypoint, including a supervisor’s. An earlier reconnect preserves both. This grace period never extends permission to drive.
- **At a pickup**, reaching 5 m of any member’s pin completes the group at any heading. Once stopped, invite all its online guests together. Each gets two minutes and can add one minute with less than a minute left, capped at two minutes by the backend. Departure waits for every brake and the independent entrance hold.
- **On an autonomous trip**, an extra pickup may add up to 25% to the remaining distance per addition and must preserve the next 10 m of the accepted path exactly. An obstacle can still stop the trip anywhere along that path. If the route is blocked, notify users with waypoints and all connected supervisors.
- **Optional Bluetooth handheld** uses an authenticated, encrypted link to the Pi. Pre-enrol authorised supervisors or their devices before the event. Loss of the active remote ends its command even with another supervisor online. Reconnecting requires fresh input.

The **optional intention lights** show the first condition that applies.

| 🔴 Red | 🟡 Yellow | 🟢 Green | 🔵 Blue |
|---|---|---|---|
| Stop, entrance hold or fault | Only automatic boarding holds the pit | Permitted, with a driving objective | Permitted, idle |

## How we decide what is ready

![Stopping allowance includes sensor sampling, command delay and actual motion to rest, plus space for a person approaching and variation between tests.](figures/stopping-distance.svg)

| When | Demonstrate it on the vehicle |
|---|---|
| **Wheel bench · 2–3** | Identify the donor board, battery and saved settings. With wheels raised, prove direction, speed cap, ramp and stop on lost input after a power cycle. Unplug the serial link and separately freeze upstream input while the link stays live. |
| **Bare platform · 4** | Check attachments, caster loads and tipping with weight at the front step position and corners. Start empty. Progress to secured ballast representing two seated adults (140 kg) and three standing adults (210 kg). Measure Forward and both pivots on the intended surfaces. Press each physical button independently and measure the coast. Check that the parked chassis stays put as weight transfers during boarding. |
| **Body (6) and optional sensing (5, 7)** | Reweigh the finished vehicle and repeat stops and stability tests. At milestone 7, test coverage with the step, guards and net installed. Disconnect the entrance sensor and verify drive is inhibited. Re-enter the clear entrance at nine seconds. Compare a covered cord with a restrained obstruction. Stop pushing on sustained lack of chassis progress, even if a wheel spins. |
| **Interfaces and trips · 8–11 as fitted** | Try Stop during a held turn, hide the active phone, lose the last supervisor and disconnect the handheld. Verify the driver and supervisor see the same refusal. Check the Pi under navigation load. Block the next waypoint, steer around it if safe and verify the queue resumes from the actual position. |
| **Proposed venue routes** | Walk the same-level route with the finished footprint. Check turns, boarding space, escape-route clearance, crowd sightlines and link coverage in the event layout. The plan assumes organiser permission. |

**Before carrying riders**, measure the farthest any loaded edge travels from the earliest detectable hazard to rest. Add space for an approaching person and run-to-run variation. That total must fit in the space the team can reliably see or sense and keep clear. Include the rear corner during a pivot. A slow platform can still pin a foot against a wall. Repeat after changing the load, mounts, speed or sensing. The reported 700 kg rating applies to the original platform. The assembled vehicle still needs these measurements.
