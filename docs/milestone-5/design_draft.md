# Milestone 5 — Sonar assistance for manual driving

The team approved the [milestone 5 design](sonar-assisted-manual-driving.md) on 9 December 2026 and closed the [original EGM design review](sonar-assisted-manual-driving.md#egm-review-decisions) on 13 December 2026.

## Goals

**Required on every revision.** Keep [all four Forward speeds and the continuous wall approach](sonar-assisted-manual-driving.md#forward-approach). Decline changes that break either. Use [one Nav2 Collision Monitor](sonar-assisted-manual-driving.md#velocity-polygons) with the [independent obstacle check](sonar-assisted-manual-driving.md#stopping-distance-budget). A sudden hazard still takes priority.

**Turning near walls.** [Use the same monitor to ease into a turn](sonar-assisted-manual-driving.md#turning-near-a-wall). The inner turn zone, gradual slowdown and normal finish have separate jobs. A pause after turning cannot trigger hard braking.

[Scope and automated acceptance checks](sonar-assisted-manual-driving.md#goals)

## Technical plan

[Control paths, sonar readings and motor commands](sonar-assisted-manual-driving.md#technical-plan) · [Automated verification](sonar-assisted-manual-driving.md#automated-verification)

[Brake selection](sonar-assisted-manual-driving.md#what-the-pi-sends-to-the-wheels) · [Stopping distance budget](sonar-assisted-manual-driving.md#stopping-distance-budget) · [Wheel feedback](sonar-assisted-manual-driving.md#confirming-wheel-state) · [Joystick timing and restart](sonar-assisted-manual-driving.md#moving-joystick-regression)

## Alternatives considered

[Decisions on slowing, stopping and resuming manual driving](sonar-assisted-manual-driving.md#alternatives-considered)

## Detailed implementation plan

[Implementation steps and automated tests](sonar-assisted-manual-driving.md#detailed-implementation-plan)
