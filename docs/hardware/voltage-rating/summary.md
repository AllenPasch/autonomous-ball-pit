---
title: "Hoverboard mainboard on a 13S (48 V) RPH0002 pack"
scope: "Desk study: can a stock hoverboard mainboard (STM32, 20150722 schematic family) run from a Reypu RPH0002 13S pack, and how to handle regenerative braking"
status: "desk study; not yet verified on hardware"
last_updated: 2026-12-22
---

# Hoverboard mainboard on a 13S (48 V) RPH0002 pack

Desk study for driving a vehicle (300 kg, four casters, max 6 km/h) with a stock hoverboard mainboard running [EFeru/hoverboard-firmware-hack-FOC](https://github.com/EFeru/hoverboard-firmware-hack-FOC), powered from a Tier/Okai ES400B swappable pack (Reypu RPH0002, 13S, 54.6 V full) that an ESP32 activates over CAN.

## Key facts

| Item | Value |
|---|---|
| Board | Single-board STM32F103RCT6, 20150722 schematic family, Variant 0, marked 20150911 |
| Pack voltage window | about 39–54.6 V (13S3P, 47 V nominal) |
| Pack current limits | 20 A discharge continuous; 5 A charge; 1 A without CAN activation |
| Weakest parts at 54.6 V | 63 V electrolytics (C0 ×6, bulk ×4) at 87 % of rating |
| Semiconductors on the battery rail | all rated 80 V or more |
| Main risk | regenerative braking into a pack that cannot accept current; the bus can pass 63 V within about 1 ms |
| Recommended protection | firmware braking cap and bus limiter on the raw ADC value, plus a comparator brake chopper at about 57 V |
| Required firmware change | `BAT_CELLS` = 13 |

## Files

| File | Contents | Read when |
|---|---|---|
| [docs/48v-component-check.md](docs/48v-component-check.md) | Main report: supply, component check, power tree, firmware settings, options, verification procedure | Start here |
| [docs/component-database.md](docs/component-database.md) | Table of all 39 component groups with ratings, stress at 54.6 V and status | Checking a specific part |
| [docs/regen-protection-options.md](docs/regen-protection-options.md) | Design options for braking overvoltage protection with common parts, with circuit values | Designing or building the chopper or firmware limits |

## Conventions

- Voltages are DC unless stated; "13S full" means 54.6 V.
- Component status values are defined in `docs/component-database.md`.
- Designators (R11, C0, Q2 …) follow the 20150722 schematic; row IDs C01–C39 refer to `docs/component-database.md`.
- Figures marked "about", "assumed" or "estimate" are calculated, not measured. Where `48v-component-check.md` and the later `regen-protection-options.md` disagree, the later file and the section "Later findings" apply.
- Schematic drawings (DIN EN 60617) for the chopper designs exist as PDFs and are not part of this export.

## Open points

- Measure the board's DC-link capacitance and read all electrolytic markings.
- Confirm whether the RPH0002 accepts charge current through its output terminals, and its CAN activation frames.
- Verify the VSW buck wiring around Q4 and whether U5 (DC-link current sense) is fitted.
