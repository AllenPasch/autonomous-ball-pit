# Milestone 5 — Sonar assistance for manual driving

The team approved the [Milestone 5 design](sonar-assisted-manual-driving.md) on 9 December 2026. The original review closed on 13 December. The [EGM review loop closed at Round 5](sonar-assisted-manual-driving.md#egm-review-decisions) on 14 December with all decisions recorded. Implementation and integrated testing remain ahead.

## Goals

**Required on every revision.** Keep [all four Forward speeds and the continuous wall approach](sonar-assisted-manual-driving.md#forward-approach). Decline changes that break either. Use [one Nav2 Collision Monitor](sonar-assisted-manual-driving.md#velocity-polygons) with the [independent obstacle check](sonar-assisted-manual-driving.md#stopping-distance-budget). A sudden hazard still takes priority.

**Turning near walls.** [Use the same monitor to ease into a turn](sonar-assisted-manual-driving.md#turning-near-a-wall). The inner turn zone, gradual slowdown and normal finish have separate jobs. After cancelling an actual turn, [check neutral feedback for 1.67 seconds](sonar-assisted-manual-driving.md#pause-after-a-pivot), including the final 0.5 seconds at zero RPM. The pause cannot trigger hard braking.

[Scope and automated acceptance checks](sonar-assisted-manual-driving.md#goals)

## Technical plan

[Control paths, sonar readings and motor commands](sonar-assisted-manual-driving.md#technical-plan) · [Automated verification](sonar-assisted-manual-driving.md#automated-verification)

[Brake selection](sonar-assisted-manual-driving.md#what-the-pi-sends-to-the-wheels) · [Stopping distance budget](sonar-assisted-manual-driving.md#stopping-distance-budget) · [Wheel feedback](sonar-assisted-manual-driving.md#confirming-wheel-state) · [Joystick timing and restart](sonar-assisted-manual-driving.md#moving-joystick-regression)

[Clock recovery](sonar-assisted-manual-driving.md#clock-recovery) · [Freewheel and wireless updates](sonar-assisted-manual-driving.md#freewheel-and-wireless-updates)

## Alternatives considered

[Decisions on slowing, stopping and resuming manual driving](sonar-assisted-manual-driving.md#alternatives-considered)

## Detailed implementation plan

[Implementation steps and automated tests](sonar-assisted-manual-driving.md#detailed-implementation-plan)
