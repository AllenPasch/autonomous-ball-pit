# Milestone 5 — Sonar assistance for manual driving

**Author** Ball pit build team · **Approved** 9 December 2026 · **Revised** 14 December 2026

## Overview

In Milestone 5 a person will drive, and the Raspberry Pi will check each request locally without a map. The drive ESP32 will relay phone input over USB. A separate ESP32-S3 will read two front HC-SR04 sonars on a second USB link. [One stock Nav2 1.5.3 Collision Monitor](#velocity-polygons) sets the approach speed. In parallel, the Pi checks each raw echo against the path the vehicle is travelling and can veto motion. Only the Pi will send motor commands to the wheel board. [Control paths](../safety-plan/README.md#who-can-command-the-wheels) · [Nav2 Collision Monitor](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/)

| What the driver encounters while holding Forward | What the pit should do |
|---|---|
| Both sensors report a fresh `DISTANCE` or `NO_ECHO` and no obstacle limits Forward, with no pending stop | Allow the requested speed up to **2.5 km/h**, including when part of the path lies outside the beams. |
| An obstacle is getting closer, with room to continue | Hold Forward to approach gradually. Nav2 uses a [two-second prediction](#forward-approach) at every slider setting. The independent check keeps watching the previous path as the wheels slow. |
| Either sonar detects an obstacle in the Forward stop zone | One raw hit requests hard braking and cancels the press. Show **Obstacle ahead · Forward blocked**. After stopping, the driver can choose a permitted turn with a new press. Forward needs two consecutive clear readings from each sonar that tripped, a release and a new press. |
| A sonar fails, the driver link breaks or a required Nav2 check fails | Cancel the press and request **normal braking**. Keep an existing hard stop. Recovery alone cannot restart the pit. |

**Brake normally when permission to drive ends. Brake hard only for an immediate hazard or an explicit hard-stop command.** The Pi keeps looking for obstacles while the pit slows. A new hazard takes priority over a normal stop. The motor board has an independent serial watchdog. Either physical button must cut traction power independently. [Brake selection](#what-the-pi-sends-to-the-wheels) · [Stopping rules](../safety-plan/stopping-and-tests.md)

## The problem

A driver should be able to hold Forward and ease toward a wall. A fixed stop zone sized for full speed and loss of the motor link cuts off gradual slowing even at a crawl. Use the [independent raw check](#stopping-distance-budget) to vary the protected distance with motion. Holding full Forward alone must never keep selecting a full-speed zone after the pit has slowed. At 2.5 km/h the pit travels about 7 cm per 100 ms of delay. Once braking starts, the wheel model adds about **0.87 m normally** or **0.67 m under hard braking**. Loaded stopping distances remain unverified.

Milestone 5 allows supervised manual driving through the two front sonars’ blind spots. Straight reverse is enabled by default up to **0.5 km/h**. The Pi checks Forward, Reverse and both pivots against known obstacles in their respective paths. Both required sonars and the ordinary driving permissions must be healthy. The attending supervisor watches the whole travel path, including inside the beams and behind the pit during reverse. A leg can cross between pings. A far echo can miss someone closer, and an empty aisle or a missed target can both give `NO_ECHO`. [Milestone 7 vehicle evidence](../safety-plan/stopping-and-tests.md#milestone-7-vehicle-evidence)

## Goals

**Run the Pi and Nav2 checks in ARM64 Docker and the native Swift tests on macOS.** The dated [experiments](#completed-experiments) inform the design. Team-run tests and hardware measurements are optional and never gate implementation or delivery.

- **Test environment.** Run Nav2 1.5.3 Collision Monitor in ARM64 Docker on the laptop. Use the same Ubuntu 26.04 and ROS 2 Lyrical environment as the Raspberry Pi 5 (4 GB) target. Simulate both sonars, driver commands and wheel-board replies. Keep simulated devices and their launch tools out of the Pi production image. [ROS 2 Lyrical platforms](https://discourse.openrobotics.org/t/ros-2-lyrical-luth-released/55021)
- **Preserve gradual approach.** Reject any proposed change that fails even one [required speed](#forward-approach), stops the gradual wall replay early, requires a new press during the approach or turns its normal finish into a hard stop. Keep the sudden-obstacle tests independent. A real hazard always overrides a speed target.
- **Automated driving and braking tests.** In Docker, exercise full speed in an empty aisle with two fresh `NO_ECHO` results, a slow start from rest and gradual slowing at the 1 km/h startup setting. At the simulated wheel board, check that one close echo on either sonar sends the hard-stop frame even when its median is clear and a normal release sends neutral. Check that a fresh turn can pass while Forward stays blocked. Two clear readings from the affected sensor still require a fresh press for Forward. Verify that the driver receives the reason for a refusal and that it is available beside their entry when the supervisor list is fitted.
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
        ranges[Sonar results] -->|Raw and median per sonar| monitor[One Nav2 Collision Monitor]
        ranges -->|Each raw echo and fault| check[Independent obstacle check]
        gate[Manual control] -->|Stamped request| monitor
        monitor -->|Checked speed and state| gate
        gate -->|Motion and wheel feedback| check
        check -->|Block or brake| gate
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

**One assisted press.** Touching the stick at centre can start a gesture. After a nonzero request, returning to centre ends permission to move. Crossing straight from Forward to Reverse or vice versa between samples counts as centring. Brake normally on a clear path. Keep reporting a held zero until the finger lifts. Reject new movement presses during this stop, even if the driver holds one through standstill. [Restart after cancellation](#obstacle-checks-after-release) requires a released sample and a fresh checked press. Stop stays available throughout.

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

Nav2 selects [directional polygons](#velocity-polygons) from the incoming request. Independently, the Pi checks each raw sonar arc against **each direction**, including the boundary. Keep protecting the [path still in motion](#stopping-distance-budget) while a request slows or ends.

| Movement | Area to protect through stopping |
|---|---|
| Forward | Padded front, step and projecting corners. The independent check extends protection as speed increases. |
| Left or right pivot | Both ends swing around the axle. Start with one conservative envelope around the full turning circle for both pivots. A left echo alone cannot establish that turning right is clear. |
| Reverse (enabled) | Check the rearward path of the padded body. With the front pair alone, the supervisor watches the rear blind spot. Milestone 7 addresses rear protection, coverage and clearance. |

A hit can block several directions. Finish braking before changing direction after an obstacle stop. Reassess the zones while stationary so a clear turn can become available while Forward stays blocked. A slowdown alone leaves the controls active.

#### What the filter does

| Observation | Decision |
|---|---|
| One raw hit in a stop zone | Immediately block the affected directions. If the hit threatens the requested movement or the path the pit is still travelling, cancel the press and revoke permission. Send every valid raw range to the monitor, including this hit. A clear median, dropped ROS message or delayed positive decision cannot cancel the pending hard brake. |
| Valid gradual-approach input | Feed `Body` both the newest raw reading and the rolling median of the last three valid readings from each sonar. A nearer echo can slow the pit immediately. The median can keep an obstacle in view during a brief gap. |
| A triggered sensor reports clear for a direction | Require **two consecutive** fresh polls from that sensor outside that direction’s zone. A new hit resets its count. All sensors that blocked the direction must clear independently. A farther distance can still limit speed. |
| A previously reported obstacle disappears | Require two consecutive `NO_ECHO` results from that sensor before replacing its finite report with `+Inf`. A fault or data gap breaks the sequence. |
| A fault, stale sensor or missing current reader reply at 80 ms | Cancel the press, inhibit all directions and apply the [braking rule](#what-the-pi-sends-to-the-wheels). Discard that sensor’s filter history and clear counts. Preserve outstanding obstacle blocks. |

Only distinct, valid physical samples count. Neither a repeated velocity request nor another sensor’s poll can supply the second clear reading. A sensor can clear a pivot while still blocking Forward. Clearance alone never restarts the pit.

#### Sonar freshness

The monitor accepts each raw and filtered ROS reading for **450 ms** from the original return recorded by the Pi. A median carries the return time of the poll that supplied its value. Use the newest matching poll in a tie. A held output keeps its timestamp. The Pi acts immediately on a raw hit in the movement’s stop zone or a reported `FAULT`. It separately expires a raw input **350 ms** from the start of that sensor’s last valid poll. Independently, if the current USB poll has no valid matching reply by **80 ms** from its start, fail that sensor immediately. A later reply cannot refresh either reading. [Nav2 source age check](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/source.cpp#L165-L180) · [ROS Range timestamp](https://github.com/ros2/common_interfaces/blob/lyrical/sensor_msgs/msg/Range.msg)

| With 80 ms between polls of the same sonar | Maximum age budgeted from the contributing poll’s start |
|---|---:|
| The oldest of three is the median while the fourth poll waits 38 ms for its echo | 3 × 80 + 38 = **278 ms** |
| The first `NO_ECHO` that would clear a finite report is withheld for one more poll | 4 × 80 = **320 ms** to the next publishable poll’s start |
| Allow 80 ms for that final poll and USB reply, including the echo, and **50 ms** shared across scheduling and ROS delivery | 320 + 80 + 50 = **450 ms** |

At 2.5 km/h the pit travels about **5.6 cm** per nominal revisit. The 50 ms margin is provisional. Allow for travel since the original measurement when [sizing zones](#stopping-distance-budget). A fresh velocity reply does not refresh the distance.

### What the Pi sends to the wheels

**Brake normally when driving is no longer authorised.** A hard stop is reserved for an immediate hazard, including an obstacle stop from Nav2, or a valid explicit `hard-stop`. Avoid abrupt braking for standing riders when the only evidence is a fault. A new hazard can escalate a normal stop. No release, fault, clearance or new command can downgrade a pending or active hard stop before standstill.

| What the Pi observes | Motor output |
|---|---|
| Immediate hazard on the requested path or the path still being travelled, or explicit driver `hard-stop` | Cancel the press. At the next eligible write send **hard zero** (`0xABCE`, steer and speed zero). Preserve it even if the obstacle clears before that write. |
| Release, centring after movement demand, ordinary Stop, driver expiry or change, relay loss or lost ordering | Revoke movement. Send **normal neutral** (`0xABCD`, steer and speed zero) while the Pi can still command the wheels. |
| Missing, stale or faulty sensing, unavailable required Nav2 protection, an unanswered movement check at its deadline, or a zero movement result without evidence of a hazard | Cancel the affected press and use **normal neutral**. Inhibit all directions on loss of required protection. At startup withhold motion until ready. |
| Same live press waiting for a matching movement decision, prior approval unusable | Send **normal neutral** at every eligible write. Keep checking the latest demand and protecting the previous path. A new valid approval may interrupt this braking. |
| Current, permitted motion | Use Nav2’s checked target only if the independent check permits it. A `Finish` zero cancels the press and requests normal neutral unless a hard stop has priority. Round toward zero. At full command, forward is +1000, reverse −500, left pivot −1000 steer and right pivot +1000 steer. Positive ROS yaw means left. |
| Wheel feedback expires, motor link fails, Pi restarts or Freewheel takes effect | **No motor writes**, even neutral. A powered board independently starts or continues its hard stop after nominally 805 ms without a valid frame. Freewheel entry requires reported standstill. Physical stops cut traction power and the chassis may coast. |

**Waiting for Nav2.** An expired or superseded approval cannot carry movement across a gap. The neutral written by the Pi during that gap leaves the same press active. Only a fresh positive decision for the same driver session, uncancelled press, direction and current demand may resume motion before standstill. A change of magnitude alone never requests hard braking. A missed movement deadline, release, centring, Stop, fault or hazard cancels the press. [Example at 75 ms](#moving-joystick-regression)

**Losing the driver connection.** With fresh wheel feedback and a working Pi, losing the driver permits only braking frames until reported standstill, then silence while the driver remains absent. Never extend a ticket or replay movement to do this. Expired wheel feedback ends even these writes. This changes assisted operation only. The [direct ESP32 installation](../milestone-3/wheel-limits-and-timeout.md#overview) goes silent on either expiry.

#### Obstacle checks after release

Keep checking the path the pit is still travelling during every powered stop, including after a lost phone connection. Subscribe to the monitor’s `/manual/state`. After cancellation, send stamped zero requests on the existing loop while braking. During a temporary gap on a live press, keep checking the latest movement request instead. Act immediately on **one raw hit** in the relevant zone, independently of ROS delivery. A new Nav2 obstacle `STOP` for that path also requests hard braking, even if the velocity topic is already quiet.

Nav2 1.5.3 returns zero for both an [invalid source](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L413-L427) and a [stop polygon hit](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L510-L521). It [publishes state on polygon changes](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L488-L494) and [omits a request stamp](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L628-L635). Treat `invalid source` as a fault. A zero reply to a zero request is expected. For an unexplained zero on a movement request, brake normally without waiting for state. Never pair a cached event with a later reply. Escalate on current obstacle evidence, including a relevant `InnerStop` event. Zero selects the stationary polygon. During a slowing pivot or reverse, keep using the existing direction check to decide whether a stationary-zone hit also threatens the previous path.

After cancellation, keep checking the previous path until the outgoing command is zero and the wheels [report standstill](#confirming-wheel-state). If feedback expires first, inhibit driving and stop all writes.

After cancellation, discard early presses. Require recovery, reported standstill and clearance for the chosen direction. Then require a release on a ticket issued after those conditions were met, a complete neutral submission and a new checked press. A centred stick under a finger still counts as held. A finger already up supplies released samples automatically.

A movement decision expires **100 ms** after the original request. Recheck that deadline, both raw-sonar deadlines and the current press at each write using the Pi’s monotonic clock. Send one eight-byte frame at a time at 115200 baud, at least 20 ms apart. Discard buffered data of unknown age after a reset or scheduling gap. Pass speed reductions to the wheel firmware, which enforces acceleration and both braking profiles. [Motor UART and feedback](../milestone-3/wheel-limits-and-timeout.md#motor-uart-commands)

#### Confirming wheel state

Use one rule for startup neutral, a brake request and Freewheel. The [18-byte report](../../esp32/lib/ballpit/src/hover_protocol.h) has no board timestamp or command ID. A successful write proves submission only.

1. Begin once at the first complete neutral or brake submission for the operation, or when the Pi accepts Freewheel. Discard old queued bytes and reset any partial report. Repeating the same command does not restart this check. Never delay a brake to collect evidence.
2. The direct Pi-to-wheel UART model assumes at most one older report still in flight after draining. Ignore the first complete valid report for confirmation. Require a later fresh report from a separate receive drain, with a conservative sample time after the request. Separate reads alone cannot establish that bound.
3. For reported standstill, require neutral steer and speed echoes and both measured speeds zero. For Freewheel, require the release bit. Reuse [WheelFeedback](../../esp32/lib/ballpit/src/motion.h). If timing or backlog is uncertain, leave confirmation unknown. Keep checking hazards and honour any evidence of motion throughout. Discarding data never extends the **250 ms** freshness deadline.

#### Forward approach

**Required for every revision.** Hold full Forward (2.5 km/h) with healthy inputs. For a stationary wall, measure the clear gap from the padded step. Require each speed below on `/manual/checked` before UART rounding, within ±0.0005 km/h. Run each case with both sonars seeing the wall and with each alone while the other reports fresh `NO_ECHO`. No obstacle stop may mask a failed case.

| Wall ahead of padded step | Straight sonar range | Nav2 target |
|---:|---:|---:|
| 2.00 m | 2.15 m | 2.500 km/h |
| 1.00 m | 1.15 m | 1.775 km/h |
| 0.50 m | 0.65 m | 0.875 km/h |
| 0.10 m | 0.25 m | 0.175 km/h |

Use [Nav2 approach](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L571-L584) with `time_before_collision: 2.0` and `simulation_time_step: 0.02`. Nav2 supplies the speed. The Pi may veto it but must never compute a substitute approach curve.

**Also require a continuous approach.** Start 3.50 m from the wall at steady full speed. Hold Forward once. With the independent check active, slow gradually, keep moving at 10 cm, then brake normally to rest short of the wall. Reject an early zero, a hard stop, contact or a second press. The table tests fixed readings. During travel, polling and the wheel ramp can make the latest command and wheel speed differ from those values.

**Review rule.** Decline proposals that break either test, including changes to filtering, geometry, firmware or timings. Preserve the independent hazard tests too. If a change cannot satisfy both, record the conflict instead of weakening either requirement.

#### Velocity polygons

Use **one stock Collision Monitor**. In [Nav2 1.5.3](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L458-L483), all polygons see the original command. Even after `approach` slows the pit, a held full Forward request selects the fast band in a command-based stop polygon. Keep the longer forward bands in the independent check.

| Polygon in evaluation order | [Sonar inputs](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/polygon.cpp#L468-L482) | Action in the wall replay |
|---|---|---|
| `InnerStop` | Both raw streams | Directional `velocity_polygon` with `stop`. A forward hit within the 6 cm inner zone requests hard braking. |
| `Finish` | Both raw streams | Directional [`limit`](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L533-L557) with a zero linear limit at 9.5 cm ahead. Request normal neutral unless a hazard has priority. |
| `Body` | Both raw and both median streams | Apply the two-second `approach` to the padded outline. One close return can reduce speed before a median changes. |

**Simulation only.** In the [wall replay](../../pi/test/wall_replay.py), Nav2 permits motion at 10 cm, requests normal zero at 9 cm and signals `STOP` at 5 cm. The Pi’s independent raw check uses five forward bands. At 0, 0.10, 0.20, 0.40 and 0.60 m/s the protected distance becomes 6, 12, 25, 50 and 82 cm respectively. Use the larger area at a shared boundary. The short inner zone alone cannot protect a fast vehicle.

| Same obstacle, different motion | Nav2 result | Independent check and motor decision |
|---|---|---|
| Gradual approach, wall 50 cm ahead, wheels already slow | 0.875 km/h | Permit that command when the applicable raw zone is clear. |
| Obstacle appears 50 cm ahead at full speed, median still clear | 0.875 km/h | The raw hit is inside 82 cm. Cancel the press and request hard zero immediately. |
| Driver releases while still moving quickly toward the obstacle | Zero | Keep protecting the previous path. A relevant hit still requests hard zero. |

#### Stopping distance budget

**Commands and motion can differ.** A smaller Nav2 command can arrive while the wheels are still moving quickly. Releasing Forward selects the stationary polygon immediately. The [raw hit check](#what-the-filter-does) must run independently of Nav2 through braking.

- Check each raw return immediately against motion already under way. Do not wait for a ROS reply. Before every motor write, protect the union of the paths for the Nav2-checked candidate, the last transmitted motion and fresh wheel feedback. For straight travel, use the largest corresponding zone. The driver’s unmodified slider demand does not select this zone. Keep the previous area until fresh feedback supports a smaller one. A zero command alone cannot clear it.
- A single relevant raw hit or obstacle `STOP` still takes priority over a positive reply or normal zero. Follow the [existing fault rules](#what-the-pi-sends-to-the-wheels) on missing evidence. The Pi enforces permissions, remembers hits and chooses the brake. It does not predict wheel travel or calculate another approach speed.
- [Size the vehicle’s zones](https://docs.nav2.org/lyrical/tutorials/general_tutorials/using_collision_monitor/using_collision_monitor/) for the upper speed in each band, sensing and command delays, the loaded stopping distance and clearance. Include travel since the contributing poll. A late median or wheel report can underestimate closing speed. Keep motor-link loss as a separate case.

**Motor link fault.** Keep the existing 805 ms watchdog and wheel firmware unchanged. Check sustained UART silence and a neutral arriving just before expiry separately. Silence invokes the firmware’s hard stop. Late neutral can reset the watchdog and start a longer normal stop. At 2.5 km/h an extra 805 ms of uninterrupted travel alone adds about 56 cm. This is a risk during loss of control, separate from the healthy approach curve. A busy link can also delay a write. Never deliberately wait for the watchdog.

**Physical limits.** The close-wall fixture assumes a stationary wall, known motion and an unobstructed gap. Its 6 cm test margin cannot stand in for pedestrian clearance. The two sonars cannot identify a wall or exclude a person between beams. Keep the 0.50 m provisional allowance for people and unknown obstacles separate from the wall replay. Loaded braking, coverage, response delays and clearance around people remain unverified. [Stopping with riders](../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

#### Freewheel and wireless updates

The Pi owns the motor UART and decides when the wheels report standstill. Reuse the [direct ESP32 checks](../../esp32/src/main.cpp) and [wheel feedback helpers](../../esp32/lib/ballpit/src/motion.h) in both builds.

- **Freewheel.** Require confirmed standstill after any startup or braking operation, zero driver demand, neutral motor output and fresh feedback with neutral steer and speed echoes and both measured speeds at zero (`stillFor(now, 0)`). If a wheel still reports motion, refuse Freewheel and continue the applicable braking while wheel feedback is fresh. Missing or stale feedback refuses entry and the existing link-loss rule silences the UART. Never queue a refused request.
- **After acceptance.** Cancel drive permission, stop sending motor frames and keep reading feedback. Apply the [confirmation rule](#confirming-wheel-state) and check bit 15 with `releasedSince`. Show **Freewheel requested** until the phone also has fresh confirmation. Only then show **Freewheel on**. On lost evidence revert to **requested**. Exiting requires the usual release, neutral and fresh press.
- **Wireless updates.** Both the browser updater and ArduinoOTA require two continuous seconds of reported standstill, even in Freewheel. Count only qualifying evidence with `stillFor(now, IDLE_MS)`. Reset the interval on nonzero demand or output, a non-neutral echo, wheel movement or a feedback gap. The Pi inhibits driving before granting the current transfer and keeps it inhibited throughout. Completion, abort, disconnect or restart invalidates the grant. A retry needs a new grant. Driving requires the usual rearm sequence.

### Automated verification

**Planned integration suite.** The Pi application, Nav2 configuration and launch will live in `pi/`, the S3 reader and its tests in `sonar/`, and the phone relay and shared control page in `esp32/`. Both Docker images will use ARM64 Ubuntu 26.04, ROS 2 Lyrical and Nav2 1.5.3. Only the test image will include simulated devices connected through virtual serial ports. [Production and test builds](#detailed-implementation-plan) · [ESP32 control code](../../esp32/src/main.cpp) · [Wheel frame codec](../../esp32/lib/ballpit/src/hover_protocol.h)

At the simulated motor UART, distinguish **normal zero**, **hard zero**, **permitted nonzero** and **no bytes**. Check both header and axes. Lost driver input with a working motor link and lost wheel feedback have different expected outputs. Report submitted commands and wheel feedback separately. Neither measures chassis travel.

#### Completed experiments

**Early wall comparison, 8 December.** In an offline 4 GB ARM64 Ubuntu 24.04 container, Nav2 1.3.14 used a 2.5 km/h Forward request and two-second lookahead. Both runs used the same sonar inputs. The second added a 0.75 m inner zone. The sonar faces were flush with the simulated front edge. These are monitor targets.

| Wall ahead of the simulated front edge | `approach` alone | `approach` with inner `stop` |
|---|---:|---:|
| 2.00 m | 2.500 km/h | 2.500 km/h |
| 1.00 m | 1.775 km/h | 1.775 km/h |
| 0.50 m | 0.875 km/h | **0 km/h** |
| 0.10 m | 0.175 km/h | **0 km/h** |

With the inner zone, the additional 1.20 and 0.85 m readings produced 2.13 and 1.50 km/h at the recorded precision. At 0.50 m either sonar triggered `STOP`. Release outside the zone produced zero without a stop event. A missing, stale or out-of-range reading inhibited motion in that fixture. Nav2 accepted a held request again after clearance. The Pi must enforce the fresh-press rule.

With two healthy simulated front sonars, that monitor passed Forward, both pivots and Reverse. When one sensor stopped reporting during a pivot, the monitor returned zero rotation and zero forward speed.

**Bridge, 8 December.** Nav2 1.3.14 preserved request timestamps in the same early setup. A temporary bridge used the wheel codec. The virtual UART confirmed full speed on a clear path, the table’s 1 m target, ordinary neutral on release and a hard-brake frame at 0.50 m. An obstacle introduced during release also produced a hard-brake frame.

**Prolonged stop, 9 December.** In offline ARM64 Nav2 1.3.14 with a one-second stop-publication timeout, the monitor sent **no velocity replies to 12 subsequent requests** while an obstacle remained. On clearance it accepted the old hold. An obstacle appearing after prolonged zero requests produced a stop event without another velocity reply. The planned eight-second setting is separate.

**One monitor, 14 December.** In offline 4 GB ARM64 Docker, Nav2 1.5.3 with an 82 cm command-selected forward `STOP` returned 2.500, 1.775, **0** and **0** km/h. The [single-monitor replay](../../pi/test/wall_replay.py) with the shorter inner zone passed all [four required targets](#forward-approach) with either sonar alone or both. At 1 km/h input it returned 1.00, 1.00, 0.88 and 0.17 km/h. A new raw hit at 80 cm with a clear median reduced the command to 1.425 km/h. Feeding only the median to `Body` left the command at 2.500 km/h.

**Continuous Forward model, 14 December.** The replay combined one stock monitor, a simulated independent veto and the unchanged Milestone 3 limiter. It began at steady speed 3.50 m from a stationary wall. With alternating 40 ms polls, per-sensor medians of three, raw echoes and 20 ms command steps, the full Forward wheel targets at the four marks were **2.490, 2.229, 1.170 and 0.215 km/h**. `Finish` requested normal zero about 9.6 cm ahead. The model stopped about 7.3 cm from the wall without `STOP`. At the 1 km/h startup setting the model also stopped normally, about 7.1 cm away. This assumes ideal tracking of wheel targets and excludes real UART, feedback errors and loaded chassis dynamics.

**Sudden obstacle, 14 December.** At full speed, a new obstacle 80 cm ahead produced a positive Nav2 command. With no independent veto the model reached it with a wheel target of about **0.79 km/h**. With the veto active, the first echo triggered hard braking and the model stopped **12.6 cm short**. At 50 cm the first echo also triggered hard braking, but the model reached the obstacle before stopping. These tests assume immediate detection and ideal tracking. They establish neither physical clearance nor loaded stopping distance.

**Earlier comparison.** The old 4 s / 2.40 m profile returned zero at all four distances. The previous simulation used a separate Pi prediction 0.41 s ahead to obtain 2.490, 1.768, 0.877 and 0.171 km/h in motion. Those results belong to the superseded controller.

**Earlier wall experiments.** The provisional vehicle profile puts the sonar faces 0.15 m behind the step. Subtract that from a straight-ahead range for clearance from the step. Earlier experiments retain their original zone sizes.

**Asymmetric footprint, 9 December.** In the ARM64 Nav2 1.3.14 replay, simulated walls 3.50, 2.45 and 2.00 m ahead of the step yielded 2.500, 2.175 and 0.000 km/h respectively.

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

**Sonar timeout replay, 12 December.** In the 4 GB ARM64 Nav2 1.5.3 container, the 38 ms wait passed at both 350 and 450 ms. With one withheld `NO_ECHO`, 32 ms of accumulated polling delay, a 79 ms final poll and a further 18 ms to Nav2, a 350 ms limit returned zero on 5 of 25 clear-path requests. At 450 ms all 25 passed. These were Nav2 outputs with simulated timing.

**Controlled clock, 13 December.** In isolated ARM64 Nav2 1.5.3 with a fixed ROS clock, the test varied one sonar’s age at a time on a clear path. The monitor passed 2.5 km/h at 449.999 and 450.000 ms and returned zero at 450.001 ms. All 18 checks matched. With a running clock, staging a reading at 449.999 ms gave mixed results by the time the monitor checked it.

**Filter replay, 10 December.** With a temporary filter model feeding the same Nav2 build, one 2.60 m reading from the sensor face after an empty aisle left the target at 2.50 km/h. A second reduced it to 2.175 km/h. One 0.50 m hit requested zero immediately. After two clear samples Nav2 permitted motion, while the model still refused the cancelled press. This checks the decision rules with simulated inputs. The production S3 reader and Pi controller remain planned work.

**A single close reading can disappear.** In the earlier replay, a check with a 0.50 m range from the sensor face returned zero. When the same sensor reported `+Inf` 130 ms after the close reading and both updates arrived between checks, the next check returned **2.50 km/h** without a stop event. The monitor preserved request timestamps and accepted the old hold after clearance. The Pi must preserve a pending stop across `NO_ECHO` and cancel the press. This replay exercised ROS inputs and Nav2 outputs only.

**Why one reading matters.** In a [recorded 6 km/h walk](https://pmc.ncbi.nlm.nih.gov/articles/PMC13187353/) ([G10, trial n04](https://osf.io/n86g7/), crossing at 6.96 m), the legs overlapped one modelled beam at 23–126 ms and 263–384 ms. In the model that sensor fires at 40, 120, 200, 280 and 360 ms. The first hit at **40 ms** requests a stop. The gap at 200 ms supplies only one clear before the other leg resets the count. Clears at 440 and 520 ms remove that sensor’s veto.

Shift the walk 40 ms later and only the 120 and 360 ms pings hit. A median alone would discard both. Across 1,800 placements and 130 timing offsets each, the raw rule saw at least one hit in all 234,000 simulated crossings. Median-only stopping missed 13,942. These are geometric opportunities for **one** stationary sonar 30 cm high, with a 15° full cone, a 0.50 m crossing distance and [11.3 cm modelled calf diameter](https://onlinelibrary.wiley.com/doi/full/10.1002/jcsm.13286). Actual echo reliability and false-stop frequency at 40C3 are unknown.

**Wall reproduction, 13 December.** The ARM64 Nav2 1.5.3 replay reproduced the early comparison table and the revised Forward targets using the [simulation inputs in step 4](#detailed-implementation-plan). The original 8 December prediction settings are unconfirmed. At 2.45 m ahead of the step the default 0.1 s prediction step returned 2.125 km/h. The 0.02 s step reproduced the revised target.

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

**Expected writes with 75 ms replies.** Use a 20 ms writer aligned to zero with an idle UART. At each tie, process the input and reply before the write. Continue issuing checks while holding 100%.

| Time | Decision | Expected wheel output |
|---|---|---|
| Before 300 ms | No matching approval | Normal neutral at every eligible write |
| 300 and 320 ms | The reply to the 225 ms request is current | Forward |
| 340 and 360 ms | The old approval expired at 325 ms. The 300 ms request is still in time. | Normal neutral, same press live |
| 380 ms | The matching reply arrived at 375 ms and expires at 400 ms | Forward on the same press if all checks still pass |

The [controller tests](#detailed-implementation-plan) must check the actual request stamp, press and demand at the wheel write. A reply arriving at its 100 ms deadline is too late. Cancel the press and require rearming. Actual Pi latency and vehicle response time remain unmeasured.

## Alternatives Considered

| Alternative | Milestone 5 decision | Why |
|---|---|---|
| Put a fixed speed cap in each distance band | Use Nav2 `approach` outside the inner stop zone | A fixed cap is easy to explain but applies equally at both edges of a band. With `approach`, the allowed speed falls as predicted time to contact shrinks. The driver can still ease toward a wall from rest. [Nav2 collision models](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/) |
| Keep a four-second lookahead and a full-speed stop zone at every speed | Use the [two-second approach](#forward-approach) across the slider range. Check motor-link failures separately. | The old fixed zone returned zero at all four reference distances. Even the 1 km/h startup setting should support gradual slowing. |
| Chain two monitors or add a Pi speed predictor | Use [one monitor plus the independent raw check](#velocity-polygons) | Both monitor layouts can meet the table. Chaining adds a ROS hop and another lifecycle, and a reduced target can still be lower than wheel speed. The Pi already needs to protect motion through braking. Nav2 alone computes the approach speed. |
| Treat every missing echo as clear or every missing echo as a failure | Recognise only a completed no-return pulse | An empty aisle can remain passable, while a disconnected Echo wire or stuck pin inhibits motion. |
| Use only the median or wait for two Nav2 checks before braking | Send both raw and median readings to `Body`. Stop on one raw hit in the protected area and require two fresh clears. | A median can erase a passing leg. Repeated commands can reuse one echo. A spurious near return can slow the pit, but waiting can miss a person. |
| Use `approach` alone | Keep the inner stop and the independent obstacle check | A sudden obstruction can be too close for gradual slowing. The wheel ramp can still be near full speed when Nav2 issues a low target. |
| Brake hard for every fault or zero reply | Use [normal braking by default](#what-the-pi-sends-to-the-wheels). Reserve hard braking for a detected hazard or explicit request. | A fault can hide an obstacle. Keep checking stopping room during normal braking. Treating every fault as a collision would subject standing riders to unnecessary hard stops. |
| Disable every direction for any obstacle | Block the movements whose paths are obstructed | With a single front zone, even a turn away from a wall could be refused. Allow a new, checked movement after stopping. The two front beams can still leave both turns blocked. [Directional replay](#automated-verification) |
| Resume a held movement when the stop zone clears | Require a fresh press after an obstacle stop. | In Docker, Nav2 accepted the held Forward request as soon as the zone cleared. The Pi cancels that manual press so a briefly clear reading cannot restart it. A slowdown can continue on the same press. [Driving and braking tests](#goals) |
| Keep the ESP32 connected directly to the wheels for manual fallback | Keep direct drive as the separate milestones 2–4 installation | That wiring works for basic manual control. In the assisted build it would give a command a path around a Pi refusal. The ESP32 relays the driver's request and only the Pi writes to the wheels. [Controller roles](../safety-plan/README.md#who-can-command-the-wheels) |
| Fit the C1 lidar first, or fit all sensors together | Start with the two available HC-SR04s | A lidar sees a wider area in one plane. The step and guards can obscure that view. Milestone 7 mounts and wires the lidar and remaining sonars around the finished body. [Sensor placement](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see) |
| Connect the sonars to the drive ESP32 | Use the separate ESP32-S3 | The sonar firmware can be written and flashed while Kitty uses the drive controller. The Pi needs a second USB serial port and checks each board’s role on connection. |
| Refuse every movement that extends outside the two front beams | Defer full coverage to milestone 7 | This would rule out both pivots because a rear corner swings outside the beams. It would also rule out default reverse. In milestone 5 the supervisor watches the whole path, including these blind spots. Losing a usable reading from either installed sonar still stops all assisted driving. |
| Mock Nav2 itself or wait for the vehicle hardware | Run real Nav2 in ARM64 Docker with simulated devices | A mock could reproduce our assumptions about how Nav2 responds after a stop. The real monitor exposed its restart behaviour on the laptop, while software work could proceed before the hardware arrived. |

The original brainstorm keeps MRPT as a fallback if a specific Nav2 integration problem warrants a switch. Stock Nav2 already handled the two sonar inputs and manual requests in Docker without a hall map. [MRPT navigation demo](https://github.com/mrpt-ros-pkg/mrpt_navigation#navigation-demo-and-tests)

## Detailed implementation plan

Paths below start at the repository root. The implementation ends at the milestone 3 motor UART. The wheel firmware already implements both brake commands.

1. **Build the Pi application and an isolated test environment.** Create `pi/package.xml` and `pi/CMakeLists.txt` for one C++ ROS 2 package, `ball_pit_assist`. Build the control node against the existing portable ESP32 drive and wheel headers. Use standard ROS messages. Create `pi/Dockerfile` with a common ARM64 Ubuntu 26.04 / ROS 2 Lyrical build, a `runtime` target with the installed application, and a `test` target that exercises that same executable. Pin Collision Monitor and its lifecycle manager to Nav2 1.5.3 and verify both installed versions in the runtime and test images. Build dependencies can be fetched when producing the images. The integration suite runs offline with a 4 GB limit. Create `pi/Dockerfile.dockerignore` to admit the required sources from the repository root and exclude local secrets, build output and Git history. Install the simulators, test fixtures and test launch tools only in the test target. [Nav2 release](https://github.com/ros-navigation/navigation2/tree/1.5.3)

2. **Make the existing ESP32 a relay in the assisted installation.** Add `assisted_usb` and `assisted_ota` build environments in [esp32/platformio.ini](../../esp32/platformio.ini). Modify [esp32/src/main.cpp](../../esp32/src/main.cpp) to select the existing wheel service for the direct build or a new `esp32/src/pi_relay.h` for the assisted build. The latter uses the DevKit's USB serial port at 115200 baud. Keep application logs off that port and leave the wheel UART unconfigured. Use the existing driver selection and message handler for both transports. Report driver changes to the Pi. Relay ordinary Stop from any connected phone. Only the selected driver can send held or released samples, adjust the slider, request Freewheel or send the `hard-stop` bench command.

   Modify [the updater](../../esp32/web/update.html) to show the running profile and only its matching browser upload path. Derive both from the same build selection as the relay. Keep one [embedded page template](../../esp32/tools/embed_web.py). Direct builds (`usb`, `ota`) recommend `esp32/.pio/build/usb/firmware.bin`. Assisted builds (`assisted_usb`, `assisted_ota`) recommend `esp32/.pio/build/assisted_usb/firmware.bin`. These instructions cannot establish which image the user selected.

   Create `shared/serial_record.h` for the two USB links. Use bounded, newline-delimited records with a version, device role, connection identifier, request number, operation and fields, plus a CRC-16/CCITT-FALSE over the payload. This is the single codec for both USB roles. Define field order, units, maximum lengths and checksum coverage there. Check it at each endpoint against hand-written valid and invalid wire examples with independently expected bytes. The Pi opens each connection with a fresh identifier. The device echoes it and identifies itself as **relay** or **sonar reader**. Assemble fragmented reads up to a complete record. Discard boot text before the handshake and stale or partial records on reset. Never silently skip a corrupt current relay record. The relay forwards the phone ticket and sequence unchanged. The Pi issues the current driver a ticket every 100 ms while wheel feedback is fresh, even during an obstacle stop. A driver change or relay restart invalidates old tickets and clears the previous driver’s deadline.

   Number **all** relay-to-Pi records consecutively per connection before enqueueing, including status polls. Use the existing request number, independent of phone sample numbers. A forward gap, queue loss or corrupt current record can hide a Stop or release. Cancel the press, keep any pending stop, apply the [braking rule](#what-the-pi-sends-to-the-wheels) and reject later holds. Automatically repeat the same software handshake on USB with a fresh connection ID, then require normal rearming. A relay detecting queue loss invalidates its session immediately. A valid ordinary Stop from any connected phone remains ticketless. Silence cannot extend a driver deadline. No phone reconnect or cable change is required.

   Add one numbered relay status poll every **100 ms** using the shared record. Retire the unanswered poll at the next tick. Send a new number and match only the outstanding number and connection. Return the current driver session and ticket, readiness, accepted motion, blocked directions, reason, wheel telemetry, feedback age, standstill duration and [Freewheel state](#freewheel-and-wireless-updates). Add the full round trip and time in cache to the reported age. Clear cached tickets, readiness, confirmation and unused grants on a missed reply, session invalidation or total age of 250 ms. Push fresh status promptly. Repeating phone status cannot refresh age. Forward commands and Stop without waiting for a poll. Both update handlers require a separate grant matched to this connection and transfer. [Existing phone protocol](../../esp32/README.md#protocol)

   Wi-Fi and paired BLE keep the existing phone commands and status JSON. Identify the assisted profile in status and publish the selected driver’s ticket in a versioned assisted field, leaving the legacy drive key empty in assisted mode. An incompatible page can send the existing authorized `stop`. The Pi requires a current valid ticket for movement. Preserve left/right measured RPM, battery and temperature along with the session, freshness, blocked directions and refusal reason. Size the formatter for the longest valid status and use the existing BLE notification followed by a full characteristic read when it exceeds one notification. [BLE status transport](../../esp32/src/ble_link.h)

3. **Write and program the dedicated ESP32-S3 sonar reader.** Create `sonar/platformio.ini` with one S3 firmware environment, `sonar_s3` (Espressif 32 platform, Arduino framework), and one host test environment, `native`. The reader needs only the shared USB record format from `shared/serial_record.h`. It builds without the drive project’s phone UI, motor code or wireless credentials.

   The exact S3 development board is unrecorded. Use PlatformIO’s `esp32-s3-devkitc-1` for the reference build. For deployment, match the board definition, flash configuration and USB serial interface to the purchased board. Use native USB serial if that is how its connector is wired, or 115200 8N1 through its USB-to-UART bridge. Keep sensor IDs and trigger/Echo pin pairs in one table in `sonar/src/main.cpp`, using GPIOs free on that board and reserving the pins needed for USB, boot and memory. Firmware development and simulation can proceed with the reference build. [PlatformIO S3 reference board](https://docs.platformio.org/en/latest/boards/espressif32/esp32-s3-devkitc-1.html) · [Espressif USB serial](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html)

   Create `sonar/src/main.cpp` to handle the USB role handshake and numbered polls. Keep the protocol port free of application logs. Create `sonar/include/sonar_reader.h` for trigger scheduling and echo timing so host tests can supply a clock and pin edges. Each poll selects one sensor. Require idle low, trigger for 10 µs and capture both Echo edges with one **45 ms** deadline measured from trigger start. The rising edge never restarts the timer. Alternate sensor IDs. Enforce at least 40 ms between actual triggers and 80 ms before reusing the same sensor. A delayed poll waits for the previous measurement to finish or time out. Ignore edges from an expired measurement.

   Reply with the sensor ID, poll number and one of the [three results](#two-sonar-readings-and-the-area-they-protect). Include integer high time in µs for `DISTANCE` and `NO_ECHO`. Derive the inclusive distance limits from the unrounded conversion below. Use the same limits when validating the reply on the Pi. Keep the no-return window in the sensor table. For `FAULT`, omit the width and median, clear that sensor’s history and report immediately.

   Keep a rolling window per ID on the S3. Append each new valid poll once. Return the raw result unchanged plus the median result (status and width) when three samples are available. Rank `NO_ECHO` as farther than any `DISTANCE`, regardless of pulse width. Never encode infinity on USB. The S3 needs no copy of the vehicle geometry.

   The Pi keeps one poll outstanding. Record the monotonic poll start for raw expiry and the original Pi receipt time for the selected ROS reading, as defined in [Sonar freshness](#sonar-freshness). Poll the next side once both 40 ms have elapsed and the reply has arrived. Validate connection, role, ID, sequence, status and widths. The S3’s 45 ms Echo deadline is local. If no valid matching reply arrives **before 80 ms** from poll start, retire the poll and treat that sensor as failed. An inconsistent current measurement fails immediately. Cancel motion, reset that sensor’s history and clearance counts, retain any pending brake and keep polling for recovery. Use the [braking rule](#what-the-pi-sends-to-the-wheels). Old, late, duplicate or corrupt replies cannot count toward clearance or refresh the separate 350 ms raw deadline.

   Only use a median after three consecutive valid polls for that ID in this connection, all within the 350 ms raw-poll window. After a gap or reset, start over and use the nearer available reading during warm-up. A gap breaks the clear count. Every raw stop-zone hit and fault bypasses warm-up and the median.

   Publish two ultrasonic `sensor_msgs/msg/Range` streams per sonar, raw and filtered, to the same monitor with the same frame, beam width and range limits. Each carries its own contributing poll’s timestamp. Apply the [filter rules](#what-the-filter-does) before publication. Convert a selected distance using 343 m/s × pulse seconds ÷ 2. On the filtered stream, withhold the first no-return that would clear a finite report. The raw stream reports that poll immediately. The Pi still requires two clears. When the second outside-zone reading clears an inner stop, continue to limit speed for any remaining approach obstacle. Use the stored Pi return time of the original contributing poll as the ROS stamp, including during warm-up. Match the median to the newest valid raw poll with that value in the window. A retained range keeps its original stamp. Discard cached readings and outstanding permissions on a clock discontinuity before accepting motion again. Only a selected `NO_ECHO` becomes `+Inf`. A `FAULT` reaches manual control immediately, even if Nav2 has an older range cached.

   For wiring, use a common ground and protect both S3 Echo GPIOs. A dual non-inverting buffer with 5 V-tolerant inputs, powered at 3.3 V, accepts either Echo high level and supplies 3.3 V logic to the S3. Add a pull-down at each buffer input so a disconnected Echo lead stays low and fails the rise check. [TI dual input buffer](https://www.ti.com/product/SN74LVC2G17)

   Create `sonar/README.md` with the wiring table and these commands from the repository root. Build the S3 firmware and run the host tests without a device. For deployment with the matching board profile, the USB upload requires `SONAR_PORT` to name the reader. An unset or empty port stops the command before PlatformIO can auto-select the drive board. [PlatformIO build and upload](https://docs.platformio.org/en/latest/core/userguide/cmd_run.html)

   ```sh
   pio run -d sonar -e sonar_s3
   pio test -d sonar -e native
   pio run -d sonar -e sonar_s3 -t upload --upload-port "${SONAR_PORT:?set SONAR_PORT to the S3 reader port}"
   ```

4. **Configure one stock Nav2 1.5.3 Collision Monitor.** Keep device roles, directions, sensor IDs, poses, beams, footprint, independent stop bands, polygons and timeouts in `pi/config/vehicle.yaml`. In `pi/launch/assist.launch.py`, publish fixed transforms from axle-centred `base_link` (+x forward, +y left). Connect `/manual/request` → Collision Monitor → `/manual/checked` locally. Preserve the request stamp. Subscribe to the single `/manual/state` topic for [brake events](#obstacle-checks-after-release). Only the Pi’s manual controller may write to the wheels.

   Derive raw and filtered topics from the same sensor list. Register four `observation_sources`. Set `sources_names` on each polygon as in the [input table](#velocity-polygons). Use sensor-data QoS for ranges, reliable stamped velocity commands, `source_timeout: 0.45` on each ROS source, and `base_shift_correction: false` for these local checks without odometry. The Pi still enforces the earlier [raw deadlines](#sonar-freshness).

   Configure the approach polygon with `simulation_time_step: 0.02` seconds. Use a provisional 15° full beam in each Range message (`field_of_view` = π/12 radians) and 1° sampling on each source (`obstacles_angle` = π/180 radians). Keep these settings in `vehicle.yaml`. Configure all three polygons with `min_points: 1`. Set `trigger_consecutive_points: 1` and `release_consecutive_points: 1` for the stop polygon. [Nav2 counts processing cycles](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/). The Pi counts fresh sonar polls.

   Generate `InnerStop` and `Finish` as directional velocity polygons with `holonomic: false`. Evaluate `InnerStop`, `Finish`, then `Body`. For `InnerStop`, match stationary first, then one short Forward area across the whole positive range, reverse, both pivots and a conservative fallback. Nav2 [takes the first match, including shared boundaries](https://api.nav2.org/nav2-lyrical/html/velocity__polygon_8cpp_source.html#l00114). Reject mixed axes. Keep `Finish` inside the stop area for non-forward commands so it cannot inhibit an allowed escape direction. Reserve the longer forward bands for the [independent raw check](#stopping-distance-budget).

   **Readiness.** Before arming, after a configuration change and after each Nav2 restart, verify one active monitor, the request, reply and state topics, all three enabled polygons in order, their source selections, and all four enabled streams with the intended topics and 0.45 s timeout. Verify the independent check and its ordered bands too. A positive velocity reply or active lifecycle alone is insufficient. Inhibit driving before changing settings. Keep runtime changes and the [monitor toggle service](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L697-L709) under that same control. Missing or unknown protection cancels the press and requests normal braking unless a hard stop has priority.

   For the **provisional software profile**, use the 0.20 m rear axle setback and 0.15 m step projection. The rear deck edge is at x = −0.20 m and the step nose at +1.95 m. Use a 1.20 m guarded width and two forward-facing sonars at x = +1.80 m, y = ±0.35 m. Keep these poses and the padded outline editable. Use the [two-second approach](#forward-approach) at every slider setting. Use the [wall replay](../../pi/test/wall_replay.py) dimensions only in simulation. Define production bands using the [stopping distance budget](#stopping-distance-budget). Keep the earlier 0.75 m / 2 s experiment in its own fixture. [Provisional axle position](../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

   For the [directional replay](#automated-verification), the largest corner radius is about 2.04 m. Rounding up with the trial margin gives a square extending 2.55 m each way from the axle. Enable straight reverse in the default assisted profile and use the provisional reverse zone from x = −2.30 m to +1.95 m across the guarded width. This leaves 2.10 m behind the rear edge. In the earlier reverse fault calculation, a 1.435 s allowance at 0.5 km/h, 0.079 m of modelled normal braking and a 0.50 m gap need about 0.78 m. Retain the larger rear zone and full pivot envelope. Both front sonar inputs still participate. Rear sensing and the installed vehicle’s clearances belong to milestone 7. Keep both turn directions tied to one envelope until [milestone 7](../safety-plan/stopping-and-tests.md#where-the-sensors-need-to-see). The fixture dimensions are provisional.

5. **Make the Pi the only motor writer.** Create `pi/src/control_node.cpp` for ROS subscriptions, timed sonar polls and the motor service. Create `pi/src/serial_io.hpp` and `pi/src/serial_io.cpp` for nonblocking Linux serial I/O. Open three distinct devices by role. Check the two USB devices against their configured roles on every connection. A wrong role, reader disconnect or reader reset invalidates both sonar readings, median histories and clearance counts. Require a new reader handshake and fresh readings from both IDs before another press can pass. Use raw 115200 8N1 on the dedicated 3.3 V wheel UART, with the serial console disabled. Parse the wheel board's 18-byte replies with the [existing frame codec](../../esp32/lib/ballpit/src/hover_protocol.h). Date valid frames conservatively from the last known drain of the receive queue, retaining the oldest possible arrival for a split frame. On an overrun, restart or scheduling gap of unknown age, discard queued bytes and reset the parser and freshness evidence.

   Use the existing codec to submit one eight-byte command at a time, at least 20 ms between starts. On a busy port, recheck current demand and deadlines at the next eligible write. On a short write or reconnect, discard obsolete motion, restore the UART idle gap between frames, and require a complete eligible neutral before rearming. Preserve a pending hard stop for the next eligible write with fresh feedback. Never rearm through an interrupted stop. Count a full write as *submitted*. The wheel receiver has no per-command acknowledgement. The 20 ms spacing and nominal 805 ms watchdog interval in the model do not bound delays in a busy port. [Wheel receiver](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/586903671b6437bfbdc04ef82a0d93ec5ee3509b/Src/util.c#L1186-L1199)

   Create `pi/include/ball_pit_assist/manual_control.hpp` and `pi/src/manual_control.cpp` for the decision made before **each** motor write. Move the shared command ranges, slider defaults and standstill interval from [config.h](../../esp32/include/config.h) to [motion.h](../../esp32/lib/ballpit/src/motion.h) so both builds use one definition. Share the [standstill check](#freewheel-and-wireless-updates) there. The Pi evaluates it before accepting Freewheel or granting an update. The direct ESP32 build keeps its existing writer and stop behavior. In the Pi build, speed reductions go straight to the motor firmware.

   - **Driver input.** Modify [drive_gate.h](../../esp32/lib/ballpit/src/drive_gate.h) to extract one shared ticket and sequence check. Consume the sequence once per accepted sample and return the ticket’s original issue time. Keep direct arming, Stop and reset behaviour in `DriveGate`. The Pi calls the shared check once per sample and tracks driver liveness separately from permission to move. A valid cancelled hold counts only for liveness. Replays, old tickets and a viewer’s Stop cannot extend the driver’s deadline.
   - **Startup.** Listen for fresh wheel feedback before sending startup neutral. Withhold nonzero writes until the wheels [report standstill after that neutral](#confirming-wheel-state). Reject early presses without queuing them. If feedback expires during motor enable, go silent, discard the press and require fresh feedback and the usual rearm. Never substitute a fixed delay for feedback.
   - **Freshness.** Require a live driver, usable sonars, an active monitor, a working independent check and the release/neutral sequence before driving. Use the Pi’s monotonic clock. At 250 ms from the last valid sample’s ticket issue, cancel driving and permit only the [braking response](#what-the-pi-sends-to-the-wheels). At 250 ms without fresh wheel feedback, stop all writes. Neither ESP32 receipt nor a ROS timestamp extends a ticket. Apply the [sonar deadlines](#sonar-freshness) and expire Nav2 motion permissions at 100 ms from request. Loss of a required sonar, the monitor or the independent check cancels every assisted direction.
   - **Single close echo.** Before publishing to ROS, record which directions each sensor blocks. Protect the requested direction and the movement still braking, even when the incoming demand becomes zero. For a hit affecting either, cancel the press, revoke permission and send hard zero first, even if two clears arrive before the next write. Lost motor feedback and accepted Freewheel still require silence. Apply the [two-clear rule](#what-the-filter-does) independently per sensor and direction.
   - **Permitted motion.** Apply the slider once. Translate straight motion or a pivot into a stamped request on `/manual/request`. A full forward, reverse, or left/right pivot commands at most 2.5 km/h, 0.5 km/h or 3.8°/s, respectively. Accept `/manual/checked` only for a current request and press. Match the stamp, check finite values and reject added axes, reversals or increases. Keep only the latest demand and at most one outstanding check. Invalidate old results on a changed demand, Stop, release, fault, session change or clock discontinuity. A new request cannot keep an old permission alive. Check for pending [raw hits](#what-the-filter-does) and prior motion. Convert only the final checked value toward zero on the wire, up to +1000 forward, −500 reverse, −1000 steer for left and +1000 for right.
   - **Pending approval.** While a matching decision is outstanding, keep the old approval only while it still covers the current demand and is less than 100 ms old from request. Otherwise apply the [normal neutral rule](#what-the-pi-sends-to-the-wheels) on each eligible write. Discard a superseded reply and check the latest demand. Changing demand cannot extend an outstanding movement check’s deadline. A timely new approval can interrupt temporary braking on the same live press. A movement check still unanswered at 100 ms cancels the press.
   - **Gesture changes.** Apply the [one-press rule](#from-the-drivers-hand-to-nav2) on the Pi even if the page misses the zero between opposite samples. A driver’s return to zero after nonzero demand cancels the press. The Pi’s own temporary neutral does not.
   - **Braking.** Apply [one brake selection rule](#what-the-pi-sends-to-the-wheels) before every write. Latch hard requests through reported standstill. A zero alone cannot identify an obstacle. During a cancelled hold keep the path protected and inhibit the blocked directions. Once stopped, a fresh checked movement may use an unblocked direction.
   - **Restarting.** Keep cancellation independent of Nav2. Enforce the [release and restart sequence](#obstacle-checks-after-release) in the same driver session. Earlier valid tickets count only for liveness. A new hit invalidates readiness for the affected directions. Check the subsequent press while inhibiting motion. Restore UART framing after any interrupted write and require a complete eligible neutral submission before restarting. No clearance event, held sample or delayed reply can restart a cancelled press.
   - **Extended stops.** Keep checking through [ordinary braking](#obstacle-checks-after-release). Set `stop_pub_timeout` to 8 s on the monitor. Keep the independent raw check running through braking. After prolonged zero requests the velocity topic may go quiet while a new stop event still arrives. A stationary pit may wait through silence. The next movement needs a fresh matching decision. On loss of protection or restart, revoke outstanding checks and require rearming. [Nav2 zero-speed publication](https://github.com/ros-navigation/navigation2/blob/1.5.3/nav2_collision_monitor/src/collision_monitor_node.cpp#L214-L234)

6. **Show the driver which movements are available.** Update the [shared iPhone and browser page](../../esp32/web/index.html) in the assisted profile. Use the Pi’s blocked directions to grey out and disable just the affected stick directions (Forward or Reverse) and pivot buttons. Show a persistent reason such as **Obstacle ahead · Forward blocked**. Show which input is missing if the blockage is a fault. Stale status or failed required inputs disable all movement. After an obstacle stop, wait for the Pi to confirm readiness for each direction before enabling it. Keep **Stop** available, including to a second finger. Never queue a disabled press. The Pi independently checks every request.

   Allow initial contact in the dead band. After nonzero demand, cancel on return to centre or a direct sign reversal between samples. Keep the captured finger through cancellation or Stop. Report it as held with zero demand until it lifts. Disabling a control must never fabricate a release. Show **Lift your finger, then press again** when needed. Keep sampling every 50 ms while the driver has a valid ticket, even with every movement disabled. A driver whose finger is already up needs no extra gesture. Restoring a control or sliding across centre cannot start a new movement. Return the stable reason code, requested direction and driver session for the milestone 8 supervisor list. Keep direction indicators tied to accepted motion. Check status size on WebSocket and BLE. [App resource wiring](../../app/project.yml)

   **Assisted Freewheel display.** While awaiting or displaying confirmation, send a numbered read-only request to the relay every 100 ms. Echo the latest request number for that phone on the existing status broadcast with the relay’s conservative wheel feedback age. Reuse the cached Pi status. This adds no Pi exchange, renews no driver ticket and never takes priority over release or either Stop.

   Require a match to the current connection and latest outstanding request plus the Pi’s [release confirmation](#freewheel-and-wireless-updates). Add elapsed time since sending that request on the phone’s monotonic clock, including any full BLE read, to the returned age. Keep ageing the result between replies. Show **Freewheel on** only while the total is **below 250 ms**. Unknown age or expiry gives **Freewheel requested** while Freewheel remains selected. Ignore duplicate or superseded replies. A push alone cannot restore confirmation. Invalidate evidence and pending numbers on disconnect, backgrounding or exit from Freewheel.

   Modify the [native Bluetooth sender](../../app/BallPit/Sources/BLELink.swift) to protect the first release of a gesture, ordinary `stop` and the driver-only `hard-stop` bench command with CoreBluetooth’s write-with-response path. Stop takes priority over queued movement. Discard superseded held samples and prevent a later hold from overtaking a release. On failure, uncertain ordering or reconnect, discard pending motion and require the existing rearm sequence. A successful response confirms the write to the ESP32 characteristic. Wheel state comes from fresh wheel feedback. Keep one production send queue in `app/BallPit/Sources/` for the shared iOS and macOS app. Isolate only the peripheral writes for tests.

7. **Make the safety cases reproducible on the laptop.** Add `pi/test/run.sh` as the single automated entry point. Build the production and test targets, run the real node and Nav2 in the offline ARM64 container, and check the production image for test executables, device simulators and fixture configurations. Cross-compile the S3 image and run its native reader tests from `sonar/` independently. Build the direct and assisted drive ESP32 profiles from `esp32/` with test-only credentials. These builds do not upload to a device. Run the existing native and shared-page tests before and after the shared code changes. From the same runner, run the Swift queue tests on the macOS host. Keep ROS tests in ARM64 Docker and the test adapters out of application builds. Use the following checks, starting with the failing case for each new rule.

   **Required wall replay.** For the test image, compile [wall_wheels.c](../../pi/test/wall_wheels.c) with the unmodified [Milestone 3 limiter](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/586903671b6437bfbdc04ef82a0d93ec5ee3509b/Src/ball_pit_wheel_limits.c) and its matching header. Pass the resulting shared library to `python3 wall_replay.py ./wall_wheels.so`. The monitor-only run without the library is a partial check. The replay uses ideal wheel targets as feedback and simulates the raw veto. Repeat with the actual Pi control code and simulated UART in the system suite. Keep the adapter and simulated devices out of the runtime image.

   | Test files | What must pass |
   |---|---|
   | Create `sonar/test/test_reader/test_main.cpp`. Extend [ESP32 native tests](../../esp32/test/test_logic/test_logic.cpp). | Expect `DISTANCE` at 117 and 23,323 µs inclusive, and `FAULT` at 116 and 23,324 µs. Separately expect `NO_ECHO` at 37, 38 and 39 ms. Require `FAULT` just outside that window, below minimum, between bands, on stuck low/high, and for missing edges. End a valid-width pulse just before, exactly at and after 45 ms. Only the first succeeds. Check 40 ms alternating triggers, 80 ms revisits, an overrun with no overlap or catch-up, late edges and adding a third ID. Verify separate medians, raw passthrough, warm-up and fault reset. USB framing checks fragmentation, CRC errors, oversize records, wrong roles, duplicate replies and previous sessions. Relaying a status or old sample cannot renew a deadline. |
   | Create `pi/test/test_manual_control.cpp`. | With a fake clock, test just before and exactly at 100, 250 and 350 ms, both 250 ms deadlines independently, partial UART traffic, direction signs, slider scaling at its 40% boot value and at 100%, mixed requests, stop/release races and delayed Nav2 replies. Advancing the sequence on the same ticket cannot extend its deadline. Reject old tickets after a driver change or relay restart. Inject `FAULT` while a previous permit is live. Require immediate cancellation, normal neutral and no restart on fresh `NO_ECHO`. Drop, corrupt and delay the sole hit or `FAULT` on USB before the Pi sees it. Check just before and at 80 ms. A missing reply cancels the press and triggers normal braking without extending the 350 ms deadline. Reject late replies, reset filter history and clearance counts, preserve any already observed hard stop and require rearm. Check a hit on the polygon boundary. One clear, a duplicate, the other sensor and repeated velocity requests cannot release it. A hit between clears resets the count. With both sides tripped, clear them independently. No request from a previous gesture or restart may authorize a nonzero motor frame. |
   | [Moving joystick](#moving-joystick-regression) in `pi/test/test_manual_control.cpp` and `pi/test/test_system.py` | With a fake clock, assert every write in the 75 ms example, including several steady replies. Repeat from motion with falling and alternating nonzero demand in the same direction. Expect ordinary neutral between usable approvals and resumption only for the same live press. Compare 25 ms replies and a reply at 100 ms. A change of magnitude alone never requests hard braking. Reject stale decisions after cancellation. Delay real Nav2 replies and inspect the virtual UART. |
   | Create `pi/test/test_system.py` and `pi/test/wall_fixture.yaml`. | Use separate Linux pseudo-terminals for relay, reader and wheel board. Check selected `DISTANCE` in metres, `NO_ECHO` as `+Inf`, correct frames and no publication for `FAULT`. Decode motor bytes independently and return checksum-valid feedback. Replay the empty aisle and mixed readings with the current geometry. Inject a single hit 0.05 m beyond the step (0.20 m from the sonar face) with a clear median. Drop that ROS update, then deliver two clears and a late positive decision before the next write. With live links, the next frame must still be `0xABCE`. Replay the two crossing timings above. A lone near outlier can reduce the target immediately while leaving a steady median unchanged. Reject inconsistent status/width pairs. Check full speed, a slow start, decreasing targets on one hold, a hard stop from either sonar and a new obstacle during normal braking. With both sonars healthy, pass both pivots and default reverse through blind spots. In reverse, verify −500 at full demand, hard braking for a hit on the path and normal braking for sensor expiry alone. Swap the two USB device roles at startup and verify that no nonzero motor frame was sent. During a hold, disconnect and restart the S3. With fresh wheel feedback, expect normal braking. Old replies and the old press must fail after reconnect. Also drop one sonar during a pivot, pause Nav2, and replay a delayed result after recovery. The cancelled hold must stay cancelled until a release and new press. Compare the brake headers on sensor and monitor loss with and without a simultaneous hazard. |
   | Forward wall cases in `pi/test/test_system.py` | Run the [one-monitor replay](../../pi/test/wall_replay.py) and repeat the [required fixed and continuous cases](#forward-approach) through the production launch with test geometry. Check all four outputs before rounding and the corresponding motor requests after rounding. At 40% and 100% hold Forward through slowing. Reject an early zero or hard brake. At steady full speed inject a new raw hit at 80 cm, then repeat at 50 cm. Test both a clear median and one that already sees the obstacle. Require a hard frame at the next eligible write and a fresh-press latch even when Nav2 returns a positive target. Repeat during braking and after release. Test each band boundary and both sides of it. |
   | Isolated Nav2 age check in `pi/test/test_system.py` | With simulated ROS time, freeze `/clock` for each case. On a clear path age one source at a time, keeping the other fresh. Require the full requested speed at 450,000,000 ns and zero at 450,001,000 ns. Use distinct request stamps and match each reply. Keep Pi deadlines on monotonic time. |
   | Sonar freshness in `pi/test/test_system.py` | Hold Forward on a clear path through the oldest-of-three median and a withheld first `NO_ECHO` with delayed USB and ROS delivery. Preserve the selected poll’s timestamp, including ties. In the integrated run, interrupt each raw and filtered ROS feed separately while both raw polls continue. Let the input expire without relying on microsecond scheduling. For `invalid source`, require ordinary neutral and a cancelled press. A simultaneous hazard still requires hard braking. Contrast with a relevant `InnerStop` returning the same zero. An old obstacle event cannot turn a later unrelated fault into a hard stop. Delay a positive Nav2 reply past the 100 ms write deadline and confirm it cannot authorize movement. |
   | Driver liveness in `pi/test/test_system.py` | Keep the driver live with fresh tickets on a cancelled hold, without restoring permission. Repeat the direct gate regressions. Reject replays and stale tickets. Freeze the phone on a clear path. At 250 ms from ticket issue, revoke motion. With fresh moving feedback require normal zeros only, then silence at reported standstill without a driver. Repeat with a pending hazard while a viewer sends Stop. Require hard zero and the same expiry for motion permission. Expire wheel feedback first and require immediate UART silence. Neither a ticket nor a returning connection restarts a cancelled hold. |
   | Braking after release in `pi/test/test_system.py` | Release Forward, return fresh moving feedback and introduce an obstacle. Expect normal neutral followed by hard zero. Repeat during driver loss, after prolonged zero requests and with a pre-release stationary report. Delay or omit the state event. A raw hazard still wins. During a slowing pivot distinguish an out-of-path fallback hit from a hit in the pivot envelope. |
   | Nav2 readiness in `pi/test/test_system.py` | At startup, mid-hold and after restart, exercise the monitor toggle, disabled polygons, missing, crossed or disabled sources, incorrect `sources_names`, wrong timeout, missing fallback and misordered independent bands. Keep raw polls healthy. Stop the monitor, disable the independent check and delay a reply to the 100 ms deadline in separate cases. Inhibit changes during motion. Missing protection cancels and brakes normally unless a hazard has priority. Check readiness before rearm. |
   | Restart and direction checks in `pi/test/test_manual_control.cpp` and `pi/test/test_system.py` | Replay the directional cases above. Hold through a stop longer than eight seconds. Reject an old ticket delivered after clearance, a release and second press made before clearance, and a press held through recovery. Require fresh standstill, neutral and a new checked press. Permit a fresh turn while Forward stays blocked. Repeat with a hit that blocks both pivots. A delayed or stale app display cannot override the Pi. |
   | Assisted gestures in the shared page and Pi tests | Start inside the dead band, move, centre, then cross into Reverse. Repeat with no sampled zero. Expect normal neutral on a clear path. Reject an immediate re-press even if held through standstill. Check an actual lift, a fresh checked press, second-finger Stop and pending hard-stop priority. Contrast a temporary Pi neutral on a live press. |
   | Startup and [post-request feedback](#confirming-wheel-state) in `pi/test/test_system.py` | Simulate warm enable and a 300 ms cold feedback gap after startup neutral. No early press survives the 250 ms expiry. Require silence until recovery, then qualifying feedback and rearm. For startup, braking and Freewheel inject split, queued, wholly late and unknown-age reports. Neither the first complete frame nor a burst in one drain can confirm. Test a later qualifying frame in a separate drain and expiry. Unbounded backlog leaves confirmation unknown even across reads. |
   | Freewheel and wireless updates in the Pi and ESP32 tests | Request Freewheel during braking with one wheel at 8 RPM. Expect refusal and continued braking with fresh feedback. Reject nonzero demand, non-neutral output or echoes, and missing or stale feedback. At fresh standstill, require a new tap, then motor silence. Check bit 15 before and after acceptance, confirmation expiry, mismatched polls and connections, and feedback aged to 249 or 250 ms by transit. For both update paths, check refusal at 1,999 ms and eligibility at 2,000 ms of observed standstill, including in Freewheel. Interrupt the interval with motion or a feedback gap. Reject an old grant after completion, abort, disconnect or restart. Verify driving stays inhibited throughout the transfer. |
   | Assisted display and updater pages | Delay a WebSocket reply and a full BLE read. Verify total Freewheel ages of 249 and 250 ms, expiry without messages, out-of-order replies, stale pushes, reconnection, backgrounding, exit and recovery. Confirm read-only requests cannot keep a driver live. Inspect the updater served by each direct and assisted build. Require only the matching profile and browser image path. |
   | USB relay and status | Drop a viewer Stop, driver `hard-stop`, release or driver change separately between valid holds. Test a rapid re-press, corrupt record, queue loss and complete silence. A gap cancels motion and requests normal neutral unless a known hard stop is pending. Require automatic USB resynchronisation and rearm. Test a missed 100 ms poll, a late reply, mismatched session, driver change and cache expiry. Repeated status must never renew permission. A fresh reply cannot restart a cancelled press. |
   | Phone and relay regressions | Check incompatible versions, the longest status over Wi-Fi and BLE and the full characteristic read. An older page can Stop and cannot authorize motion. Verify viewer Stop, driver-only hard-stop and the correct zero headers at the ESP32 and Pi. |
   | Swift sender on macOS | Create a harness under `app/Tests/`, outside the application sources. Run the actual production queue with a fake write adapter. Inject busy writes, completions, errors, rapid release and re-press, ordinary `stop`, explicit `hard-stop` and reconnection. Assert priority, release before later holds, discarded old movement and a fresh gesture on recovery. |
   | Pi UART writer and simulated wheel receiver | Inject busy, short, late and reconnected writes into the production writer. Model UART idle boundaries. A partial eight-byte command and two frames joined without an idle gap cannot count as a neutral. Check that obsolete motion is discarded, a pending hard stop keeps priority with fresh feedback and a complete eligible neutral precedes rearming. Compare a late neutral before the watchdog with uninterrupted silence as [separate motor-link faults](#stopping-distance-budget). |
   | Extend [shared-page browser tests](../../esp32/test/web/control.cjs). | Keep direct-mode regressions. In assisted mode over Wi-Fi and BLE, check one-axis controls, a blocked stick direction with Reverse available whenever its own checks pass, disabled pivots, persistent reasons, stale status and second-finger Stop. Verify zero demand while held, release while disabled, an already lifted finger, and no restart on a slide or re-enable. Keep Freewheel requested versus confirmed. Capture and inspect the mobile states automatically. |

8. **Document both installations and the evidence.** Create `pi/README.md` with the Docker build, `./pi/test/run.sh`, the headless `ros2 launch ball_pit_assist assist.launch.py` command, separate mappings for the drive relay, S3 reader and wheel board, a link to the reader’s own wiring and flashing guide, and rollback to the separate direct-drive installation. Identify the required milestone 3 `BALL_PIT_USART` image, its guarded uploader and the configured Pi 5 UART. Milestone 7 handles evidence of the image actually installed. The feedback frame has no firmware version. The Pi 5's default primary UART is on the debug header. Document crossed 3.3 V motor data lines and common ground, with the harness's 15 V conductor isolated from Pi I/O. Update the [ESP32 README](../../esp32/README.md) with both build profiles, their matching browser upload paths and the relay protocol, the [app README](../../app/README.md) with assisted controls and refusal messages, and the [project README](../../README.md) with the Pi runbook link. All software checks are automated. Hardware observations are optional and do not gate delivery. [Raspberry Pi UART configuration](https://www.raspberrypi.com/documentation/computers/configuration.html#configure-uarts)

   Link to the [completed experiments](#completed-experiments) for monitor and temporary bridge results. The production relay, reader, Pi writer and fault suite remain planned work.

## EGM review decisions

The original review closed on 13 December 2026 with all 14 findings accepted as revised. The IDs below belong to that review.

The subsequent review loop uses separate identifiers. Round 1 applied 17 accepted findings under the [braking rule](#what-the-pi-sends-to-the-wheels), including the [joystick decision](#moving-joystick-regression). R1-M3 was skipped. No separate timeout was added for zero-speed requests during braking. The deadline for a movement decision still applies.

**14 December decision.** A single Collision Monitor and the independent raw check replace the two-monitor proposal. Decline any suggestion that prevents [gradual approach](#forward-approach), including R2-B1’s fixed 2.50 m Forward zone. Retain the [motor-link fault analysis](#stopping-distance-budget) as a separate case.

| Finding | Agreed outcome |
|---|---|
| B1 | [Preserve one raw stop-zone hit](#what-the-filter-does) through the next eligible wheel write. |
| B2 | [Track the selected driver’s liveness](#from-the-drivers-hand-to-nav2) independently of permission to move. |
| B3 | [Block affected directions](#which-directions-are-blocked) and require a release and fresh press after an obstacle stop. |
| M1 | [Time raw and filtered readings separately](#sonar-freshness) from their original polls. |
| M2 | [Continue obstacle checks through braking](#obstacle-checks-after-release) and require the monitor, independent check and all configured zones to be enabled. |
| M3 | The original four-second lookahead was superseded on 14 December by the [two-second approach](#forward-approach). |
| M4 | [Check standstill at the Pi](#freewheel-and-wireless-updates) and grant each wireless update separately. |
| M5 | Share one bounded USB format and preserve the [phone protocol and telemetry](#detailed-implementation-plan). |
| M6 | Order release and both stop commands in the [native Bluetooth sender](#detailed-implementation-plan). |
| M7 | Recover from incomplete [wheel writes](#detailed-implementation-plan) with fresh checks and a complete neutral before rearming. |
| M8 | Keep [supervised reverse](#the-problem) enabled. Review rear coverage, clearance and installed firmware evidence in milestone 7. |
| N1 | Distinguish phone and bench stops, label distance origins and separate [observed commands from planned tests](#automated-verification). |
| N2 | Add the [moving joystick regression](#moving-joystick-regression). Only a current decision can authorize a nonzero motor frame. |
| N3 | Keep [sensor expansion and autonomous handover](#non-goals) in milestones 7 and 11. |
