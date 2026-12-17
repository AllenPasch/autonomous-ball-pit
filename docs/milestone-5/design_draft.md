# Milestone 5 — Sonar assistance for manual driving

The team approved the [Milestone 5 design](sonar-assisted-manual-driving.md) on 9 December 2026. The original review closed on 13 December. The [EGM review loop closed at Round 5](sonar-assisted-manual-driving.md#egm-review-decisions) on 14 December with all decisions recorded. Implementation and integrated testing remain ahead. The [16 December revision](braking.md) adds direct wheel trajectories, fixed policies and automatic obstacle braking. The [17 December review decisions](sonar-assisted-manual-driving.md#egm-review-decisions) include [firmware checks](braking.md#automated-checks) and tests for misleading speed reports during approach and braking. Rounds 3 and 4 cover startup, [watchdog timing and completion](braking.md#watchdog-choice), [braking during a turn](stopping-lookup.md#choosing-the-brake) and [recovery after link loss](../safety-plan/stopping-and-tests.md#recovery-after-link-loss).

## Goals

**Required on every revision.** Keep [all four Forward speeds and the continuous wall approach](sonar-assisted-manual-driving.md#forward-approach). Decline changes that break either. Use [one Nav2 Collision Monitor](sonar-assisted-manual-driving.md#velocity-polygons) with the [independent obstacle check](sonar-assisted-manual-driving.md#stopping-distance-budget). A sudden hazard still takes priority.

**Turning near walls.** [Use the same monitor to ease into a turn](sonar-assisted-manual-driving.md#turning-near-a-wall). The inner turn zone, gradual slowdown and normal finish have separate jobs. After cancelling an actual turn, [check neutral feedback for 1.67 seconds](sonar-assisted-manual-driving.md#pause-after-a-pivot), including the final 0.5 seconds at zero RPM. The pause cannot trigger hard braking.

**Reverse.** [Use Nav2 approach alone for a positive rear gap](sonar-assisted-manual-driving.md#reverse-approach). No Milestone 5 zone extends behind the deck. The actual front pair leaves the rear blind. The rear sensor is simulated until Milestone 7.

[Scope and automated acceptance checks](sonar-assisted-manual-driving.md#goals)

## Technical plan

[Approved simplifications S1–S5](sonar-assisted-manual-driving.md#approved-simplifications) · [Polygon drawing](figures/nav2-polygons.svg) · [Speed by clearance and recalibration](stopping-lookup.md)

The [Pi motor writer](sonar-assisted-manual-driving.md#motor-command-interval) targets **5 ms** between frames with the corrected wheel receiver. The direct ESP32 stays at **20 ms**. Nav2’s prediction step stays at **0.02 s**.

[One wheel trajectory](braking.md) covers every speed change. The Pi sends a numerical braking strength for an obstacle. After accepting a committed stop the wheel board calculates the remaining targets locally, even if the Pi misses writes. A release or loss of permission requests B90. The [watchdog](braking.md#watchdog-choice) keeps the existing emergency capability. B60 is a Milestone 6 candidate. The new firmware and [motor UART extension](braking.md#motor-uart) are part of Milestone 5.

Nav2 sets the approach speed. The Pi builds a millimetre-indexed C++ vector of B90 stopping thresholds for Forward and both pivots. Check each raw return and motor write through braking. On an immediate obstacle, [select the gentlest brake that fits](stopping-lookup.md#choosing-the-brake) and commit to rest. [Wheel feedback expiry](sonar-assisted-manual-driving.md#wheel-feedback-expiry-and-recovery) alone cancels the press and requests B90. Require [fresh standstill evidence](sonar-assisted-manual-driving.md#confirming-wheel-state), including wheel trajectory completion, before rearming.

[Control paths, sonar readings and motor commands](sonar-assisted-manual-driving.md#technical-plan) · [Automated verification](sonar-assisted-manual-driving.md#automated-verification)

[Hard-brake triggers by movement](sonar-assisted-manual-driving.md#hard-brake-triggers) · [Brake selection](sonar-assisted-manual-driving.md#what-the-pi-sends-to-the-wheels) · [Stopping distance budget](sonar-assisted-manual-driving.md#stopping-distance-budget) · [Wheel feedback](sonar-assisted-manual-driving.md#confirming-wheel-state) · [Joystick timing and restart](sonar-assisted-manual-driving.md#moving-joystick-regression)

[Clock recovery](sonar-assisted-manual-driving.md#clock-recovery) · [Freewheel and wireless updates](sonar-assisted-manual-driving.md#freewheel-and-wireless-updates)

## Alternatives considered

[Decisions on slowing, stopping and resuming manual driving](sonar-assisted-manual-driving.md#alternatives-considered)

## Detailed implementation plan

[Implementation steps and automated tests](sonar-assisted-manual-driving.md#detailed-implementation-plan)
