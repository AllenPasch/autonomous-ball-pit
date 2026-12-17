# Milestone 5 · Speed limits by clearance

**Nav2 chooses the approach command. The Pi checks room for B90 and, on a hazard, selects the brake.** The [wheel board](braking.md) calculates the trajectory. Use the same lookup on every raw hit and before every motor write, including after release and during feedback loss. The [immediate stop polygons](sonar-assisted-manual-driving.md#hard-brake-triggers) still act independently. A smaller requested speed cannot prove that the pit has slowed.

## What the row means

Index by whole **millimetres of remaining clearance**. Store two Forward bounds in m/s and one maximum absolute yaw rate in rad/s for both pivots. Each is the highest speed for which the profile leaves room to brake **normally at B90**. A value of zero permits no movement on that axis at this clearance. The table answers whether to permit a speed. It never outputs a new drive command.

- **Forward.** Transform the sonar arc to the axle frame. Take the nearest point that can intercept the guarded front, including the corners. The padded step’s outer front edge is the zero line. For the straight wall fixture the closest projected gap is `range × cos(7.5°) − 0.15 m`. A 65 cm centre reading means 50 cm from the step along the centre ray and about 49.44 cm at the closest edge of the arc. General poses use the configured transforms. Count overlap immediately.
- **Confirmed slowing.** The general Forward bound includes a rising target. Applying that history during a slowdown interrupted the continuous wall approach at about 1.01 m even as both wheels were already slowing. The paired firmware sets `PIT_SLOWING` only while both forward trajectory slopes are negative and each nonnegative request is below its output. Use the second Forward bound only with a matching report younger than 30 ms (three nominal report periods), both wheel estimates forward, no steering echo and both the latest transmitted and proposed speeds below the slower wheel. Otherwise use the general bound. Both include the full response allowance. Brake sizing always uses the general bound. The bit describes target history, not tyre grip or physical deceleration.
- **Pivot.** Clip the sweep at the [Milestone 5 rear boundary](sonar-assisted-manual-driving.md#reverse-approach). Take the shortest distance from the observed points in the sweep to the current padded outline. For a fixed turn-zone stop also include the triggering point, even just outside the sweep. Keep any tighter bound, all margins and the [emergency fallback](#choosing-the-brake) if the gap cannot be bounded. Bound the movement of any point by the travel of the farthest corner about the axle. Use the worse of the two direction limits. The front pair leaves blind spots. Keep the [shared inner turn zone](sonar-assisted-manual-driving.md#turning-near-a-wall).
- **Reverse.** Keep [Milestone 5 reverse](sonar-assisted-manual-driving.md#reverse-approach) independent of these two limits. A positive rear gap receives Nav2 approach alone. Rear protection belongs to Milestone 7.

Floor usable clearance to whole millimetres. Use the most restrictive applicable row across fresh raw arcs. Handle `NO_ECHO`, expiry and `FAULT` through the [sensor rules](sonar-assisted-manual-driving.md#what-the-filter-does). Never treat missing data as maximum clearance.

## Generate the table once

Keep one reviewed vehicle profile. Generate a compact, ordered set of speed and stopping travel samples from the matching [direct wheel trajectory](braking.md#wheel-trajectory) off the Pi when the braking model changes. Keep the model revision, timing assumptions and any measured corrections with the profile. The simulator stays in the test build. During initialization the Pi validates the samples and generates one immutable C++ `std::vector<Row>` using the configured geometry and delays. Index it by millimetres. The [lookup](../../pi/src/manual_control.cpp) stores `forward`, `turn` and `slowing`. Its separate travel samples support strength selection. A threshold violation on an active path is an immediate hazard. No allocation or table generation occurs in the motor loop.

For a 4 m range, a vector of **4,001 rows** with three doubles needs about **94 KiB**. A sorted list plus binary search would also work. Direct indexing makes the distance rounding and boundary behavior easy to test. Centimetres would discard up to almost 10 mm of clearance right where the vehicle creeps. Millimetres describe calculation resolution, never sensor accuracy.

### Calculating the samples

1. **Replay braking.** Sweep the attainable speeds on each axis. Include acceleration, steady travel and braking already underway. For each initial speed, retain the greatest B90 travel over credible acceleration histories, update intervals and loads. Use the same procedure for the ordered automatic strengths through the emergency limit. Include re-planning from nonzero acceleration, escalation during an existing stop and wheel quantisation. Keep the time to rest for each case to bound obstacle travel. Include the last held target through the final interval. Use full precision until converting distances.
2. **Integrate the wheel speeds.** Convert RPM to m/s with `π × tyre diameter in metres / 60`. After correcting the wheel signs, integrate the absolute forward speed and absolute yaw rate over time. For ideal differential drive these are `abs(vL + vR) / 2` and `abs(vR − vL) / track`. For pivots multiply total rotation in radians by the maximum axle-to-corner radius. Use the larger bound if loaded measurements show more travel. Mixed or uncertain movement retains all plausible paths.
3. **Include response time.** Account once for sensing, transport, scheduling, the eligible UART write and motor response. Include any acceleration that can continue before braking. For a held speed the delay terms are `v × delay` for straight travel and `radius × abs(yaw rate) × delay` for turning. If part of the delay is already included in a measured stopping distance or a poll-age allowance, count it only once. Add uncertainty, clearance and possible obstacle travel over the response and braking interval. Keep command-link loss separate.
4. **Invert the B90 stops.** For each speed, round total required travel **up** to mm. Use a running maximum as speed rises. For each gap, choose the greatest speed whose required distance is **strictly below** that gap, or zero if none fits. A single increasing scan fills the vector. Use the next higher evidence sample to bound intermediate speeds. Never interpolate to a shorter stop without supporting evidence. Cover the full requested range and any higher plausible observed speeds. Apply the command caps separately. Never clamp excessive wheel feedback down to the command limit.
5. **Validate.** Refuse motion for missing, nonfinite, negative, inconsistent or incomplete profile inputs. Check all three columns are nondecreasing, zero at overlap and within their configured domains. Check every boundary and its neighbours. Verify that stronger settings have no greater conservative stopping bound at each state. Reject a profile with unbounded states or a mismatched wheel calibration. Report profiles that cannot preserve both stopping room and the [required approach behavior](sonar-assisted-manual-driving.md#forward-approach). Keep the software tests runnable with an explicitly simulated profile.

## Runtime decision

- Check each raw return immediately against motion underway. Check the proposed Nav2 command before accepting it. Protect the union of the checked request, last transmitted motion and fresh signed feedback. For Forward retain the faster wheel magnitude. For yaw use both wheel speeds and the track. Use consistent units without rounding a measured speed down. Retain the prior bound until new evidence supports reducing it.
- A speed above the row limit fails the check. Apply the [braking and cancellation rules](sonar-assisted-manual-driving.md#what-the-pi-sends-to-the-wheels) to the affected path. Reject an unsafe start. For an immediate hazard on an active path, commit to an [automatic stop](#choosing-the-brake) immediately. Never increase a Nav2 command, synthesize a lower nonzero command or disregard a relevant stop.
- **On release**, submit ordinary neutral on a clear path. Keep the previous path under the same lookup as the wheels slow. Recheck new echoes through standstill, including the pivot pause. Never index solely by the new zero request. A stationary-zone return outside the remaining path cannot escalate the brake.
- **On [wheel feedback expiry](sonar-assisted-manual-driving.md#wheel-feedback-expiry-and-recovery)**, keep the same check active during normal braking. Retain the last credible motion bound, including any previously sent target still attainable. Stale data cannot shrink the bound or prove standstill. A gap alone supplies no obstacle evidence. A new immediate hazard in that path still takes priority.
- A fixed inner hit can still dominate the lookup. At full pivot in the historical example below, 91 mm of rounded travel needs at least 92 mm of clearance. The fixed 100 mm front turn zone acts first. A finer lookup alone cannot make slow turns possible inside that zone.

## Choosing the brake

**A trigger decides to stop. The stopping model decides how firmly.** Apply this only to a [confirmed obstacle trigger](sonar-assisted-manual-driving.md#hard-brake-triggers), including a single relevant raw hit. A clear-path release or missing feedback alone uses B90. Ordinary positive Nav2 reductions stay speed targets.

1. For each threatened path, bound the gap to intrusion and the speed and acceleration still possible when the brake takes effect. Use retained motion, fresh signed feedback and in-flight commands. The wheel report gives no exact acceleration. Bound all plausible histories when it is uncertain. Include the farthest moving corner for pivots. A footprint overlap has no usable gap.
2. Use the ordered stopping samples behind the B90 vector. Choose the **gentlest permitted strength** whose rounded-up total travel, including response, obstacle motion and uncertainty, is **strictly below** the rounded-down gap on every affected path. Count elapsed poll age, command delay and margins once. Check the fit with the [numerical strength the receiver will decode](braking.md#motor-uart), rounding toward stronger braking. The Pi can choose between named references without a vector per level or a trajectory simulator in the motor loop.
3. For an overlap, no fit or an unbounded gap or motion on a confirmed hazard, request the strongest permitted emergency stop immediately. Record `possible contact` in the Pi decision reason. A fitting maximum or an explicit hard-stop alone does not imply possible contact. Never wait for another sample or assume the stop will succeed.
4. On first detection retain the limiting clearance and original monotonic poll time with the pending stop for each threatened path. Keep tighter evidence through later clears, feedback gaps, clock recovery, busy ports and partial writes. Before the first complete submission, including a retry, apply the same selector to the remaining room using current motion bounds. Charge only additional travel beyond the delay already included. If timing or clearance becomes unbounded on this confirmed hazard, apply step 3. Send the [stop-only frame](braking.md#motor-uart) at the first opportunity. After submission continue rechecking hazards before writes through rest. Keep the strongest pending or active request throughout.

**Delayed write example.** Suppose a detected hazard leaves **76 cm** for wheel braking after allowances at steady 2.5 km/h. In the ideal reference model an intermediate strength can fit. An extra 160 ms beyond the charged delay at this speed consumes 11.1 cm. The remaining 64.9 cm is less than even the nominal emergency travel of about 68 cm. Request the ceiling and flag possible contact. A busy port alone cannot trigger this stop. At a crawl, the original gap may allow B90.

## Worked simulation

**Milestone 3 baseline only.** The following numbers predate B90 and the direct trajectory. Regenerate all thresholds from the paired wheel build. Do not copy these rows into Milestone 5.

A design experiment swept 1,000 nonzero demands per axis through the [Milestone 3 limiter](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/586903671b6437bfbdc04ef82a0d93ec5ee3509b/Src/ball_pit_wheel_limits.c) with a 1 m track and a 2.0402 m corner radius. Forward began at steady speed. Pivots held the command for 250 ticks (1.25 s) before braking. The test compared 0, 100, 245 and 260 ms of delay.

The **245 ms example** allows two 80 ms poll slots before a revisit, 80 ms for the return and 5 ms to the next [Pi write](sonar-assisted-manual-driving.md#motor-command-interval). Only the writer allowance changed. At 2.5 km/h the 15 ms difference is about 10.4 mm of travel. This simulation assumes a stationary wall, constant speed during the delay and ideal tracking. It omits wire time, motor response latency, scheduling stalls, people, load and measurement uncertainty. Include those separately in the [vehicle profile](#calculating-the-samples).

For each trial sum the speed at the start of each interval times 0.005 seconds through rest. With speeds in m/s, yaw in rad/s and a stationary wall, the two example calculations are

```text
forward_mm = ceil(1000 × (0.245 × forward_speed + braking_travel))
pivot_mm   = ceil(1000 × corner_radius × (0.245 × abs(yaw_rate) + braking_angle))
```

At full Forward the model gives `ceil(1000 × (0.245 × 2.5 / 3.6 + 0.87346)) = 1044 mm`. The first whole-mm row allowing full demand is 1,045. At full pivot the same calculation gives **91 mm** of corner travel. Beginning that stop after 5 s instead of 1.25 s gave **90 mm**. The different ramp histories illustrate why a single steady-speed stop is insufficient for the vehicle profile.

| Projected clearance | Forward limit in the 245 ms example | Shared pivot limit |
|---:|---:|---:|
| 50 mm | 0.2450 km/h | 2.1622°/s |
| 100 mm | 0.4500 km/h | 3.8000°/s |
| 510 mm | 1.5550 km/h | 3.8000°/s |
| 810 mm | 2.1225 km/h | 3.8000°/s |
| 1,000 mm | 2.4325 km/h | 3.8000°/s |

These are lookup values before independent polygons and Nav2 reductions. For example, 1.8 km/h exceeds the 510 mm limit and fits the 810 mm limit. A 50 mm gap remains inside both fixed inner zones.

Using these 245 ms thresholds, all twelve fixed Forward cases passed in Nav2 1.5.3. Held Forward stopped normally about 7.3 cm short from full speed and 7.1 cm short from the startup setting. Both turns completed a quarter turn from 20 cm and finished normally from 18 cm. The replay evaluated each simulated command every 5 ms. It used the delay in the lookup only and applied the first-hit veto immediately.

A sudden obstacle at 80 cm left 12.6 cm after immediate hard braking. At 50 cm the model still made contact. From 2.5 km/h, hard braking alone takes about 0.674 m in the model. Adding 245 ms of travel before the brake begins brings that to about **0.845 m**. Slower wheel updates, ramp history, sensor error and loaded motion can change the result. [Test late wheel updates separately](#updating-the-profile).

## Updating the profile

| When | Update and rerun |
|---|---|
| Milestone 5 | Replace the baseline samples with B90 and the enabled range through the emergency limit. Check steady and changing targets, every strength transition, delayed writes and active braking when the watchdog fires. Run the [three wheel timing cases](#wheel-update-timing) below. |
| Milestone 6 | Use the finished step, padding, guards, frame and balls. If optional stopping observations are available, separate rider balance from vehicle stopping distance. Record the speed, load, surface, brake profile, measurement start, time and distance to rest. Compare the [B60 watchdog candidate](braking.md#watchdog-choice) separately. Recompute the samples if the active settings change. |
| Milestone 7 | Recompute the footprint, reach, uncertainty and worst revisit time for each installed source. Add an independent reverse column using rear clearance and reverse braking data. Reassess both turn directions, including the opposite rear corner. |
| Milestone 11 | Include autonomy command timing and swept paths. A simultaneous curve needs its own validated bound before using straight and pivot limits together. Recheck handover and braking after cancellation. |

### Wheel update timing

Use the [wall fixture](sonar-assisted-manual-driving.md#required-wall-replay). Compare nominal 5 ms wheel updates, one 10 ms interval at brake onset and sustained 10 ms intervals. Keep Pi writes at 5 ms in all three. Each wheel update advances one bounded step. Integrate the previous targets for the whole interval. Separately delay the Pi with normal wheel timing.

Report Forward clearance or contact, pivot sweep, peak forward corner advance and time to settle. Compare both turns from 18 and 20 cm with the [5 cm prediction allowance](sonar-assisted-manual-driving.md#turning-near-a-wall) and [1.67 s pause](sonar-assisted-manual-driving.md#pause-after-a-pivot). Report any motion at pause expiry. A profile fails if a timing it permits breaks protection or required approach. Record stress results outside its assumptions separately.

Run the full [automated suite](sonar-assisted-manual-driving.md#motor-link-and-system-tests) against each profile, including boundary, clearance, single-hit, delayed, missing and restored feedback, release, obstacle-during-braking, strength selection, no-fit, timeout and wall replays. Include the original benchmark as an independent reference. All team-run checks are optional and have no bearing on whether implementation proceeds.
