# Milestone 5 · How the wheels slow down

**Design decision · 16 December 2026.** The Pi chooses a target speed or asks for a stop. The wheel board calculates one jerk-limited trajectory for both wheels, including when the Pi disappears. This requires changes to the [Milestone 3 firmware](../milestone-3/wheel-limits-and-timeout.md) and [motor codec](../../esp32/lib/ballpit/src/hover_protocol.h). The change is planned.

```mermaid
flowchart TD
    nav["Nav2 gradual approach"] -->|Checked target| wheel
    normal["Release, Finish or permission lost"] -->|B90| wheel
    obstacle["Immediate obstacle"] -->|Pi selects strength from stopping room| wheel
    urgent["Explicit hard-stop"] -->|Emergency limit| wheel
    watchdog["Wheel board detects UART timeout"] -->|Watchdog setting| wheel
    wheel["Wheel board keeps the strongest permitted brake"] --> curve["Direct trajectory<br/>every 5 ms"]
    curve --> pair["Left and right speed targets"]
```

## Choosing a stop

**Strength** determines how quickly braking can build and how hard it can get. **Commitment** determines whether a new drive target may interrupt it. Keep those decisions separate.

| Event | Strength | Can motion resume before rest? |
|---|---|---|
| A permitted Nav2 target changes, including during approach | Ordinary acceleration and B90 slowing limits | Yes. Follow the newest permitted target. |
| A live press briefly lacks a matching approval | B90 towards zero | Only on fresh approval for that same uncancelled press before its deadline. |
| Release, centring, ordinary Stop, `Finish` or loss of permission or data | B90 to zero | No. The Pi cancels the press and withholds movement through [rearm](sonar-assisted-manual-driving.md#obstacle-checks-after-release). |
| A [relevant obstacle](sonar-assisted-manual-driving.md#hard-brake-triggers) requires stopping | [Automatic selection](stopping-lookup.md#choosing-the-brake) from B90 through the permitted emergency limit | No. Cancel immediately and commit to rest, even if the obstacle disappears. |
| Authorised explicit `hard-stop` | Strongest permitted emergency setting | No. The wheel board retains the stop. |
| Valid motor commands cease for nominally 805 ms | Independent [watchdog floor](#watchdog-choice) | No. Complete the local stop and settling interval, even on reconnect. |

At each decision take the **strongest applicable permitted setting** and honour every requirement to finish stopping. Keep the strongest pending or active stop through rest. A stronger request can take over immediately from the current velocity and acceleration. A weaker request, lost link, repeated frame or late approval cannot restart the curve or reduce its strength. Compare complete settings in their calibrated order. Never add requests or combine independently selected peaks and jerks.

For example, B90 already in progress can strengthen to B80 for an obstacle. A subsequent B90 release cannot undo that. If commands then cease, the board selects the stronger of its own floor and the brake already received. A stop still queued on the Pi cannot protect against a broken wire. A physical power cut can leave the chassis coasting.

## What B90 means

Each B number gives the **nominal centimetres of braking travel** from a steady **2.5 km/h**, with zero initial acceleration and no delay. Smaller numbers mean stronger braking. A fixed policy uses the same setting at any speed. Actual travel depends on speed and acceleration when braking starts. Never treat a sensor reading of 70 cm as a request for B70.

| Setting | Intended use | Initial model peak (m/s²) | Jerk limit (m/s³) |
|---|---|---:|---:|
| B90 | Routine slowing and stops | 0.388 | 0.484 |
| B80 | Firmer reference within the automatic range | 0.462 | 0.577 |
| B70 | Urgent reference within the automatic range | 0.571 | 0.714 |
| Existing emergency limit | Initial upper limit and watchdog setting | 0.600 | 0.750 |
| B60 | [Milestone 6 watchdog candidate](#watchdog-choice), disabled in service | 0.635 | 1.001 |
| B50, B40, B30 | Empty-vehicle modelling only | — | — |
| B20 | Research only, little modelled grip margin | — | — |

B10 is outside the design. Keep the operating limit in the firmware. B60 and stronger candidates are outside the enabled range. No phone setting, passenger count or assumption that the pit is empty can raise it. These are command limits. No level is established safe for a standing or seated rider. Grip, rear axle unloading, motor torque, battery acceptance and balance can all limit performance.

**Calibration.** For a symmetric stop with a constant deceleration plateau, let `v = 2.5 / 3.6` m/s, `d` be the reference distance in metres and `r` the time to reach peak braking. Then `T = 2d / v`, `A = v / (T − r)` and `J = A / r`. The reference model uses `r = 0.8 s` for B90 through B70 and `0.635 s` for the separate B60 study. Use full precision. The table rounds for reading. At lower speed the curve may start tapering before reaching the peak. The plateau formula only applies for `T ≥ 2r`. The rise time describes the curve and needs no averaging buffer.

Use one ordered scale between the enabled settings. For example, an intermediate setting with 75 cm reference travel has `A ≈ 0.511 m/s²` and `J ≈ 0.638 m/s³`. It is available to automatic selection without adding a named policy for each centimetre. Validate travel and ordering against the actual discrete implementation across starting states. Use the same versioned calibration for the wheel build and the Pi’s stopping samples.

## Wheel trajectory

Replace the rolling average in `Src/ball_pit_wheel_limits.c` for the ball-pit build. Use the same calculation at startup, for acceleration, either travel direction, either pivot, repeated target changes, braking, escalation and the final easing to rest. No handoff between a filter and a stop routine. The sonar median stays in place.

1. Every **5 ms**, start from the last high-precision signed velocity and acceleration of each wheel. A repeated target continues the curve. A late tick allows one bounded step. Never jump ahead to catch up.
2. Bound the change in acceleration by jerk times the tick. Build acceleration or deceleration only while there is room to taper it back to zero at the target. For a late target change, respect the existing acceleration and its finite unwind time. Include any continued travel in the stopping model. Never reset acceleration to zero to change levels.
3. Coordinate both wheels throughout. Keep the [speed, yaw and 5 RPM/s acceleration limits](../milestone-3/wheel-limits-and-timeout.md#technical-plan). Bring both wheel targets to rest before reversing an occupied wheel. Preserve precision internally and round only at the existing 1/16 RPM interface. Check that internal speed and acceleration settle without oscillating or crossing through zero.
4. Keep powered stops local. A committed obstacle or explicit emergency frame survives subsequent ordinary frames until the trajectory finishes. The Pi also enforces manual cancellation, [standstill evidence](sonar-assisted-manual-driving.md#confirming-wheel-state) and the [pivot pause](sonar-assisted-manual-driving.md#pause-after-a-pivot). Faults that disable speed control and deliberate Freewheel remain separate.

The [Ruckig tutorial](https://docs.ruckig.com/tutorial.html) illustrates carrying velocity and acceleration across control cycles. This design adds no trajectory library to Nav2 and no second speed planner on the Pi.

## Motor UART

Keep the existing eight-byte framing, checksum, idle boundary and cadence. Extend the ball-pit codec and firmware together.

- `0xABCD` keeps its drive fields. Zero axes request B90. The Pi already distinguishes an interruptible wait from a cancelled press.
- `0xABCE` with zero axes remains the maximum permitted emergency stop. Use it for explicit hard-stop and when the automatic choice reaches the limit.
- Reserve a distinct stop-only header range for intermediate strength commands, including a committed B90 obstacle stop. Encode one bounded strength in the header. Keep both motion words zero and include the header in the checksum. Decode strength to the same calibrated limits on the wheel board. Reject unknown codes, nonzero axes on stop frames, partial frames and bad checksums without refreshing the watchdog or clearing a pending stop.
- Indicate compatible braking support in reserved feedback bits, preserving the existing release flag, neutral echoes and low byte. Check compatibility against the expected calibration before enabling assisted motion. Legacy or incompatible feedback inhibits assisted driving. A capability indication cannot confirm receipt of a particular stop. Never delay a brake for a reply. Keep the direct ESP32’s existing two commands and 20 ms cadence.

Define the numeric codes and compatibility identifier together in the implementation and test both codecs against identical byte fixtures. The existing two-command image cannot execute an intermediate stop. On a detected mismatch in motion, cancel the press and send legacy neutral on a clear path or the legacy maximum frame for an obstacle or explicit emergency. Never fall back to unassisted driving automatically.

## Watchdog choice

The motor UART watchdog runs in the wheel firmware. It still needs power, working speed control and a running service loop. Keep the **161-service-call** timeout and independent local stop. For Milestone 5 use the existing emergency limits as the floor. B70 alone would lengthen the modelled stop by about 2 cm. Keep any stronger authorised brake already in effect. Preserve the existing **500 ms** with both wheel targets and measured speeds zero before releasing speed control on continued silence. A delayed service loop can increase travel.

| Local setting | Before timeout | From timeout to zero target | Total from last valid frame |
|---|---:|---:|---:|
| B70 for comparison | 55.7 cm | 69.5 cm | 125.1 cm |
| Existing emergency limits | 55.7 cm | 67.4 cm | 123.1 cm |
| B60 candidate | 55.7 cm | 59.5 cm | 115.2 cm |

These are straight-line **software estimates** from a steady 2.48965 km/h, 805 ms held speed, then a 5 ms direct taper integrated at 1/16 RPM resolution. Totals use unrounded values. They assume ideal wheel tracking and exclude physical lag and drift.

**Milestone 6 decision.** B60 could save about **8 cm** after timeout, with about **6% higher peak deceleration and 33% higher jerk**. Evaluate that tradeoff separately from obstacle braking. Keep B60 out of the operating profile pending a decision on rider balance, grip and loaded stops. [Optional rider observation and modelling](../safety-plan/stopping-and-tests.md#milestone-6-standing-rider-braking-trial) never block software work.

## Automated checks

- Replay the production wheel code in both host and firmware tests. Cover no motion, low speeds, full travel, both pivots, reversal, irregular ticks, alternating small Nav2 targets and interrupted braking during acceleration and slowing. Check signed limits and jerk before quantisation, output steps afterwards and travel through the last interval. Compare settling and target ripple with the earlier fixture.
- Exercise every enabled strength and its neighbours, including an intermediate choice. Compare predicted stopping room with independent integration. Test simultaneous requests in both orders, a hazard during B90, multiple frames between ticks, timeout while already braking and reconnect during settling. A repeated or weaker request cannot postpone a committed stop.
- Check every valid and invalid frame class, incompatible firmware, activation of the passenger limit and preservation of existing direct controls. Run the disabled B60 candidate only in isolated test configurations. Keep it unreachable from the operating build.
- Regenerate the [clearance lookup](stopping-lookup.md) and rerun the [integrated replays](sonar-assisted-manual-driving.md#automated-verification). A smooth reference curve alone cannot establish obstacle clearance, rider stability or actual wheel response.
