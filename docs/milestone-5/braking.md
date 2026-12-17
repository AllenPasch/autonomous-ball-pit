# Milestone 5 · How the wheels slow down

**Design decision · 16 December 2026.** The Pi chooses a target speed or asks for a stop. The wheel board calculates one jerk-limited trajectory for both wheels, including when the Pi disappears. This requires changes to the [Milestone 3 firmware](../milestone-3/wheel-limits-and-timeout.md) and [motor codec](../../esp32/lib/ballpit/src/hover_protocol.h). The change is planned.

```mermaid
flowchart TD
    nav["Nav2 gradual approach"] -->|Checked target| wheel
    normal["Release, Finish or permission lost"] -->|B90| wheel
    obstacle["Immediate obstacle"] -->|Pi selects strength from stopping room| wheel
    urgent["Explicit hard-stop"] -->|Emergency limit| wheel
    watchdog["Wheel board detects UART timeout"] -->|Watchdog setting| wheel
    wheel["Wheel board keeps the strongest pending or active brake"] --> curve["Direct trajectory<br/>every 5 ms"]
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
| B20 | Research only | — | — |

B10 is outside the design. Keep the operating limit in the firmware. B60 and stronger candidates are outside the enabled range. No phone setting, passenger count or assumption that the pit is empty can raise it. These are command limits. No level is established safe for a standing or seated rider. Grip, rear axle unloading, motor torque, battery acceptance and balance can all limit performance.

**Calibration.** For a symmetric stop with a constant deceleration plateau, let `v = 2.5 / 3.6` m/s, `d` be the reference distance in metres and `r` the time to reach peak braking. Then `T = 2d / v`, `A = v / (T − r)` and `J = A / r`. The reference model uses `r = 0.8 s` for B90 through B70 and `0.635 s` for the separate B60 study. Use full precision. The table rounds for reading. At lower speed the curve may start tapering before reaching the peak. The plateau formula only applies for `T ≥ 2r`. The rise time describes the curve and needs no averaging buffer.

**Automatic braking uses a number between B90 and the emergency limit.** B labels describe reference stops and fixed policies. For example, 75 cm reference travel gives `A ≈ 0.511 m/s²` and `J ≈ 0.638 m/s³`. Use the same 0.8 s rise through the enabled range. One versioned definition maps strength to both limits for the wheel build, Pi and stopping samples. Derive wire precision from the [decoded stopping tests](#automated-checks) independently of the lookup’s millimetre spacing. This software calibration requires no physical measurements.

## Wheel trajectory

Replace the rolling average in `Src/ball_pit_wheel_limits.c` for the ball-pit build. Use the same calculation at startup, for acceleration, either travel direction, either pivot, repeated target changes, braking, escalation and the final easing to rest. No handoff between a filter and a stop routine. The sonar median stays in place.

In `BALL_PIT_USART`, use the existing timer in `Src/main.c` to schedule **5 ms from the previous actual start**. Derive the interval from the wheel tick and timer frequency (80 counts at 16 kHz). Use a rollover-safe elapsed count and start as soon as it reaches the interval. Each start runs one [command and watchdog check](#watchdog-choice) and one trajectory update. A second elapsed-time check must never skip that update.

1. Start from the last high-precision signed velocity and acceleration of each wheel. A repeated target continues the curve. If late, take one bounded step and time the next interval from this start. Never catch up in a burst.
2. Use B90 jerk for ordinary changes, including gaining speed, slowing for Nav2 and unwinding acceleration. A stop uses its selected jerk. Limit each signed acceleration change to `J × 0.005` per update. Allow acceleration to change sign. Start tapering early enough to reach zero acceleration at the target. For a late change include any residual travel while the previous acceleration unwinds. Never reset acceleration to switch strengths.
3. Coordinate both wheels throughout. Keep the [speed and yaw limits](../milestone-3/wheel-limits-and-timeout.md#overview). Limit increases in each wheel’s speed magnitude to 5 RPM/s in either direction. When slowing, use the applicable braking limits. Preserve the jerk limit through the transition. Before reversing a wheel with nonzero signed velocity, settle both wheels at zero velocity and acceleration. Avoid oscillation or unintended reversal at rest. Round only at the existing 1/16 RPM interface. Document the update order, taper, zero crossing and rounding once beside the firmware calculation.
4. Keep powered stops local. A committed obstacle or explicit emergency frame survives subsequent ordinary frames until the trajectory finishes. The Pi also enforces manual cancellation, [standstill evidence](sonar-assisted-manual-driving.md#confirming-wheel-state) and the [pivot pause](sonar-assisted-manual-driving.md#pause-after-a-pivot). Faults that disable speed control and deliberate Freewheel remain separate.

The [Ruckig tutorial](https://docs.ruckig.com/tutorial.html) illustrates carrying velocity and acceleration across control cycles. This design adds no trajectory library to Nav2 and no second speed planner on the Pi.

## Motor UART

Keep the eight-byte frame, checksum and receive idle boundary. The [Pi targets 5 ms between frame starts](sonar-assisted-manual-driving.md#motor-command-interval). The direct ESP32 keeps its two commands and 20 ms interval. Extend the ball-pit codec and firmware together.

Both endpoints and the sample generator use `Inc/ball_pit_protocol.h` from the paired wheel checkout. Protocol v1 sends four little-endian 16-bit words. The fourth is the XOR of header, steering and speed. Only ordinary drive may have nonzero axes.

- `0xABCD` keeps its drive fields. Zero axes request B90. The Pi must distinguish an interruptible wait from a cancelled press.
- `0xABCE` with zero axes remains the maximum permitted emergency stop. Use it for explicit hard-stop and when the automatic choice reaches the limit.
- Headers `0xAC00` through `0xACD4` select strengths 1–213. Start at committed B90 and add 0.001 m/s² per increment. The emergency limit is strength 214. Keep both motion words zero and checksum the header. Round toward stronger braking within the enabled range. Reserve `0xABCE` for the ceiling. Reject unknown codes, nonzero stop axes, partial frames and bad checksums without refreshing the watchdog or clearing a pending stop.
- In `cmdLed`, bits 8–12 report profile 1 (1,000 mm track) or 2 (600 mm). Bit 13 reports [both forward targets slowing](stopping-lookup.md#what-the-row-means). Bit 14 reports [`settled`](#wheel-completion). Preserve bit 15 for release, the low byte and both neutral echoes. At startup and on return from deliberate silence, require a fresh matching identifier before sending even neutral. No feedback field acknowledges a specific command. Never delay a brake for a reply.

Reserve identifier zero for legacy feedback. The wheel build, Pi profile and stopping samples must agree on one nonzero identifier covering the encoding, trajectory, strength definition and command scaling, including compiled track and tyre conversion. Change it when compatibility breaks. The existing two-command image cannot execute an intermediate stop. If a mismatch appears during powered motion, cancel the press and send legacy neutral on a clear path or the legacy maximum frame for an obstacle or explicit emergency. These requests assume the ball-pit protocol. A stock image may handle them differently. Never fall back to unassisted driving automatically.

**After receipt.** Once the board accepts a committed stop, its own 5 ms loop calculates every remaining speed target. Continue through missing Pi writes. Repeated frames leave the curve running. A stronger request can take over, including the independent watchdog floor on timeout. A delay before the first frame or a stronger request arrives can still cost stopping room.

## Wheel completion

Use one local completion check. Both wheels must have zero unrounded velocity and acceleration and zero output targets. The watchdog uses this check directly. Report `settled` only when the check passes in valid powered control and no valid movement is pending. Inspect the latest valid demand before the timeout handler forces command echoes to zero. A newer neutral replaces an earlier movement request. Allow the first valid neutral at rest to set the bit. Keep it set through repeated neutral and clear it on movement demand, reset or invalid state.

The flag reports software completion. The Pi still requires [fresh standstill evidence](sonar-assisted-manual-driving.md#confirming-wheel-state). Hall readings can be zero between pulses. Only the separate release bit confirms Freewheel.

## Watchdog choice

In the ball-pit build, sample the latest valid command, take the strongest pending brake and update the serial watchdog together **once per 5 ms service tick**, at the existing watchdog check. Use one short interrupt-protected section. Keep conversion, trajectory calculations and I/O outside it. A frame received before that check counts on this tick. A later one waits for the next tick. Never refresh an old command with a newer frame’s timeout reset.

The motor UART watchdog runs in the wheel firmware. It still needs power, working speed control and a running service loop. Keep the **161-service-call** timeout and independent local stop. For Milestone 5 use the existing emergency limits as the floor. B70 alone would lengthen the modelled stop by about 2 cm. Keep any stronger authorised brake already in effect. End watchdog braking when the [local completion check](#wheel-completion) passes and both output targets and measured speeds have stayed zero for **500 ms**. Count from the first qualifying zero, even if the trajectory finishes later. A pending movement keeps `settled` clear without extending the stop. On reconnect, process the latest still-valid command after exit. Continued silence then releases speed control. A delayed service loop can increase travel.

| Local setting | Before timeout | From timeout to zero target | Total from last valid frame |
|---|---:|---:|---:|
| B70 for comparison | 55.7 cm | 69.5 cm | 125.1 cm |
| Existing emergency limits | 55.7 cm | 67.4 cm | 123.1 cm |
| B60 candidate | 55.7 cm | 59.5 cm | 115.2 cm |

These are straight-line **software estimates** from a steady 2.48965 km/h, 805 ms held speed, then a direct braking trajectory updated every 5 ms and integrated at 1/16 RPM resolution. Totals use unrounded values. They assume ideal wheel tracking and exclude physical lag and drift.

**Milestone 6 decision.** B60 could save about **8 cm** after timeout, with about **6% higher peak deceleration and 33% higher jerk**. Evaluate that tradeoff separately from obstacle braking. Keep B60 out of the operating profile pending a decision on rider balance, grip and loaded stops. [Optional rider observation and modelling](../safety-plan/stopping-and-tests.md#milestone-6-standing-rider-braking-trial) never block software work.

## Automated checks

- **Trajectory.** Replay production wheel code in both host and firmware tests. Cover rest, low and full speeds, both directions, both pivots, reversal, irregular ticks, alternating small Nav2 targets, late reductions and escalation during acceleration or braking. Check speed gain and braking in both directions. Check signed limits and jerk before quantisation, output steps afterwards and travel through the last interval. For a steady stop, a lower target and escalation while slowing, compare selected ticks and total travel against independent examples. Include delayed updates and use independent completion bounds for stops. Compare overshoot, settling and ripple with the earlier fixture.
- **Steady B90 stop, test only.** Start at 52 RPM with zero acceleration and 254 mm tyres. Apply full B90 jerk for 20 ticks (100 ms). Independently calculate `v(t) = v(0) − Jt²/2` in m/s using the [unrounded B90 jerk](#what-b90-means). Convert back to RPM and truncate toward zero only at the 1/16 RPM output. Expect **829** counts (51.8125 RPM) at tick 20. Keep the taper, final tick and total travel checks.
- **Decoded braking strength.** First test invalid neighbours, reserved codes and mismatched profiles. At both endpoints use the same independently hand-calculated frame bytes for committed B90, one intermediate strength and the emergency ceiling. Neither codec generates the expected bytes. Feed the Pi encoder’s exact bytes through the real firmware receiver. Sweep enabled values, neighbours and intermediate fits between labels. Compare decoded limits with the shared definition. For each predicted fit, independently integrate the receiver’s resulting wheel targets with the same starting state and allowances. Require the rounded travel to stay strictly below the available gap and check that the next weaker distinct choice fails the conservative fit where applicable. Reject a precision that loses the intermediate-fit case, weakens a request or breaks the ordering. Exercise the no-fit ceiling separately.
- **Command timing.** First reproduce the old fault in the firmware emulator. Neutral arriving between the command read and timeout check could make expired Forward look fresh for one tick. Inject neutral immediately before and after the watchdog check on call 161 and again on reconnect. Check the sampled demand, counter, pending brake and both wheel outputs. Silence must trip on call 161, never 160 or 162. A timely frame must count once. A late one cannot cancel a stop already due. Follow an emergency frame with movement before the same check and require the emergency to win.
- **Loop timing.** Enter through the actual firmware loop in the emulator. First reproduce the old loop missing count 80. At 16 kHz, check no start at 79, one at 80 and no second start at 81. Vary work within the tick and the arrival phase of Pi commands. Test counter rollover and a late start. Count one watchdog check and one trajectory update per start, with no catch-up burst.
- **Responsiveness.** On a regular 5 ms schedule deliver a different ordinary command before every check, including speed reductions and neutral. Require the latest eligible command to reach the limiter on that tick, with one update per tick and no extra wait for braking. Detect a skipped or duplicate tick even when rounding leaves the output unchanged. Repeat with the direct ESP32’s 20 ms frames and the same 5 ms wheel loop. Test delayed writes separately under the [Pi timing rule](sonar-assisted-manual-driving.md#motor-command-interval).
- **Commitment.** Check simultaneous requests in both orders, a hazard during B90, multiple frames between ticks, timeout while already braking and reconnect during settling. After a single accepted obstacle frame, pause Pi writes for 30 ms, then through timeout in a separate run. Require uninterrupted local progress, no restart on repeats and no downgrade. Compare with delaying the first frame. At the first rounded zero with internal motion remaining and zero measured RPM, pause wheel updates for 500 ms. Test silence and reconnect. Require watchdog braking through completion, then release speed control on silence or allow normal processing on reconnect. Check that regular updates incur no extra wait. During the zero interval, compare sustained Forward with Forward superseded by neutral. Both must exit watchdog braking on time. Only the neutral case may report `settled` while still powered.
- **Completion cannot stick low or high.** In firmware tests start at rest and stop from Forward, Reverse and either pivot. Cover ordinary, intermediate, emergency and watchdog stops, repeated neutral and false zero RPM. Bound each run by the independently expected settling time for that input and tick schedule. Assert that internal velocity, acceleration and output targets reach zero by that bound. With valid powered control and no movement pending, require `settled` in the first fresh report after completion, never before. Check that it stays set with neutral, clears on new motion, invalid state and reset, and returns after a fresh powered neutral at rest. Fail a missing report or flag within the test deadline. Never wait on the bit to end the test or use the deadline to grant driving.
- **Compatibility.** Test every frame class, legacy and mismatched identifiers and both existing direct commands. Extend `tests/test_make_profiles.py` and `make test-ball-pit-settings` to pass the ARM tests the actual ELF paths from Make’s `OUT` for stock, default `BALL_PIT_USART` (1 m) and `BALL_PIT_USART` with `EXTRA_CFLAGS=-DBALL_PIT_TRACK_MM=600`. Keep the stock and guarded-upload checks. Verify the two ball-pit images have the expected distinct compiled tracks and identifiers. Feed each image’s emulated feedback to both Pi profiles. Accept both matches and reject both crossed pairs before the first neutral. Verify that no operating command or passenger count can raise the firmware ceiling. Run B60 only in an isolated test configuration.
- **Profile mismatch during powered control.** Extend the compatibility test for the [existing fallback](#motor-uart). Expect neutral (`0xABCD`) for a mismatch alone, including during a positive Nav2 speed reduction. For a pending or active obstacle stop, even a gentle one, or an explicit emergency, expect maximum (`0xABCE`). Keep the writer busy for two fresh clears before the first write in the pending case. Check both axes are zero at the first eligible write. In every case require matching feedback, [confirmed rest](sonar-assisted-manual-driving.md#confirming-wheel-state) and [rearming](sonar-assisted-manual-driving.md#obstacle-checks-after-release) before fresh motion. Check the Pi’s request separately from the receiver’s response.
- Regenerate the [clearance lookup](stopping-lookup.md) and rerun the [integrated replays](sonar-assisted-manual-driving.md#required-wall-replay). A smooth reference curve alone cannot establish obstacle clearance, rider stability or actual wheel response.
