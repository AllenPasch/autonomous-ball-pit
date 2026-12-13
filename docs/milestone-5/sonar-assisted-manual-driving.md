# Milestone 5 — Sonar assistance for manual driving

**Author** Ball pit build team · **Approved** 9 December 2026 · **Revised** 13 December 2026

## Overview

In Milestone 5 a person will drive, and the Raspberry Pi will check each request locally without a map. The drive ESP32 will relay phone input over USB. A separate ESP32-S3 will read two front HC-SR04 sonars on a second USB link. The Pi will use Nav2 1.5.3 Collision Monitor to pass, limit or stop a request. Only the Pi will send motor commands to the wheel board. [Control paths](../safety-plan/README.md#who-can-command-the-wheels) · [Nav2 Collision Monitor](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/)

| What the driver encounters while holding Forward | What the pit should do |
|---|---|
| Both sensors report a fresh `DISTANCE` or `NO_ECHO` and no obstacle limits Forward, with no pending stop | Allow the requested speed up to **2.5 km/h**, including when part of the path lies outside the beams. |
| An obstacle is getting closer, with room to continue | Nav2’s `approach` slows Forward when the obstacle enters the four-second prediction. At the 40% startup setting (1 km/h), the fixed inner zone can request hard braking before gradual slowing begins. |
| Either sonar detects an obstacle in the Forward stop zone | One raw hit requests hard braking and cancels the press. Show **Obstacle ahead · Forward blocked**. After stopping, the driver can choose a permitted turn with a new press. Forward needs two consecutive clear readings from each sonar that tripped, a release and a new press. |
| A sonar fails, the driver link breaks or a required Nav2 check fails | Cancel the press and request **normal braking**. Keep an existing hard stop. Recovery alone cannot restart the pit. |

**Brake normally when permission to drive ends. Brake hard only for an immediate hazard or an explicit hard-stop command.** The Pi keeps looking for obstacles while the pit slows. A new hazard takes priority over a normal stop. The motor board has an independent serial watchdog. Either physical button must cut traction power independently. [Brake selection](#what-the-pi-sends-to-the-wheels) · [Stopping rules](../safety-plan/stopping-and-tests.md)

## The problem

A person a few metres ahead can leave room to creep closer. At 2.5 km/h the pit travels about 7 cm per 100 ms of delay. Once braking starts, the wheel model adds about **0.87 m normally** or **0.67 m under hard braking**. The [stopping distance budget](#stopping-distance-budget) allows for the longer stop, including when a fault hides an obstacle. The provisional Forward zone reaches **2.40 m beyond the step**. Loaded stopping distances remain unverified.

Milestone 5 allows supervised manual driving through the two front sonars’ blind spots. Straight reverse is enabled by default up to **0.5 km/h**. The Pi checks Forward, Reverse and both pivots against known obstacles in their respective paths. Both required sonars and the ordinary driving permissions must be healthy. The attending supervisor watches the whole travel path, including inside the beams and behind the pit during reverse. A leg can cross between pings. A far echo can miss someone closer, and an empty aisle or a missed target can both give `NO_ECHO`. [Milestone 7 vehicle evidence](../safety-plan/stopping-and-tests.md#milestone-7-vehicle-evidence)

## Goals

**Milestone 5 will use automated software checks in Docker.** The dated [experiments](#automated-verification) inform the design. Team-run tests and hardware measurements are optional and never gate implementation or delivery.

- **Test environment.** Run Nav2 1.5.3 Collision Monitor in ARM64 Docker on the laptop. Use the same Ubuntu 26.04 and ROS 2 Lyrical environment as the Raspberry Pi 5 (4 GB) target. Simulate both sonars, driver commands and wheel-board replies. Keep simulated devices and their launch tools out of the Pi production image. [ROS 2 Lyrical platforms](https://discourse.openrobotics.org/t/ros-2-lyrical-luth-released/55021)
- **Automated driving and braking tests.** In Docker, exercise full speed in an empty aisle with two fresh `NO_ECHO` results, a slow start from rest, gradual slowing from full Forward and the direct stop at 1 km/h as a wall reaches the fixed inner zone. At the simulated wheel board, check that one close echo on either sonar sends the hard-stop frame even when its median is clear and a normal release sends neutral. Check that a fresh turn can pass while Forward stays blocked. Two clear readings from the affected sensor still require a fresh press for Forward. Verify that the driver receives the reason for a refusal and that it is available beside their entry when the supervisor list is fitted.
- **Automated blind-spot and sensor-loss tests.** Configure only the two simulated front sonars. With both healthy and no known obstacle, pass both pivots and the default reverse command through uncovered areas. Refuse reverse for a detected obstruction in its zone or when a required input expires. During a pivot, inject `FAULT` on one sensor and, separately, let its last `NO_ECHO` expire. Check that the held command is cancelled and stays cancelled when messages resume. On a clear path, keep driving through a valid delayed median. Freeze only its ROS feed while raw polls keep arriving and check for normal neutral at the wheel UART. Repeat with a pending close hit and check that hard braking still wins.
- **Sensor reader.** Write firmware for the purchased ESP32-S3 in its own `sonar/` project. Keep its build, tests and flashing independent of the drive controller in `esp32/`. Read the two HC-SR04s by sensor ID over USB serial, initially from the laptop and later from the Pi. Alternate triggers every 40 ms (normally 80 ms per sensor). Classify each poll as `DISTANCE`, `NO_ECHO` or `FAULT` within 45 ms of the trigger. Return the raw result alongside a separate rolling median for each sensor. Each Echo input must accept both 3.3 V and 5 V sensor outputs and present a 3.3 V signal to the S3. [HC-SR04 wiring](https://learn.adafruit.com/ultrasonic-sonar-distance-sensors/pinouts)
- **Adding sensors.** Reuse the same poll and reply format for additional sensor IDs. The 350 ms raw and 450 ms filtered timeouts assume two front sonars. Milestone 7 will recalculate both timeouts and the stopping allowance for each sensor’s final polling schedule. [Timing budget](#sonar-freshness)

## Non-goals

**Milestone 7 · Sensor installation.** Mount and wire the remaining sonars and C1 lidar to cover the full path of each enabled movement through stopping. Withhold movements that lose required coverage. Refine both turn zones, add the entrance hold and review rear protection, clearance and the installed wheel image. Hardware trials remain optional. Simulation alone cannot establish stopping distance at the venue. [Sensor placement and fault behaviour](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see)

**Returning to autonomous driving (milestone 11).** The fresh press applies only to manual driving. Once **10 seconds have elapsed since the last accepted manual movement**, the pit automatically resumes the next queued waypoint from its current position when there is a safe route and the usual driving permissions hold. Repeats from a cancelled press do not extend that timer. An obstacle encountered during autonomous driving starts no new ten-second wait. [Manual handover and driving permissions](../safety-plan/README.md#what-the-driver-sees) · [Blocked routes and resumption](../safety-plan/stopping-and-tests.md#what-stops-the-pit)

## Technical plan

```mermaid
flowchart LR
    phone["Driver's phone"] <-->|Wi-Fi or paired BLE| esp["Drive ESP32 (WROOM)"]
    esp <-->|USB input and blocked directions| gate
    sonar[Two front sonars] --- reader["ESP32-S3 sonar reader"]
    reader <-->|Poll and raw result plus median| ranges
    subgraph pi[Raspberry Pi 5]
        ranges[Sonar results] -->|Selected range per sensor| nav[Nav2 1.5.3 Collision Monitor]
        ranges -->|Raw stop hits, clearance and faults| gate
        gate[Manual control] -->|Requested motion or zero while braking| nav
        nav -->|Checked motion and stop events| gate
    end
    gate -->|Drive or brake over UART| motor[Wheel board]
    motor -->|Wheel feedback with measured speeds| gate
```

The drive ESP32 will manage the phone connection. The S3 will report each raw result and compute the median per sensor. The Pi will own the stop geometry and decide when a stop can clear. A laptop will be able to use the same poll and reply format while the drive board is in use elsewhere. The assisted installation will connect only the Pi to the motor UART. The earlier direct-drive build uses different wiring.

### From the driver's hand to Nav2

The ESP32 selects one driver across Wi-Fi and BLE. The Pi keeps checking that driver’s samples while movement is blocked. A valid sample from a cancelled hold shows liveness only. The shared iPhone and browser [Stop button](../../esp32/web/index.html) sends `stop`. Any connected phone can use it without a ticket. It requests normal braking.

The [ESP32 handler](../../esp32/src/main.cpp) also accepts the literal `hard-stop` from the selected driver outside an update. Its [direct writer](../../esp32/lib/ballpit/src/motion.h) can send one urgent zero on a live session. [Direct-mode tests](../../esp32/test/test_logic/test_logic.cpp) exercise the urgent frame. Neither the shared page nor the native app currently sends the command. Keep it available for explicit use through the relay. Nav2 supplies obstacle decisions to the Pi separately. [Command permissions](../../esp32/README.md#protocol)

Driver input expires **250 ms after the Pi issued the last valid sample’s ticket**. This includes time on both links. Several samples may share a ticket if their sequence numbers advance. Wheel feedback must also be less than **250 ms** old. Driver expiry revokes motion. Feedback expiry silences the motor UART. Replayed samples and keepalives cannot renew either deadline. [Phone protocol](../../esp32/README.md#protocol) · [Existing drive gate](../../esp32/lib/ballpit/src/drive_gate.h)

In the assisted layout, the stick requests straight travel and the existing buttons request pivots. Stop works during any hold. The Pi rejects mixed inputs and applies the slider once. Full demand is **2.5 km/h forward**, **0.5 km/h reverse**, or **3.8°/s** about the axle. The Pi sends a `TwistStamped` on `/manual/request`. A reply on `/manual/checked` must match the request timestamp and current press, preserve the axis and direction, and stay within the requested speed. Release, Stop, an input fault, a driver change or a restart invalidates pending checks. [Shared control page](../../esp32/web/index.html)

### Two sonar readings and the area they protect

Alternate left and right triggers every **40 ms**. Each HC-SR04 normally fires every **80 ms**. The S3 finishes one measurement before starting the next. If Echo is still pending at 40 ms, wait for completion or the **45 ms** deadline from trigger start. Measure the next interval from the actual trigger. Never overlap measurements or shorten a later interval to catch up.

An 80 ms revisit meets the HC-SR04 recommendation of more than 60 ms per module. A nominal 38 ms no-return pulse leaves little time for the rest of the cycle. USB delays can stretch the schedule, and reflections from the other sonar can still cause false stops. [HC-SR04 timing](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf#page=2) · [Cytron’s 38 ms no-return pulse, p. 7](https://embedded.fel.cvut.cz/sites/default/files/kurzy/lpe/ultrasonic_hc-sr04/HCSR04_DS_Cytron.pdf#page=7)

| Raw S3 result | Echo signal | How to use it |
|---|---|---|
| `DISTANCE` | A complete high pulse corresponding to 0.02–4.00 m | Check the raw distance against each movement’s stop zone immediately. Include it in this sensor’s history. |
| `NO_ECHO` | A complete high pulse matching the module’s documented no-return pattern, nominally **38 ms** | Count one clear observation. Rank it above every finite distance in the median. Only a selected no-return result becomes `+Inf` in ROS. |
| `FAULT` | Echo starts high, never rises, stays high, finishes at or after the deadline, or has an unrecognised width | Bypass filtering. Cancel the press, inhibit all assisted motion, invalidate the sensor and publish no range. |

The software model accepts **37–39 ms inclusive** for the 38 ms pattern. This provisional tolerance is specific to that model. Modules without a recognised no-return pulse cannot distinguish an empty aisle from a disconnected wire. Treat silence as a fault. A missing USB reply never counts as `NO_ECHO`. [ROS Range message](https://github.com/ros2/common_interfaces/blob/lyrical/sensor_msgs/msg/Range.msg) · [Nav2 1.5.3 range handling](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/range.cpp)

Place one forward-facing sonar on each side of the step, looking past the padding. Use the **drive axle midpoint** as the origin for the sensor poses and the padded outline of the 1 × 2 m deck, step and guards. Nav2’s `approach` polygon follows that outline. [Modelled footprint and sensor positions](#detailed-implementation-plan)

#### Which directions are blocked

The Pi checks each raw sonar arc against the stop zone for **each direction**, including the boundary. Nav2’s [VelocityPolygon](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/) selects the matching zone for the requested movement. Both use the same geometry.

| Movement | Area to protect through stopping |
|---|---|
| Forward | The padded front, step and projecting corners, plus the forward stopping allowance. |
| Left or right pivot | Both ends swing around the axle. Start with one conservative envelope around the full turning circle for both pivots. A left echo alone cannot establish that turning right is clear. |
| Reverse (enabled) | Check the rearward path of the padded body. With the front pair alone, the supervisor watches the rear blind spot. Milestone 7 addresses rear protection, coverage and clearance. |

A hit can block several directions. Finish braking before changing direction after an obstacle stop. Reassess the zones while stationary so a clear turn can become available while Forward stays blocked. A slowdown alone leaves the controls active.

#### What the filter does

| Observation | Decision |
|---|---|
| One raw hit in a stop zone | Immediately block the affected directions. If the hit threatens the requested movement or the path the pit is still travelling, cancel the press and revoke permission. Send the raw range to Nav2. A clear median, dropped ROS message or delayed positive decision cannot cancel the pending hard brake. |
| Outside all stop zones | Use the rolling median of the last three valid readings from that sensor for `approach`. A single outlier then has less influence on the speed target. |
| A triggered sensor reports clear for a direction | Require **two consecutive** fresh polls from that sensor outside that direction’s zone. A new hit resets its count. All sensors that blocked the direction must clear independently. A farther distance can still limit speed. |
| A previously reported obstacle disappears | Require two consecutive `NO_ECHO` results from that sensor before replacing its finite report with `+Inf`. A fault or data gap breaks the sequence. |
| A fault, stale sensor or missing current reader reply at 80 ms | Cancel the press, inhibit all directions and apply the [braking rule](#what-the-pi-sends-to-the-wheels). Discard that sensor’s filter history and clear counts. Preserve outstanding obstacle blocks. |

Only distinct, valid physical samples count. Neither a repeated velocity request nor another sensor’s poll can supply the second clear reading. A sensor can clear a pivot while still blocking Forward. Clearance alone never restarts the pit.

#### Sonar freshness

Nav2 Collision Monitor accepts each front sonar’s filtered reading for **450 ms** from the original return recorded by the Pi. A median carries the return time of the poll that supplied its value. Use the newest matching poll in a tie. A held output keeps its timestamp. The Pi acts immediately on a raw hit in the movement’s stop zone or a reported `FAULT`. It separately expires a raw input **350 ms** from the start of that sensor’s last valid poll. Independently, if the current USB poll has no valid matching reply by **80 ms** from its start, fail that sensor immediately. A later reply cannot refresh either reading. [Nav2 source age check](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/source.cpp#L165-L180) · [ROS Range timestamp](https://github.com/ros2/common_interfaces/blob/lyrical/sensor_msgs/msg/Range.msg)

| With 80 ms between polls of the same sonar | Maximum age budgeted from the contributing poll’s start |
|---|---:|
| The oldest of three is the median while the fourth poll waits 38 ms for its echo | 3 × 80 + 38 = **278 ms** |
| The first `NO_ECHO` that would clear a finite report is withheld for one more poll | 4 × 80 = **320 ms** to the next publishable poll’s start |
| Allow 80 ms for that final poll and USB reply, including the echo, and **50 ms** shared across scheduling and ROS delivery | 320 + 80 + 50 = **450 ms** |

At 2.5 km/h the pit travels about **5.6 cm** per nominal revisit. The 50 ms margin is provisional. The [forward stopping zone](#stopping-distance-budget) assumes full speed even if the median has delayed a slowdown.

### What the Pi sends to the wheels

**Brake normally when driving is no longer authorised.** A hard stop is reserved for an immediate hazard, including an obstacle stop from Nav2, or a valid explicit `hard-stop`. Avoid abrupt braking for standing riders when the only evidence is a fault. A new hazard can escalate a normal stop. No release, fault, clearance or new command can downgrade a pending or active hard stop before standstill.

| What the Pi observes | Motor output |
|---|---|
| Immediate hazard on the requested path or the path still being travelled, or explicit driver `hard-stop` | Cancel the press. At the next eligible write send **hard zero** (`0xABCE`, steer and speed zero). Preserve it even if the obstacle clears before that write. |
| Release, ordinary Stop, driver expiry or change, relay loss or lost ordering | Revoke movement. Send **normal neutral** (`0xABCD`, steer and speed zero) while the Pi can still command the wheels. |
| Missing, stale or faulty sensing, failed monitor or zone, an unanswered movement check at its deadline, or a zero movement result without evidence of a hazard | Cancel the affected press and use **normal neutral**. Inhibit all directions on loss of required protection. At startup withhold motion until ready. |
| Current, permitted motion | Send only the checked target, rounded toward zero. At full command, forward is +1000, reverse −500, left pivot −1000 steer and right pivot +1000 steer. Positive ROS yaw means left. |
| Wheel feedback expires, motor link fails, Pi restarts or Freewheel takes effect | **No motor writes**, even neutral. A powered board independently starts or continues its hard stop after nominally 805 ms without a valid frame. Freewheel entry requires reported standstill. Physical stops cut traction power and the chassis may coast. |

**Losing the driver connection.** With fresh wheel feedback and a working Pi, losing the driver permits only braking frames until reported standstill, then silence while the driver remains absent. Never extend a ticket or replay movement to do this. Expired wheel feedback ends even these writes. This changes assisted operation only. The [direct ESP32 installation](../milestone-3/wheel-limits-and-timeout.md#overview) goes silent on either expiry.

#### Obstacle checks after release

Keep checking the path the pit is still travelling during every powered stop, including after a lost phone connection. Send stamped zero requests on the existing loop while braking and subscribe to `/manual/state`. Act immediately on **one raw hit** in the relevant zone, independently of ROS delivery. A new Nav2 obstacle `STOP` for that path also requests hard braking, even if the velocity topic is already quiet.

Nav2 1.5.3 returns zero for both an [invalid source](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L413-L427) and a [stop polygon hit](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L510-L521). It [publishes state on polygon changes](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L488-L494) and [omits a request stamp](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L628-L635). Treat `invalid source` as a fault. A zero reply to a zero request is expected. For an unexplained zero on a movement request, brake normally without waiting for state. Never pair a cached event with a later reply. Escalate on current obstacle evidence, including a relevant `InnerStop` event. During a slowing pivot a zero request can select the Forward fallback. Use the Pi’s existing per-direction hit check to establish whether that obstacle also threatens the pivot. A fallback event alone cannot establish that.

End braking checks only when the outgoing command is zero and fresh feedback sampled **after the brake request** reports neutral steer and speed echoes and **both measured wheel speeds** at zero. Reuse the shared [wheel feedback check](../../esp32/lib/ballpit/src/motion.h). If feedback expires first, inhibit driving and stop all writes. A submitted frame alone cannot confirm standstill.

After a cancellation, require recovery, reported standstill, a clear chosen direction, release, neutral on the wire and a new checked press. A centred stick still held down counts as held. Selecting normal braking grants no permission to resume.

A positive Nav2 decision expires **100 ms** from its request. Recheck that deadline, both raw-sonar deadlines and the current press at each write using the Pi’s monotonic clock. Send one eight-byte frame at a time at 115200 baud, at least 20 ms apart. Discard buffered data of unknown age after a reset or scheduling gap. Pass speed reductions to the wheel firmware, which enforces acceleration and both braking profiles. [Motor UART and feedback](../milestone-3/wheel-limits-and-timeout.md#motor-uart-commands)

#### Stopping distance budget

The software model reserves **2.40 m beyond the step** for Forward. At 2.5 km/h, start from the oldest allowed observation behind a nonzero write. Charge 80 ms for the poll including Echo and USB, 450 ms from the contributing return to Nav2, and 100 ms from request to motor write. That is **630 ms** in all. The median’s age is already included. A raw hazard bypasses the median and requests hard braking immediately.

Allow full speed through the delay. Add the [firmware’s commanded braking travel](../milestone-3/wheel-limits-and-timeout.md#overview) and the existing provisional **0.50 m** gap to a stationary object.

| Alternative after the last nonzero frame | Total delay | Before braking | Braking | With gap |
|---|---:|---:|---:|---:|
| Normal neutral one 20 ms cycle later | 650 ms | 0.451 m | 0.873 m | 1.82 m |
| UART stays silent and the watchdog brakes hard | 1,435 ms | 0.997 m | 0.674 m | 2.17 m |
| Normal neutral reaches the board just before timeout | 1,435 ms allowance | 0.997 m | 0.873 m | **2.37 m** |

A late neutral can reset the 805 ms watchdog and select the longer stop. Budget for that case and round up to the next tenth. The two profiles are alternatives. Never wait for the watchdog deliberately. The 20 ms spacing limits how frequently frames start. A busy port may take longer. A hard brake after one 20 ms cycle would need about 1.63 m including the gap.

```pycon
>>> from math import ceil
>>> def required_metres(extra_ms, braking_m):
...     return (2.5 / 3.6) * (80 + 450 + 100 + extra_ms) / 1000 + braking_m + 0.50
>>> cases = [required_metres(20, .674), required_metres(20, .873), required_metres(805, .674), required_metres(805, .873)]
>>> [round(m, 2) for m in cases], ceil(10 * max(cases)) / 10
([1.63, 1.82, 2.17, 2.37], 2.4)

```

This increases the previous 2.20 m boundary by 0.20 m. It leaves about 0.38 m for gradual slowing from full speed inside the four-second prediction. Close hits can trigger hard braking earlier. The model assumes a level surface, no replay of stale movement and nominal motor timing. It cannot guarantee clearance for a moving pedestrian, a target already inside the zone, a missed echo, loss of traction power or a loaded chassis.

#### Freewheel and wireless updates

The Pi owns the motor UART and decides when the wheels report standstill. Reuse the [direct ESP32 checks](../../esp32/src/main.cpp) and [wheel feedback helpers](../../esp32/lib/ballpit/src/motion.h) in both builds.

- **Freewheel.** Require zero driver demand, neutral motor output and fresh feedback with neutral steer and speed echoes and both measured speeds at zero (`stillFor(now, 0)`). If a wheel still reports motion, refuse Freewheel and continue the applicable braking while wheel feedback is fresh. Missing or stale feedback refuses entry and the existing link-loss rule silences the UART. Never queue a refused request.
- **After acceptance.** Cancel drive permission, stop sending all motor frames and keep reading feedback. Show **Freewheel requested** until `releasedSince` sees bit 15 in fresh feedback sampled after acceptance. Only then show **Freewheel on**. Stale confirmation returns the display to **requested**. Exiting requires the usual release, neutral and fresh press before driving.
- **Wireless updates.** Both the browser updater and ArduinoOTA require two continuous seconds of reported standstill, even in Freewheel. Use `stillFor(now, IDLE_MS)`. Reset the interval on nonzero demand or output, a non-neutral echo, wheel movement or a feedback gap. The Pi inhibits driving before granting the current transfer and keeps it inhibited throughout. Completion, abort, disconnect or restart invalidates the grant. A retry needs a new grant. Driving requires the usual rearm sequence.

### Automated verification

**Planned integration suite.** The Pi application, Nav2 configuration and launch will live in `pi/`, the S3 reader and its tests in `sonar/`, and the phone relay and shared control page in `esp32/`. Both Docker images will use ARM64 Ubuntu 26.04, ROS 2 Lyrical and Nav2 1.5.3. Only the test image will include simulated devices connected through virtual serial ports. [Production and test builds](#detailed-implementation-plan) · [ESP32 control code](../../esp32/src/main.cpp) · [Wheel frame codec](../../esp32/lib/ballpit/src/hover_protocol.h)

At the simulated motor UART, distinguish **normal zero**, **hard zero**, **permitted nonzero** and **no bytes**. Check both header and axes. Lost driver input with a working motor link and lost wheel feedback have different expected outputs. Report submitted commands and wheel feedback separately. Neither measures chassis travel.

#### Completed experiments

**Early wall fixture, 8 December.** In an offline 4 GB ARM64 Ubuntu 24.04 container, Nav2 1.3.14 used a two-second lookahead and a 0.75 m inner zone. The sonar faces were flush with the simulated front edge. At full Forward, echoes at 1.20, 1.00 and 0.85 m produced targets of 2.13, 1.78 and 1.50 km/h. A 0.50 m echo on either side produced zero with `STOP`. Release outside the zone produced zero without a stop event. A missing, stale or out-of-range reading inhibited motion in that fixture. Nav2 accepted a held request again after clearance. The Pi must enforce the fresh-press rule. [Wall comparison](#alternatives-considered)

With two healthy simulated front sonars, that monitor passed Forward, both pivots and Reverse. When one sensor stopped reporting during a pivot, the monitor returned zero rotation and zero forward speed.

**Provisional vehicle profile.** The sonar faces sit **0.15 m behind the step**. For a frontal wall, subtract 0.15 m from a straight-ahead range to get clearance from the step. The [current boundary](#stopping-distance-budget) is **2.55 m from the sensor face**. Earlier replays retain their original zone sizes.

**Revised Forward replay, 13 December.** In offline 4 GB ARM64 Nav2 1.5.3 with a fixed Forward stop polygon, 15° full beam, 0.02 s prediction step and four-second lookahead, the right range was `+Inf`. At 3.50, 2.45 and 2.35 m **from the step**, a 2.5 km/h request returned **2.50, 2.175 and 0 km/h**. A 1 km/h request returned **1, 1 and 0 km/h**. The close wall produced `STOP` with `InnerStop`. Freezing the left feed produced the same zero speed with `invalid source`. A zero request on a clear path also returned zero. A subsequent close hit during zero requests emitted `InnerStop`. These results cover the monitor alone.

**Nav2 1.5.3 replay, 10 December.** The stock monitor ran offline in a 4 GB ARM64 container with a 4 s lookahead and the earlier 2.10 m inner zone beyond the step. A full Forward request gave these targets. Distances here start at the sensor face.

| Left range from sensor face | Right range from sensor face | Forward target |
|---|---|---:|
| `+Inf` | `+Inf` | 2.50 km/h |
| 3.65 m | `+Inf` | 2.50 km/h |
| `+Inf` | 2.60 m | 2.175 km/h |
| 1.00 m | `+Inf` | 0 km/h with `STOP` |
| `+Inf` | 1.00 m | 0 km/h with `STOP` |
| Stale | Fresh `+Inf` | 0 km/h |

**Earlier 2.20 m profile replay, 13 December.** In 4 GB ARM64 Nav2 1.5.3 with the 2.20 m Forward zone, a 1 km/h request held 1 km/h with a wall 2.25 m ahead of the step and returned zero at 2.15 m. A 2.5 km/h request at those distances returned 2.00 km/h and zero. With two fresh `NO_ECHO` readings, a full Reverse request returned **−0.5 km/h**. Measured from the front sonar face, a 1.00 m echo outside the reverse zone still permitted it. A 0.10 m echo overlapping that zone returned zero, as did a stale required source. These are software targets with simulated sonars.

**Directional replay, 11 December.** On ARM64 Nav2 1.5.3, the same 32 requests ran against a single front stop zone and against direction-dependent zones. The single zone stopped all four commands for every obstruction below. The directional fixture used the forward zone, a separate rear zone and a square enclosing the full turn plus a 0.50 m margin for both pivots.

| Simulated range from the sensor face | Forward | Either pivot | Reverse in the test fixture |
|---|---|---|---|
| 1.00 m on either or both sides | Blocked | Passed | Passed |
| 0.50 m on either side | Blocked | Blocked | Passed |
| 0.10 m on the left | Blocked | Blocked | Blocked |

These are monitor outputs. The replay did not establish physical clearance, rear visibility or independent left and right limits. The Pi’s raw checks and the phone controls still need the automated integration tests below.

**Sonar timeout replay, 12 December.** In the 4 GB ARM64 Nav2 1.5.3 container, the 38 ms wait passed at both 350 and 450 ms. With one withheld `NO_ECHO`, 32 ms of accumulated polling delay, a 79 ms final poll and a further 18 ms to Nav2, a 350 ms limit returned zero on 5 of 25 clear-path requests. At 450 ms all 25 passed. When one ROS feed fell silent while both raw sensors stayed healthy, a request at exactly 450 ms of sample age passed and a request at 450.001 ms returned zero. These were Nav2 outputs with simulated timing.

**Filter replay, 10 December.** With a temporary filter model feeding the same Nav2 build, one 2.60 m reading from the sensor face after an empty aisle left the target at 2.50 km/h. A second reduced it to 2.175 km/h. One 0.50 m hit requested zero immediately. After two clear samples Nav2 permitted motion, while the model still refused the cancelled press. This checks the decision rules with simulated inputs. The production S3 reader and Pi controller remain planned work.

**A single close reading can disappear.** In the earlier replay, a check with a 0.50 m range from the sensor face returned zero. When the same sensor reported `+Inf` 130 ms after the close reading and both updates arrived between checks, the next check returned **2.50 km/h** without a stop event. The monitor preserved request timestamps and accepted the old hold after clearance. The Pi must preserve a pending stop across `NO_ECHO` and cancel the press. This replay exercised ROS inputs and Nav2 outputs only.

**Why one reading matters.** In a [recorded 6 km/h walk](https://pmc.ncbi.nlm.nih.gov/articles/PMC13187353/) ([G10, trial n04](https://osf.io/n86g7/), crossing at 6.96 m), the legs overlapped one modelled beam at 23–126 ms and 263–384 ms. In the model that sensor fires at 40, 120, 200, 280 and 360 ms. The first hit at **40 ms** requests a stop. The gap at 200 ms supplies only one clear before the other leg resets the count. Clears at 440 and 520 ms remove that sensor’s veto.

Shift the walk 40 ms later and only the 120 and 360 ms pings hit. A median alone would discard both. Across 1,800 placements and 130 timing offsets each, the raw rule saw at least one hit in all 234,000 simulated crossings. Median-only stopping missed 13,942. These are geometric opportunities for **one** stationary sonar 30 cm high, with a 15° full cone, a 0.50 m crossing distance and [11.3 cm modelled calf diameter](https://onlinelibrary.wiley.com/doi/full/10.1002/jcsm.13286). Actual echo reliability and false-stop frequency at 40C3 are unknown.

**Earlier bridge experiment, 8 December.** Nav2 1.3.14 preserved request timestamps in the 4 GB container. In the early wall fixture, a temporary bridge used the wheel codec. The virtual UART recorded commands corresponding to **2.50 km/h** on a clear path and **1.775 km/h** at 1 m from the front edge. It recorded ordinary neutral on release and a hard-brake frame at 0.50 m. An obstacle introduced during release also produced a hard-brake frame.

#### Moving joystick regression

For the automated test, start armed at rest on a clear path. Keep the driver, wheel feedback and sonars fresh. In one continuous Forward press, request 20%, 40%, 60%, 80% and 100% at **50 ms** intervals, then hold 100%. Delay each matching Nav2 reply by **75 ms**. Record the first eligible reply and the first nonzero motor frame separately.

The timing model below permits one check in flight, issues the next check immediately after each rejected reply and processes phone samples first on a tie. With 75 ms delays, the replies at 75, 150 and 225 ms refer to superseded demands. At **300 ms** the 100% reply still matches. This is a result for the specified schedule. The integration test will measure its own timing.

<details>
<summary>Automated timing example · 13 December</summary>

This example models one increasing press. It checks a 25 ms response, the delayed case and expiry at 100 ms. Run it from the repository root with `python3 -m doctest docs/milestone-5/sonar-assisted-manual-driving.md`.

```pycon
>>> def demand_at(time_ms):
...     return min(100, 20 + 20 * (time_ms // 50))
>>> def first_matching_reply(delay_ms):
...     if delay_ms >= 100:
...         return None
...     steady_from_ms = 200
...     for sent in range(0, steady_from_ms + delay_ms, delay_ms):
...         received = sent + delay_ms
...         if demand_at(sent) == demand_at(received):
...             return received, demand_at(sent)
>>> first_matching_reply(25)
(25, 20)
>>> first_matching_reply(75)
(300, 100)
>>> first_matching_reply(100) is None
True

```

</details>

The [controller tests](#detailed-implementation-plan) must check the actual request stamp, press and demand at the wheel write. Actual Pi latency and vehicle response time remain unmeasured. **R1-M1 remains open.** For example, the approval at 300 ms expires at 325 ms. The next reply could arrive at 375 ms, still within its own deadline. How to handle the intervening writes and whether the same press may continue remain undecided. The old approval cannot authorise movement after expiry. Joystick changes alone never warrant a hard stop.

## Alternatives Considered

| Alternative | Milestone 5 decision | Why |
|---|---|---|
| Put a fixed speed cap in each distance band | Use Nav2 `approach` outside the inner stop zone | A fixed cap is easy to explain but applies equally at both edges of a band. With `approach`, the allowed speed falls as predicted time to contact shrinks. The driver can still ease toward a wall from rest. [Nav2 collision models](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/) |
| Lengthen lookahead at the 40% startup setting | Keep one four-second lookahead and the [current Forward zone](#stopping-distance-budget) across the slider range. Accept direct hard braking at the inner zone at low speed. | At 1 km/h, four seconds covers 1.11 m. Nine seconds softened the low-speed approach but cut a 2.5 km/h request to 1.38 km/h with a wall still 3.50 m ahead of the step. |
| Treat every missing echo as clear or every missing echo as a failure | Recognise only a completed no-return pulse | An empty aisle can remain passable, while a disconnected Echo wire or stuck pin inhibits motion. |
| Filter all readings or wait for two Nav2 checks before braking | Stop on one raw inner-zone hit. Filter gradual slowdown and require two fresh clears to release. | A median can erase a passing leg. Nav2 can check the same echo twice. At 40C3 an unexpected hard stop can upset standing riders, but the team prioritises braking for a person the sonar has already detected. |
| Use `approach` alone | Keep an inner `stop` zone for each movement | In the early wall fixture, `approach` still requested 0.875 km/h at 0.50 m from the front edge. The inner zone lets one close echo from either sonar trigger hard braking, even when the obstacle first appears there. |
| Brake hard for every fault or zero reply | Use [normal braking by default](#what-the-pi-sends-to-the-wheels). Reserve hard braking for a detected hazard or explicit request. | A fault can hide an obstacle. Size the zone for normal braking and keep checking during the stop. Treating every fault as a collision would subject standing riders to unnecessary hard stops. |
| Disable every direction for any obstacle | Block the movements whose paths are obstructed | With a single front zone, even a turn away from a wall could be refused. Allow a new, checked movement after stopping. The two front beams can still leave both turns blocked. [Directional replay](#automated-verification) |
| Resume a held movement when the stop zone clears | Require a fresh press after an obstacle stop. | In Docker, Nav2 accepted the held Forward request as soon as the zone cleared. The Pi cancels that manual press so a briefly clear reading cannot restart it. A slowdown can continue on the same press. [Driving and braking tests](#goals) |
| Keep the ESP32 connected directly to the wheels for manual fallback | Keep direct drive as the separate milestones 2–4 installation | That wiring works for basic manual control. In the assisted build it would give a command a path around a Pi refusal. The ESP32 relays the driver's request and only the Pi writes to the wheels. [Controller roles](../safety-plan/README.md#who-can-command-the-wheels) |
| Fit the C1 lidar first, or fit all sensors together | Start with the two available HC-SR04s | A lidar sees a wider area in one plane. The step and guards can obscure that view. Milestone 7 mounts and wires the lidar and remaining sonars around the finished body. [Sensor placement](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see) |
| Connect the sonars to the drive ESP32 | Use the separate ESP32-S3 | The sonar firmware can be written and flashed while Kitty uses the drive controller. The Pi needs a second USB serial port and checks each board’s role on connection. |
| Refuse every movement that extends outside the two front beams | Defer full coverage to milestone 7 | This would rule out both pivots because a rear corner swings outside the beams. It would also rule out default reverse. In milestone 5 the supervisor watches the whole path, including these blind spots. Losing a usable reading from either installed sonar still stops all assisted driving. |
| Mock Nav2 itself or wait for the vehicle hardware | Run real Nav2 in ARM64 Docker with simulated devices | A mock could reproduce our assumptions about how Nav2 responds after a stop. The real monitor exposed its restart behaviour on the laptop, while software work could proceed before the hardware arrived. |

**Early wall fixture, 8 December.** The offline ARM64 test used Nav2 1.3.14, a 2.5 km/h request and a two-second lookahead. Both runs used the same sonar inputs. The second added a 0.75 m inner stop zone. In this fixture, the sonar face and front edge coincide. These values are Nav2 targets. The [provisional vehicle profile](#completed-experiments) places the step 0.15 m farther forward.

| Wall ahead of the simulated front edge | `approach` alone | `approach` with inner `stop` |
|---|---:|---:|
| 2.00 m | 2.500 km/h | 2.500 km/h |
| 1.00 m | 1.775 km/h | 1.775 km/h |
| 0.50 m | 0.875 km/h | **0 km/h** |
| 0.10 m | 0.175 km/h | **0 km/h** |

The original brainstorm keeps MRPT as a fallback if a specific Nav2 integration problem warrants a switch. Stock Nav2 already handled the two sonar inputs and manual requests in Docker without a hall map. [MRPT navigation demo](https://github.com/mrpt-ros-pkg/mrpt_navigation#navigation-demo-and-tests)

## Detailed implementation plan

Paths below start at the repository root. The implementation ends at the milestone 3 motor UART. The wheel firmware already implements both brake commands.

1. **Build the Pi application and an isolated test environment.** Create `pi/package.xml` and `pi/CMakeLists.txt` for one C++ ROS 2 package, `ball_pit_assist`. Build the control node against the existing portable ESP32 drive and wheel headers. Use standard ROS messages. Create `pi/Dockerfile` with a common ARM64 Ubuntu 26.04 / ROS 2 Lyrical build, a `runtime` target with the installed application, and a `test` target that exercises that same executable. Pin Collision Monitor and its lifecycle manager to Nav2 1.5.3 and verify both installed versions in the runtime and test images. Build dependencies can be fetched when producing the images. The integration suite runs offline with a 4 GB limit. Create `pi/Dockerfile.dockerignore` to admit the required sources from the repository root and exclude local secrets, build output and Git history. Install the simulators, test fixtures and test launch tools only in the test target. [Nav2 release](https://github.com/ros-navigation/navigation2/tree/1.5.3)

2. **Make the existing ESP32 a relay in the assisted installation.** Add `assisted_usb` and `assisted_ota` build environments in [esp32/platformio.ini](../../esp32/platformio.ini). In [esp32/src/main.cpp](../../esp32/src/main.cpp), select the existing wheel service for the direct build or a new `esp32/src/pi_relay.h` for the assisted build. The latter uses the DevKit's USB serial port at 115200 baud. Keep application logs off that port and leave the wheel UART unconfigured. Use the existing driver selection and message handler for both transports. Report driver changes to the Pi. Relay ordinary Stop from any connected phone. Only the selected driver can send held or released samples, adjust the slider, request Freewheel or send the `hard-stop` bench command.

   Create `shared/serial_record.h` for the two USB links. Use bounded, newline-delimited records with a version, device role, connection identifier, request number, operation and fields, plus a CRC-16/CCITT-FALSE over the payload. This is the single codec for both USB roles. Define field order, units, maximum lengths and checksum coverage there. Check it at each endpoint against hand-written valid and invalid wire examples with independently expected bytes. The Pi opens each connection with a fresh identifier. The device echoes it and identifies itself as **relay** or **sonar reader**. Assemble fragmented reads up to a complete record. Discard boot text before the handshake and stale or partial records on reset. Never silently skip a corrupt current relay record. The relay forwards the phone ticket and sequence unchanged. The Pi issues the current driver a ticket every 100 ms while wheel feedback is fresh, even during an obstacle stop. A driver change or relay restart invalidates old tickets and clears the previous driver’s deadline.

   Number **all** relay-to-Pi records consecutively per connection before enqueueing, including status polls. Use the existing request number, independent of phone sample numbers. A forward gap, queue loss or corrupt current record can hide a Stop or release. Cancel the press, keep any pending stop, apply the [braking rule](#what-the-pi-sends-to-the-wheels) and reject later holds. Automatically repeat the same software handshake on USB with a fresh connection ID, then require normal rearming. A relay detecting queue loss invalidates its session immediately. A valid ordinary Stop from any connected phone remains ticketless. Silence cannot extend a driver deadline. No phone reconnect or cable change is required.

   Add one numbered relay status poll every **100 ms** using the shared record. Retire the unanswered poll at the next tick. Send a new number and match only the outstanding number and connection. Return the current driver session and ticket, readiness, accepted motion, blocked directions, reason, wheel telemetry, feedback age, standstill duration and [Freewheel state](#freewheel-and-wireless-updates). Add the full round trip and time in cache to the reported age. Clear cached tickets, readiness, confirmation and unused grants on a missed reply, session invalidation or total age of 250 ms. Push fresh status promptly. Repeating phone status cannot refresh age. Forward commands and Stop without waiting for a poll. Both update handlers require a separate grant matched to this connection and transfer. [Existing phone protocol](../../esp32/README.md#protocol)

   Wi-Fi and paired BLE keep the existing phone commands and status JSON. Identify the assisted profile in status and publish the selected driver’s ticket in a versioned assisted field, leaving the legacy drive key empty in assisted mode. An incompatible page can send the existing authorized `stop`. The Pi requires a current valid ticket for movement. Preserve left/right measured RPM, battery and temperature along with the session, freshness, blocked directions and refusal reason. Size the formatter for the longest valid status and use the existing BLE notification followed by a full characteristic read when it exceeds one notification. [BLE status transport](../../esp32/src/ble_link.h)

3. **Write and program the dedicated ESP32-S3 sonar reader.** Create `sonar/platformio.ini` with one S3 firmware environment, `sonar_s3` (Espressif 32 platform, Arduino framework), and one host test environment, `native`. The reader needs only the shared USB record format from `shared/serial_record.h`. It builds without the drive project’s phone UI, motor code or wireless credentials.

   The exact S3 development board is unrecorded. Use PlatformIO’s `esp32-s3-devkitc-1` for the reference build. For deployment, match the board definition, flash configuration and USB serial interface to the purchased board. Use native USB serial if that is how its connector is wired, or 115200 8N1 through its USB-to-UART bridge. Keep sensor IDs and trigger/Echo pin pairs in one table in `sonar/src/main.cpp`, using GPIOs free on that board and reserving the pins needed for USB, boot and memory. Firmware development and simulation can proceed with the reference build. [PlatformIO S3 reference board](https://docs.platformio.org/en/latest/boards/espressif32/esp32-s3-devkitc-1.html) · [Espressif USB serial](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html)

   In `sonar/src/main.cpp`, handle the USB role handshake and numbered polls. Keep the protocol port free of application logs. Put trigger scheduling and echo timing in `sonar/include/sonar_reader.h` so host tests can supply a clock and pin edges. Each poll selects one sensor. Require idle low, trigger for 10 µs and capture both Echo edges with one **45 ms** deadline measured from trigger start. The rising edge never restarts the timer. Alternate sensor IDs. Enforce at least 40 ms between actual triggers and 80 ms before reusing the same sensor. A delayed poll waits for the previous measurement to finish or time out. Ignore edges from an expired measurement.

   Reply with the sensor ID, poll number and one of the [three results](#two-sonar-readings-and-the-area-they-protect). Include integer high time in µs for `DISTANCE` and `NO_ECHO`. Keep the no-return window in the sensor table. For `FAULT`, omit the width and median, clear that sensor’s history and report immediately.

   Keep a rolling window per ID on the S3. Append each new valid poll once. Return the raw result unchanged plus the median result (status and width) when three samples are available. Rank `NO_ECHO` as farther than any `DISTANCE`, regardless of pulse width. Never encode infinity on USB. The S3 needs no copy of the vehicle geometry.

   The Pi keeps one poll outstanding. Record its monotonic start and the arrival of its valid reply. Poll the next side once both 40 ms have elapsed and the reply has arrived. Validate connection, role, ID, sequence, status and widths. The S3’s 45 ms Echo deadline is local. If no valid matching reply arrives **before 80 ms** from poll start, retire the poll and treat that sensor as failed. An inconsistent current measurement fails immediately. Cancel motion, reset that sensor’s history and clearance counts, retain any pending brake and keep polling for recovery. Use the [braking rule](#what-the-pi-sends-to-the-wheels). Old, late, duplicate or corrupt replies cannot count toward clearance or refresh the separate 350 ms raw deadline.

   Only use a median after three consecutive valid polls for that ID in this connection, all within the 350 ms raw-poll window. After a gap or reset, start over and use the nearer available reading during warm-up. A gap breaks the clear count. Every raw stop-zone hit and fault bypasses warm-up and the median.

   Publish one ultrasonic `sensor_msgs/msg/Range` topic per sonar with its frame, beam width and range limits. Apply the [filter rules](#what-the-filter-does) before publication. Convert a selected distance using 343 m/s × pulse seconds ÷ 2. If the first no-return would clear a finite report, withhold that change until the second. When the second outside-zone reading clears an inner stop, continue to limit speed for any remaining approach obstacle. Use the stored Pi return time of the original contributing poll as the ROS stamp, including during warm-up. Match the median to the newest valid raw poll with that value in the window. A retained range keeps its original stamp. Discard cached readings and outstanding permissions on a clock discontinuity before accepting motion again. Only a selected `NO_ECHO` becomes `+Inf`. A `FAULT` reaches manual control immediately, even if Nav2 has an older range cached.

   For wiring, use a common ground and protect both S3 Echo GPIOs. A dual non-inverting buffer with 5 V-tolerant inputs, powered at 3.3 V, accepts either Echo high level and supplies 3.3 V logic to the S3. Add a pull-down at each buffer input so a disconnected Echo lead stays low and fails the rise check. [TI dual input buffer](https://www.ti.com/product/SN74LVC2G17)

   Create `sonar/README.md` with the wiring table and these commands from the repository root. Build the S3 firmware and run the host tests without a device. For deployment with the matching board profile, the USB upload requires `SONAR_PORT` to name the reader. An unset or empty port stops the command before PlatformIO can auto-select the drive board. [PlatformIO build and upload](https://docs.platformio.org/en/latest/core/userguide/cmd_run.html)

   ```sh
   pio run -d sonar -e sonar_s3
   pio test -d sonar -e native
   pio run -d sonar -e sonar_s3 -t upload --upload-port "${SONAR_PORT:?set SONAR_PORT to the S3 reader port}"
   ```

4. **Give Nav2 the same geometry the controller uses.** Create `pi/config/vehicle.yaml` for device roles, enabled directions, sensor IDs, poses, beam properties, footprint, movement zones, lookahead and timeouts. Create `pi/launch/assist.launch.py` to read that file, publish the fixed sensor transforms, configure and activate Collision Monitor, and start the Pi control node. Use axle-centred `base_link`, +x forward and +y left. Derive the two ROS range topics and Nav2 observation sources from the same sensor list. Use sensor-data QoS, stamped velocity commands, `source_timeout: 0.45` for both front sonars, `state_topic: /manual/state` and `base_shift_correction: false` for this local check without odometry. The production launch must keep the monitor, `InnerStop` stop polygon and approach zone enabled whenever assisted movement is armed. Keep their runtime toggles and changes under the controller’s ownership. Inhibit drive before a change and recheck all three before allowing motion. An active lifecycle or a positive velocity reply alone cannot establish readiness. Configure both polygons with `min_points: 1`. Set `trigger_consecutive_points: 1` and `release_consecutive_points: 1` for the stop polygon. [Nav2 counts processing cycles](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/). The Pi counts fresh sonar polls. Generate the Pi’s raw checks and Nav2’s `velocity_polygon` from the same [movement zones](#which-directions-are-blocked), poses and fields of view. Select straight travel by signed linear speed and pivots by angular speed. Give zero and boundary speeds a conservative fallback. A zero request during braking never clears the Pi’s protection for the original direction. Reject mixed axes before requesting motion. The ROS graph stays local to the container. Every motion request goes through the active monitor.

   For the **provisional software profile**, use the 0.20 m rear axle setback and 0.15 m step projection. The rear deck edge is at x = −0.20 m and the step nose at +1.95 m. Use a 1.20 m guarded width and two forward-facing sonars at x = +1.80 m, y = ±0.35 m. Keep these poses and the padded outline editable. Extend the Forward zone from the sensor faces across the projecting corners by the [stopping allowance beyond the step](#stopping-distance-budget), to **x = +4.35 m**. Keep the **4 s lookahead** at all slider settings. Low-speed requests can reach the zone before the lookahead limits them. Keep the earlier 0.75 m / 2 s experiment in its own fixture. [Provisional axle position](../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

   For the [directional replay](#automated-verification), the largest corner radius is about 2.04 m. Rounding up with the trial margin gives a square extending 2.55 m each way from the axle. Enable straight reverse in the default assisted profile and use the provisional reverse zone from x = −2.30 m to +1.95 m across the guarded width. This leaves 2.10 m behind the rear edge. With the same 1.435 s allowance at 0.5 km/h, 0.079 m of modelled normal braking and a 0.50 m gap need about 0.78 m. Retain the larger rear zone and full pivot envelope. Both front sonar inputs still participate. Rear sensing and the installed vehicle’s clearances belong to milestone 7. Keep both turn directions tied to one envelope until [milestone 7](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see). The fixture dimensions are provisional.

5. **Make the Pi the only motor writer.** Create `pi/src/control_node.cpp` for ROS subscriptions, timed sonar polls and the motor service. Create `pi/src/serial_io.hpp` and `pi/src/serial_io.cpp` for nonblocking Linux serial I/O. Open three distinct devices by role. Check the two USB devices against their configured roles on every connection. A wrong role, reader disconnect or reader reset invalidates both sonar readings, median histories and clearance counts. Require a new reader handshake and fresh readings from both IDs before another press can pass. Use raw 115200 8N1 on the dedicated 3.3 V wheel UART, with the serial console disabled. Parse the wheel board's 18-byte replies with the [existing frame codec](../../esp32/lib/ballpit/src/hover_protocol.h). Date valid frames conservatively from the last known drain of the receive queue, retaining the oldest possible arrival for a split frame. On an overrun, restart or scheduling gap of unknown age, discard queued bytes and reset the parser and freshness evidence. Use the existing codec to submit one eight-byte command at a time, at least 20 ms between starts. On a busy port, recheck current demand and deadlines at the next eligible write. On a short write or reconnect, discard obsolete motion, restore the UART idle gap between frames, and require a complete eligible neutral before rearming. Preserve a pending hard stop for the next eligible write with fresh feedback. Never rearm through an interrupted stop. Count a full write as *submitted*. The wheel receiver has no per-command acknowledgement. The 20 ms spacing and nominal 805 ms watchdog interval in the model do not bound delays in a busy port. [Wheel receiver](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/586903671b6437bfbdc04ef82a0d93ec5ee3509b/Src/util.c#L1186-L1199)

   Create `pi/include/ball_pit_assist/manual_control.hpp` and `pi/src/manual_control.cpp` for the decision made before **each** motor write. Move the shared command ranges, slider defaults and standstill interval from [config.h](../../esp32/include/config.h) to [motion.h](../../esp32/lib/ballpit/src/motion.h) so both builds use one definition. Share the [standstill check](#freewheel-and-wireless-updates) there. The Pi evaluates it before accepting Freewheel or granting an update. The direct ESP32 build keeps its existing writer and stop behavior. In the Pi build, speed reductions go straight to the motor firmware.

   - **Driver input.** Reuse the ticket and sequence checks in [drive_gate.h](../../esp32/lib/ballpit/src/drive_gate.h) once per driver sample, before deciding whether to allow motion. For a valid held or released sample, use the ticket’s original issue time for freshness even if the press was cancelled. A cancelled hold cannot rearm the controls. A viewer’s Stop cannot extend the driver’s deadline.
   - **Freshness.** Listen for wheel feedback on boot. Require a live driver, usable sonars, an active monitor and the release/neutral sequence before driving. Use the Pi’s monotonic clock. At 250 ms from the last valid sample’s ticket issue, cancel driving and permit only the [braking response](#what-the-pi-sends-to-the-wheels). At 250 ms without fresh wheel feedback, stop all writes. Neither ESP32 receipt nor a ROS timestamp extends a ticket. Apply the [sonar deadlines](#sonar-freshness) and expire Nav2 motion permissions at 100 ms from request. Loss of either required sonar or the monitor cancels every assisted direction.
   - **Single close echo.** Before publishing to ROS, record which directions each sensor blocks. Protect the requested direction and the movement still braking, even when the incoming demand becomes zero. For a hit affecting either, cancel the press, revoke permission and send hard zero first, even if two clears arrive before the next write. Lost motor feedback and accepted Freewheel still require silence. Apply the [two-clear rule](#what-the-filter-does) independently per sensor and direction.
   - **Permitted motion.** Apply the slider once. Translate straight motion or a pivot into a stamped request on `/manual/request`. A full forward, reverse, or left/right pivot commands at most 2.5 km/h, 0.5 km/h or 3.8°/s, respectively. Accept `/manual/checked` only for a current request and press. Match the stamp, check finite values and reject added axes, reversals or increases. Keep only the latest demand and at most one outstanding check. Invalidate old results on a changed demand, Stop, release, fault, session change or clock discontinuity. A new request cannot keep an old permission alive. Convert the checked value toward zero on the wire, up to +1000 forward, −500 reverse, −1000 steer for left and +1000 for right.
   - **Braking.** Apply [one brake selection rule](#what-the-pi-sends-to-the-wheels) before every write. Latch hard requests through reported standstill. A zero alone cannot identify an obstacle. During a cancelled hold keep the path protected and inhibit the blocked directions. Once stopped, a fresh checked movement may use an unblocked direction.
   - **Restarting.** Keep the press cancelled independently of Nav2. For the chosen direction, require a released sample from the current driver on a ticket issued after standstill, recovery of required inputs and the latest clearance of that direction. Earlier tickets count only for liveness if still valid. A new hit invalidates readiness for the affected directions. Check a subsequent new press in the same session with Nav2 while the wheels remain inhibited. Require a complete eligible neutral submission before restarting. After an interrupted write, restore UART framing first. Held samples, a centred stick, delayed decisions and clearance events cannot restart motion.
   - **Extended stops.** Keep checking through [ordinary braking](#obstacle-checks-after-release). Set `stop_pub_timeout` to 8 s. After prolonged zero requests the velocity topic may go quiet while a new stop event still arrives. A stationary pit may wait through silence. The next movement needs a fresh matching decision. On loss of protection or restart, revoke outstanding checks and require rearming. [Nav2 zero-speed publication](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L214-L234)

6. **Show the driver which movements are available.** Update the [shared iPhone and browser page](../../esp32/web/index.html) in the assisted profile. Use the Pi’s blocked directions to grey out and disable just the affected stick directions (Forward or Reverse) and pivot buttons. Show a persistent reason such as **Obstacle ahead · Forward blocked**. Show which input is missing if the blockage is a fault. Stale status or failed required inputs disable all movement. After an obstacle stop, wait for the Pi to confirm readiness for each direction before enabling it. Keep **Stop** available, including to a second finger. Never queue a disabled press. The Pi independently checks every request.

   Keep the captured finger through cancellation or Stop. Report it as held with zero demand until it lifts. Disabling a control must never fabricate a release. Show **Lift your finger, then press again** when needed. Keep sampling every 50 ms while the driver has a valid ticket, even with every movement disabled. A driver whose finger is already up needs no extra gesture. Restoring a control or sliding across centre cannot start a new movement. Return the stable reason code, requested direction and driver session for the milestone 8 supervisor list. Keep direction indicators tied to accepted motion. Check status size on WebSocket and BLE. [App resource wiring](../../app/project.yml)

   In the [native Bluetooth sender](../../app/BallPit/Sources/BLELink.swift), protect the first release of a gesture, ordinary `stop` and the driver-only `hard-stop` bench command with CoreBluetooth’s write-with-response path. Stop takes priority over queued movement. Discard superseded held samples and prevent a later hold from overtaking a release. On failure, uncertain ordering or reconnect, discard pending motion and require the existing rearm sequence. A successful response confirms the write to the ESP32 characteristic. Wheel state comes from fresh wheel feedback.

7. **Make the safety cases reproducible on the laptop.** Add `pi/test/run.sh` as the single automated entry point. Build the production and test targets, run the real node and Nav2 in the offline ARM64 container, and check the production image for test executables, device simulators and fixture configurations. Cross-compile the S3 image and run its native reader tests from `sonar/` independently. Build the direct and assisted drive ESP32 profiles from `esp32/` with test-only credentials. These builds do not upload to a device. Run the existing native and shared-page tests as regressions. Use the following checks, starting with the failing case for each new rule.

   | Test files | What must pass |
   |---|---|
   | Create `sonar/test/test_reader/test_main.cpp`. Extend [ESP32 native tests](../../esp32/test/test_logic/test_logic.cpp). | Simulate `DISTANCE` at both range limits and `NO_ECHO` at 37, 38 and 39 ms. Require `FAULT` just outside that window, below minimum, between bands, on stuck low/high, and for missing edges. End a valid-width pulse just before, exactly at and after 45 ms. Only the first succeeds. Check 40 ms alternating triggers, 80 ms revisits, an overrun with no overlap or catch-up, late edges and adding a third ID. Verify separate medians, raw passthrough, warm-up and fault reset. USB framing checks fragmentation, CRC errors, oversize records, wrong roles, duplicate replies and previous sessions. Relaying a status or old sample cannot renew a deadline. |
   | Create `pi/test/test_manual_control.cpp`. | With a fake clock, test just before and exactly at 100, 250 and 350 ms, both 250 ms deadlines independently, partial UART traffic, direction signs, slider scaling at its 40% boot value and at 100%, mixed requests, stop/release races and delayed Nav2 replies. Advancing the sequence on the same ticket cannot extend its deadline. Reject old tickets after a driver change or relay restart. Inject `FAULT` while a previous permit is live. Require immediate cancellation, normal neutral and no restart on fresh `NO_ECHO`. Drop, corrupt and delay the sole hit or `FAULT` on USB before the Pi sees it. Check just before and at 80 ms. A missing reply cancels the press and triggers normal braking without extending the 350 ms deadline. Reject late replies, reset filter history and clearance counts, preserve any already observed hard stop and require rearm. Check a hit on the polygon boundary. One clear, a duplicate, the other sensor and repeated velocity requests cannot release it. A hit between clears resets the count. With both sides tripped, clear them independently. No request from a previous gesture or restart may authorize a nonzero motor frame. |
   | [Moving joystick](#moving-joystick-regression) in `pi/test/test_manual_control.cpp` and `pi/test/test_system.py` | Replay the increasing press with a fake clock and 75 ms replies. Record whether any command passes during the increase and when the first matching reply permits motion after demand settles. With healthy inputs and an available writer, require a fresh matching command to pass once steady. Repeat with 25 ms replies and with a reply that reaches 100 ms at the write. Reject superseded and expired results, including after a decrease, Stop, release or direction change. Delay real Nav2 replies in the test harness and inspect the virtual UART. Only a current decision for this press and demand may produce a nonzero frame. |
   | Create `pi/test/test_system.py` and `pi/test/wall_fixture.yaml`. | Use separate Linux pseudo-terminals for relay, reader and wheel board. Check selected `DISTANCE` in metres, `NO_ECHO` as `+Inf`, correct frames and no publication for `FAULT`. Decode motor bytes independently and return checksum-valid feedback. Replay the empty aisle and mixed readings from the [1.5.3 experiment](#automated-verification). Inject one raw 0.50 m hit with a clear median. Drop that ROS update, then deliver two clears and a late positive decision before the next write. With live links, the next frame must still be `0xABCE`. Replay the two crossing timings above. A lone slowdown outlier must leave a steady median unchanged. Reject inconsistent status/width pairs. Run the early wall fixture and the provisional vehicle profile with their respective distance origins. Check full speed, a slow start, decreasing targets on one hold, a hard stop from either sonar and a new obstacle during normal braking. With both sonars healthy, pass both pivots and default reverse through blind spots. In reverse, verify −500 at full demand, hard braking for a hit on the path and normal braking for sensor expiry alone. Repeat the documented wall distances at 40% and 100%. Swap the two USB device roles at startup and verify that no nonzero motor frame was sent. During a hold, disconnect and restart the S3. With fresh wheel feedback, expect normal braking. Old replies and the old press must fail after reconnect. Also drop one sonar during a pivot, pause Nav2, and replay a delayed result after recovery. The cancelled hold must stay cancelled until a release and new press. Compare the brake headers on sensor and monitor loss with and without a simultaneous hazard. |
   | Sonar freshness in `pi/test/test_system.py` | Hold Forward on a clear path through the oldest-of-three median and a withheld first `NO_ECHO` with delayed USB and ROS delivery. Preserve the selected poll’s timestamp, including ties. Then freeze only one ROS feed with both raw sonars healthy. Check the last permitted request at 450 ms and zero at 450.001 ms. For `invalid source`, require ordinary neutral and a cancelled press. Contrast with a relevant `InnerStop` returning the same zero. An old obstacle event cannot turn a later unrelated fault into a hard stop. Delay a positive Nav2 reply past the 100 ms write deadline and confirm it cannot authorize movement. |
   | Driver liveness in `pi/test/test_system.py` | Freeze the phone on a clear path. At 250 ms from ticket issue, revoke motion. With fresh moving feedback require normal zeros only, then silence at reported standstill without a driver. Repeat with a pending hazard while a viewer sends Stop. Require hard zero and the same expiry for motion permission. Expire wheel feedback first and require immediate UART silence. Neither a ticket nor a returning connection restarts a cancelled hold. |
   | Braking after release in `pi/test/test_system.py` | Release Forward, return fresh moving feedback and introduce an obstacle. Expect normal neutral followed by hard zero. Repeat during driver loss, after prolonged zero requests and with a pre-release stationary report. Delay or omit the state event. A raw hazard still wins. During a slowing pivot distinguish an out-of-path fallback hit from a hit in the pivot envelope. Disable the monitor or a required zone at startup and during motion. Unknown protection inhibits drive and requests normal braking if moving. A concurrent hazard still requires hard braking. |
   | Restart and direction checks in `pi/test/test_manual_control.cpp` and `pi/test/test_system.py` | Replay the directional cases above. Hold through a stop longer than eight seconds. Reject an old ticket delivered after clearance, a release and second press made before clearance, and a press held through recovery. Require fresh standstill, neutral and a new checked press. Permit a fresh turn while Forward stays blocked. Repeat with a hit that blocks both pivots. A delayed or stale app display cannot override the Pi. |
   | Freewheel and wireless updates in the Pi and ESP32 tests | Request Freewheel during braking with one wheel at 8 RPM. Expect refusal and continued braking with fresh feedback. Reject nonzero demand, non-neutral output or echoes, and missing or stale feedback. At fresh standstill, require a new tap, then motor silence. Check bit 15 before and after acceptance, confirmation expiry, mismatched polls and connections, and feedback aged to 249 or 250 ms by transit. For both update paths, check refusal at 1,999 ms and eligibility at 2,000 ms of observed standstill, including in Freewheel. Interrupt the interval with motion or a feedback gap. Reject an old grant after completion, abort, disconnect or restart. Verify driving stays inhibited throughout the transfer. |
   | USB relay and status | Drop a viewer Stop, driver `hard-stop`, release or driver change separately between valid holds. Test a rapid re-press, corrupt record, queue loss and complete silence. A gap cancels motion and requests normal neutral unless a known hard stop is pending. Require automatic USB resynchronisation and rearm. Test a missed 100 ms poll, a late reply, mismatched session, driver change and cache expiry. Repeated status must never renew permission. A fresh reply cannot restart a cancelled press. |
   | Phone and native Bluetooth regressions | Check incompatible versions, the longest status over Wi-Fi and BLE and the full characteristic read. An older page can Stop and cannot authorize motion. Exercise the Swift sender with a busy peripheral, rapid release and re-press, ordinary `stop`, explicit `hard-stop` and reconnect. Verify viewer Stop, driver-only hard-stop, correct zero headers, critical ordering, discarded old holds and a fresh gesture on recovery. |
   | Pi UART writer and simulated wheel receiver | Inject busy, short, late and reconnected writes into the production writer. Model UART idle boundaries. A partial eight-byte command and two frames joined without an idle gap cannot count as a neutral. Check that obsolete motion is discarded, a pending hard stop keeps priority with fresh feedback and a complete eligible neutral precedes rearming. Compare a late neutral before the watchdog with uninterrupted silence against the [distance budget](#stopping-distance-budget). |
   | Extend [shared-page browser tests](../../esp32/test/web/control.cjs). | Keep direct-mode regressions. In assisted mode over Wi-Fi and BLE, check one-axis controls, a blocked stick direction with Reverse available whenever its own checks pass, disabled pivots, persistent reasons, stale status and second-finger Stop. Verify zero demand while held, release while disabled, an already lifted finger, and no restart on a slide or re-enable. Keep Freewheel requested versus confirmed. Capture and inspect the mobile states automatically. |

8. **Document both installations and the evidence.** Create `pi/README.md` with the Docker build, `./pi/test/run.sh`, the headless `ros2 launch ball_pit_assist assist.launch.py` command, separate mappings for the drive relay, S3 reader and wheel board, a link to the reader’s own wiring and flashing guide, and rollback to the separate direct-drive installation. Identify the required milestone 3 `BALL_PIT_USART` image, its guarded uploader and the configured Pi 5 UART. Milestone 7 handles evidence of the image actually installed. The feedback frame has no firmware version. The Pi 5's default primary UART is on the debug header. Document crossed 3.3 V motor data lines and common ground, with the harness's 15 V conductor isolated from Pi I/O. Update the [ESP32 README](../../esp32/README.md) with the build profiles and relay protocol, the [app README](../../app/README.md) with assisted controls and refusal messages, and the [project README](../../README.md) with the Pi runbook link. All software checks are automated. Hardware observations are optional and do not gate delivery. [Raspberry Pi UART configuration](https://www.raspberrypi.com/documentation/computers/configuration.html#configure-uarts)

   **Evidence available before implementation.** The [1.5.3 replay](#automated-verification) covers no-return handling. Two earlier experiments ran stock Nav2 1.3.14 on ARM64. With a one-second stop-publication timeout, the monitor sent **no velocity replies to 12 subsequent requests** while the obstacle remained. On clearance it accepted the old hold. When an obstacle appeared after a prolonged zero request, Nav2 emitted a stop event without another velocity reply. With the provisional asymmetric footprint, simulated walls **3.50, 2.45 and 2.00 m** ahead of the step yielded **2.50, 2.175 and 0 km/h** targets. The production relay, reader, Pi writer and fault suite remain planned work.

## EGM review decisions

The original review closed on 13 December 2026 with all 14 findings accepted as revised. The IDs below belong to that review. The later round 1 review uses separate R1 identifiers. Its USB decisions and the [braking rule](#what-the-pi-sends-to-the-wheels) are incorporated here. The [joystick proposal R1-M1](#moving-joystick-regression) remains open.

| Finding | Agreed outcome |
|---|---|
| B1 | [Preserve one raw stop-zone hit](#what-the-filter-does) through the next eligible wheel write. |
| B2 | [Track the selected driver’s liveness](#from-the-drivers-hand-to-nav2) independently of permission to move. |
| B3 | [Block affected directions](#which-directions-are-blocked) and require a release and fresh press after an obstacle stop. |
| M1 | [Time raw and filtered readings separately](#sonar-freshness) from their original polls. |
| M2 | [Continue obstacle checks through braking](#obstacle-checks-after-release) and require the monitor and both zones to be enabled. |
| M3 | Keep the [four-second lookahead](#alternatives-considered) across the slider range and cover the direct stop at low speed. |
| M4 | [Check standstill at the Pi](#freewheel-and-wireless-updates) and grant each wireless update separately. |
| M5 | Share one bounded USB format and preserve the [phone protocol and telemetry](#detailed-implementation-plan). |
| M6 | Order release and both stop commands in the [native Bluetooth sender](#detailed-implementation-plan). |
| M7 | Recover from incomplete [wheel writes](#detailed-implementation-plan) with fresh checks and a complete neutral before rearming. |
| M8 | Keep [supervised reverse](#the-problem) enabled. Review rear coverage, clearance and installed firmware evidence in milestone 7. |
| N1 | Distinguish phone and bench stops, label distance origins and separate [observed commands from planned tests](#automated-verification). |
| N2 | Add the [moving joystick regression](#moving-joystick-regression). Only a current decision can authorize a nonzero motor frame. |
| N3 | Keep [sensor expansion and autonomous handover](#non-goals) in milestones 7 and 11. |
