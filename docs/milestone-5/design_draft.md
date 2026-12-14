# Milestone 5 — Sonar assistance for manual driving

The team approved the [Milestone 5 design](sonar-assisted-manual-driving.md) on 9 December 2026. The original review closed on 13 December. The [EGM review loop closed at Round 5](sonar-assisted-manual-driving.md#egm-review-decisions) on 14 December with all decisions recorded. Implementation and integrated testing remain ahead.

## Goals

**Required on every revision.** Keep [all four Forward speeds and the continuous wall approach](sonar-assisted-manual-driving.md#forward-approach). Decline changes that break either. Use [one Nav2 Collision Monitor](sonar-assisted-manual-driving.md#velocity-polygons) with the [independent obstacle check](sonar-assisted-manual-driving.md#stopping-distance-budget). A sudden hazard still takes priority.

**Turning near walls.** [Use the same monitor to ease into a turn](sonar-assisted-manual-driving.md#turning-near-a-wall). The inner turn zone, gradual slowdown and normal finish have separate jobs. After cancelling an actual turn, [check neutral feedback for 1.67 seconds](sonar-assisted-manual-driving.md#pause-after-a-pivot), including the final 0.5 seconds at zero RPM. The pause cannot trigger hard braking.

**Reverse.** [Use Nav2 approach alone for a positive rear gap](sonar-assisted-manual-driving.md#reverse-approach). No Milestone 5 zone extends behind the deck. The actual front pair leaves the rear blind. The rear sensor is simulated until Milestone 7.

[Scope and automated acceptance checks](sonar-assisted-manual-driving.md#goals)

## Technical plan

[Approved simplifications S1–S5](sonar-assisted-manual-driving.md#approved-simplifications) · [Polygon drawing](figures/nav2-polygons.svg) · [Speed by clearance and recalibration](stopping-lookup.md)

The [Pi motor writer](sonar-assisted-manual-driving.md#motor-command-interval) targets **5 ms** between frames with the corrected wheel receiver. The direct ESP32 stays at **20 ms**. Nav2’s prediction step stays at **0.02 s**.

Nav2 sets the approach speed. At initialization the Pi generates a millimetre-indexed C++ vector of hard-stop thresholds for Forward and both pivots. Check each raw return and motor write through braking. [Wheel feedback expiry](sonar-assisted-manual-driving.md#wheel-feedback-expiry-and-recovery) cancels the press and requests normal braking. Fresh standstill evidence and the usual rearm allow new commands.

[Control paths, sonar readings and motor commands](sonar-assisted-manual-driving.md#technical-plan) · [Automated verification](sonar-assisted-manual-driving.md#automated-verification)

[Hard-brake triggers by movement](sonar-assisted-manual-driving.md#hard-brake-triggers) · [Brake selection](sonar-assisted-manual-driving.md#what-the-pi-sends-to-the-wheels) · [Stopping distance budget](sonar-assisted-manual-driving.md#stopping-distance-budget) · [Wheel feedback](sonar-assisted-manual-driving.md#confirming-wheel-state) · [Joystick timing and restart](sonar-assisted-manual-driving.md#moving-joystick-regression)

[Clock recovery](sonar-assisted-manual-driving.md#clock-recovery) · [Freewheel and wireless updates](sonar-assisted-manual-driving.md#freewheel-and-wireless-updates)

## Alternatives considered

[Decisions on slowing, stopping and resuming manual driving](sonar-assisted-manual-driving.md#alternatives-considered)

## Detailed implementation plan

[Implementation steps and automated tests](sonar-assisted-manual-driving.md#detailed-implementation-plan)
