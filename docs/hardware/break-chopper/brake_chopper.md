# Brake chopper with reverse-current blocking (discrete, IRL540N, push-pull gate driver)

> **Status:** design verified by simulation only, not yet built or measured. Last updated 2026-12-22.
> **This repo holds three files:**
>
> | File | Content |
> | --- | --- |
> | `BRAKE_CHOPPER.md` | this document. Self-contained: context, circuit, decisions, problems, results |
> | `brake_chopper.net` | ngspice netlist with five scenarios (S1–S5). Run: `ngspice -b brake_chopper.net` |
> | `bremschopper_din_gegentakt.png` | circuit diagram (DIN EN 60617 symbols, German labels, test-build values) |

## TL;DR for agents

- **What it is:** a discrete brake chopper between a DC source and a motor drive. The source is a lab supply or an RPH0002 e-scooter pack.
  - Diode D1 stops regenerated energy flowing back into the source.
  - PNP T1 detects when the motor node rises about 0.7 V above the supply.
  - T1 drives N-MOSFET T2 through a push-pull emitter follower (T3/T4). T2 dumps the energy into brake resistor R5.
  - R4 adds hysteresis, so the stage chops on its own (5–8 kHz).
- **No ICs**, by design. Energy is burned in R5, never returned to the source.
- **Two builds, one topology:**
  - *Test build* (values in the diagram): R5 = 12 Ω / 50 W, D1 = MBR10100, 3 × 220 µF. For a lab supply of 24–60 V and up to about 500 W of regeneration.
  - *Full-power build*: R5 = 3.3 Ω (bank ≥ 1 kW), D1 = MBR20100CT with both halves in parallel, 8 × 220 µF. For the RPH0002 pack at 20 A and up to 1 kW of regeneration.
- **Settled:** T2 = IRL540N, T1 = 2N5401 (must stay a BJT). R6 (n1 to ground), fuse F1 and the push-pull gate driver T3/T4/R7/R8 are part of the circuit.
- **Change discipline:** a component change must update `brake_chopper.net`, the tables in this file and the diagram together. Re-run the netlist and check the [regression targets](#regression-targets).

## Context

| Item | Value | Note |
| --- | --- | --- |
| Source A (lab) | 24–60 V DC | design range of the test build |
| Source B (pack) | Reypu RPH0002 (Tier/Okai ES400B), 13S3P, 39–54.6 V, 47 V nominal, 14.7 Ah | |
| Pack limits | 20 A continuous; BMS trips at 24–32 A after about 10 s; only 1 A without periodic CAN activation; max. charge 5 A | |
| Pack CAN | telemetry frame `0x05FF4610` (voltage, current, scale 1/1000). **No frame sets a current limit** | community reverse engineering |
| Pack internal resistance | 0.15 Ω | **assumption** |
| Load | hoverboard mainboard, single STM32, EFeru FOC firmware | |
| Mainboard DC link | 6 × 47 µF rated 63 V; MOSFETs 80 V; **no firmware over-voltage cut-off** | |
| Mainboard current limit | `I_DC_MAX` / `I_MOT_MAX`, modelled as 18 A on the DC side | `I_DC_MAX` works only if the DC-link current amplifier U5 (A42S) is fitted |
| Vehicle | 300 kg at 6 km/h, E_kin ≈ 417 J | braking at 1 m/s² ≈ 500 W; 5° downhill ≈ 427 W; 2 m/s² ≈ 1 kW |

The original attempt (P-01) tried to "catch" the motor's back-EMF with a diode, one transistor and a resistor. It is replaced by the circuit below.

## Circuit

### Topology

Node names are the same in the diagram (upper case) and in the netlist (lower case).

```
G1 --F1-- n1 --D1(A->K)--> n2 (motor node / DC link) --- motor or mainboard
          |                 |
          R6 -> GND         C1..Cn -> GND
          R1 -> B           T1 emitter;  R5 -> D;  R7 -> T3 collector

T1  (PNP 2N5401):  E = n2,  B = B,  C -> R2 -> A
A:   R3 -> GND,  D2 (12 V zener, anode GND) -> GND,  bases of T3 and T4
T3  (NPN 2N5551):  C = R7 (to n2),  B = A,  E = G
T4  (PNP 2N5401):  E = G,  B = A,  C = GND
G:   gate of T2,  R8 -> GND
T2  (N-MOSFET IRL540N):  D = D,  S = GND
R4:  D -> B   (hysteresis)
```

### Parts

| Ref | Value / part | Minimum spec | Role |
| --- | --- | --- | --- |
| F1 | DC fuse, slow-blow | ≥ 60 V DC; test build ≤ 10 A, full power 25–30 A | short-circuit protection. Many automotive blade fuses are rated only 32 V DC |
| R6 | 10 kΩ, 0.6 W | ≥ 0.5 W (0.36 W at 60 V) | pulls n1 to 0 V when the source opens (P-05) |
| D1 | MBR10100 (test) / MBR20100CT, both halves (full) | V_RRM ≥ 80 V; I_F ≥ 5 A (test), ≥ 20 A (full) | reverse-current blocking; on heatsink |
| R1 | 10 kΩ | ±5 % | T1 base resistor |
| T1 | 2N5401 PNP | V_CEO ≥ 80 V, h_FE(min) ≥ 40 | sensor. Avoid the `-C` variant (different pinout) |
| R4 | 2.2 MΩ | 2.2–3.3 MΩ, ≥ 100 V | hysteresis |
| R2 | 1 kΩ | 0.68–2.2 kΩ (only 1 kΩ simulated) | T1 collector resistor to A |
| R3 | 4.7 kΩ | 4.4–5.0 kΩ | pull-down of A. 10 kΩ breaks the 60 V version (P-03) |
| D2 | BZX79C12 | V_Z 11–13 V | clamps A, so the gate stays ≤ about 12 V |
| T3 | 2N5551 NPN | V_CEO ≥ 80 V (sees up to about 60 V) | charges the T2 gate |
| T4 | 2N5401 PNP | V_CEO ≥ 15 V (same type as T1 for simplicity) | discharges the T2 gate |
| R7 | 100 Ω | ≥ 0.25 W | limits T3 collector current |
| R8 | 47 kΩ | – | pulls the last about 0.6 V off the gate |
| T2 | IRL540N | logic level: V_GS(th),max ≤ 2.5 V; V_DS ≥ 80 V; R_DS(on) ≤ 0.1 Ω at 4.5 V; I_D ≥ 15 A | brake switch, on heatsink HS1 (≥ 11 W) |
| R5 | 12 Ω, 50 W (test) / 3.3 Ω, ≥ 1 kW bank (full) | see [R5 sizing](#r5-sizing) | brake resistor, on heatsink, with thermal switch in the full build |
| C1…Cn | 220 µF / 100 V, 105 °C low-ESR (e.g. Panasonic FC) | ripple ≥ 0.8 A each (test); ≥ 8 A total (full) | buffer; sets chop frequency |
| HS1, insulation | heatsink, TO-220 insulating kits | T2 drain tab and D1 cathode tab are at different potentials | |
| X1…X3 | terminals | ≥ 10 A (test) / ≥ 25 A, e.g. XT60 (full) | supply, motor, R5 |

### Operating principle

1. **Motoring** (U_M < U_V): D1 conducts. T1's emitter sits below its base, so T1 is off, A and G are at 0 V, and T2 is off.
2. **Regeneration:** the back-EMF exceeds U_M, D1 blocks, and charge flows into C1…Cn, so U_M rises.
3. At **U_M ≈ U_V + 0.67…0.73 V**, T1 conducts, its collector current through R2 raises node A (clamped at 12 V by D2), and T3 copies A onto the gate quickly. T2 connects R5, and U_M falls.
4. **Hysteresis:** with T2 on, the drain is near 0 V, so R4 pulls T1's base down. T1 stays on until U_M ≈ U_V + 0.29…0.56 V (lower at higher U_V). Then T1 turns off, R3 pulls A down, and T4 discharges the gate fast. T2 turns off and the cycle repeats.
5. **Source switched off or disconnected:** R6 holds n1 at 0 V, so T1 and T2 stay fully on and the motor is braked dynamically. **This is the intended safe state.**

Threshold approximations (U_EB ≈ 0.66 V):

```
U_M,on  ≈ U_V + U_EB · (1 + R1/R4)
U_M,off ≈ U_V · R4/(R1+R4) + U_EB      # falls by ~0.45 % of U_V -> needs R4 >= 2.2 MΩ at 60 V
```

The gate driver does not move these thresholds (S1: 60.36–60.66 V with the driver, 60.30–60.68 V without).

### R5 sizing

- **Resistance:** R5 < U_M,on / I_regen,max, otherwise U_M keeps rising with T2 fully on. Aim for 50–70 % duty at maximum regeneration.
- **Power:** average P_R5 = U_M · I_regen, whatever the value of R5. If T2 saturates, the bus settles at U ≈ √(P · R5).
- **Values used:**
  - Test motor (2 Ω armature, back-EMF up to 66.6 V): 12 Ω.
  - RPH0002 at 500 W: R5 ≤ 7.2 Ω keeps the bus ≤ 60 V.
  - RPH0002 at 1 kW: 3.3 Ω gives 57.7 V. 6.8 Ω gives 82.4 V there, which fails because the mainboard MOSFETs are rated 80 V.
- **Rating:** the long-term average braking power plus energy per stop (about 410 J per stop from 6 km/h). The full-power bank needs ≥ 1 kW on a heatsink with a thermal switch (e.g. KSD301).

## Decision log

| ID | Decision | Reason |
| --- | --- | --- |
| D-01 | Discrete chopper (BJT sensor + MOSFET), no comparator or driver IC | requirement |
| D-02 | 60 V version: R4 1 MΩ → 2.2 MΩ, R3 10 kΩ → 4.7 kΩ, logic-level T2 | P-03; gate drive at 24 V with h_FE 40 is only about 4 V |
| D-03 | R6 = 10 kΩ from n1 to GND | prevents runaway at pack cut-off (P-05) |
| D-04 | F1 ≥ 60 V DC in the source line | short-circuit protection; 32 V automotive fuses are not adequate |
| D-05 | Full-power build: R5 3.3 Ω, D1 MBR20100CT (both halves), 8 × 220 µF, terminals ≥ 25 A | S3; ripple 7.7 A rms at 400 W |
| D-06 | Keep IRL540N as T2 | RU6888R (68 V, 6 mΩ) has only 89 % voltage margin at 60 V and is not logic level (P-09) |
| D-07 | T1 must stay a BJT | the 0.6 V base-emitter threshold is the sensor; a MOSFET would react only at 2–4 V |
| D-08 | No regeneration into the pack | D1 blocks charging; S2–S4 confirm only the R6 current flows out of the source |
| D-09 | Push-pull emitter follower T3/T4 with R7 100 Ω and R8 47 kΩ between T1 and T2 | solves P-08: T2 loss at partial regeneration falls from 23.7 W to 6.6 W |
| D-10 | No speed-up capacitor across R4 | 100 pF lowered T2 loss a little more, but gave gate swings of +14.4/−1.5 V, doubled the chop frequency, and the cut-off simulation failed |

## Simulation results

Command: `ngspice -b brake_chopper.net`, about 15 s. Generic models; results from 2026-12-22. Sign convention: positive `i(vs)` = current into the source (charging).

| Scenario | Setup | Results with the push-pull driver |
| --- | --- | --- |
| **S1 test60** | 60 V lab supply, test motor 2 Ω/1 mH, back-EMF 49.8 → 66.6 V, R5 12 Ω | U_M 60.36–60.66 V while braking; U_GS max 12.7 V; I_R5 peak 5.04 A; P_R5 183 W; **P_T2 1.1 W**; source never charged (always supplies ≥ 6.0 mA) |
| **S2 rph_profile** | RPH0002 54.6 V, mainboard profile (900 W drive, 500 W brake, 427 W downhill), full-power build | U_DC max 55.26 V; pack current while driving 17.5 A; P_D1 8.5 W; downhill: P_R5 420 W, **P_T2 6.6 W**; pack never charged |
| **S3 rph_1kW** | as S2, 1 kW sustained regeneration | U_DC max 57.69 V; I_R5 17.3 A (T2 fully on); P_R5 987 W; P_T2 10.6 W (worst case for HS1) |
| **S4 cutoff_R6** | as S2, pack opens at 160 ms during 427 W regeneration | U_DC max 55.16 V (at the cut); n1 ≤ 25.4 V; U_GS ≥ 11.6 V, so T2 stays fully on (dynamic braking) |
| **S5 cutoff_noR6** | S4 without R6 | **failure (intended demo):** n1 floats to 155 V, T2 off (U_GS ≤ 14 mV), U_DC reaches 161 V |

### Gate driver comparison (separate runs, 0.2 µs step)

T2 loss, in W:

| Case | R3-only gate drive (old) | PNP turn-off helper only | Push-pull T3/T4 (chosen) |
| --- | --- | --- | --- |
| 60 V test, T1 h_FE 100 | 6.2 | 2.3 | 1.1 |
| 60 V test, T1 h_FE 40 | 7.3 | 3.5 | 1.2 |
| 24 V test, T1 h_FE 40 | 1.85 | 1.2 | 0.54 |
| RPH0002, 427 W regeneration | 23.7 | 13.0 | 7.2 |
| RPH0002, 1 kW (T2 fully on) | 10.5 | 10.5 | 10.6 |

- The netlist itself runs with a 2 µs step and gives 6.6 W for the 427 W case (7.2 W here at 0.2 µs). Treat about 7 W as the design value.
- With the push-pull driver, U_GS at 24 V and h_FE 40 is 4.25 V (3.87 V with the old drive).
- With the old drive, the gate took 60–100 µs to discharge through R3.

### Earlier results (topology checks, with the old gate drive; voltages and thresholds still apply)

| Topic | Result |
| --- | --- |
| Supply range, test build | works at 24–60 V and h_FE 40–100. Turn-on +0.68…0.73 V and turn-off +0.29…0.56 V relative to U_V; chop frequency about 4.5 kHz (old drive), 5–6 kHz with push-pull |
| Ripple | test build 0.79 A per capacitor; full-power build at 400 W: 7.7 A rms total at 7.9 kHz |
| RPH0002 with R5 = 12 Ω | 76.5 V while braking, 71.3 V downhill: **fails** (mainboard caps 63 V, MOSFETs 80 V) |
| RPH0002 with R5 = 6.8 Ω | 58.1 V at 500 W; fails at 1 kW (82.4 V) |
| RU6888R as T2 (68 V, 6 mΩ) | 1.6–2.3 W at 17 A instead of 10.5 W; drain 60.7 V at a 60 V supply (89 % of 68 V); worst-case U_GS 5.5 V at 24 V |
| 2 µH in R5 (wire-wound) | no drain over-voltage, with or without a freewheel diode |

## Problems and findings

### P-01 Original circuit did not do what was intended (solved)

The first attempt (diode + transistor + resistor) kept the transistor permanently on: 271 mA, V(n2,n1) = 33.3 V. It had no threshold reference and no hysteresis. It was replaced by this chopper.

### P-02 Inconsistent source simulation (solved)

The Falstad export and the screenshot disagreed (1 Ω vs 1 kΩ). Only the active switch position was analysed.

### P-03 Source feeding the brake resistor at high supply voltage (solved, D-02)

With R4 = 1 MΩ and R3 = 10 kΩ, the turn-off threshold drops below U_V above about 50 V, so the source keeps T2 on through D1.

### P-04 R5 too large for full pack power (solved, D-05)

At 1 kW, 12 Ω and 6.8 Ω push the DC link past the mainboard's 63 V caps or 80 V MOSFETs.

### P-05 Loss of reference when the pack disconnects (solved, D-03)

The BMS opens on over-current, a lapsed CAN activation or a blown fuse. n1 then floats, the brake never turns on, and the bus runs away (S5: 161 V). R6 pulls n1 to ground, so T2 turns fully on (S4). Cost: 5–6 mA standby current.

### P-06 Pack current cannot be limited in the BMS (constraint)

No CAN frame sets a current limit, so a planned 3 A limit is impossible inside the pack. Options:
- mainboard firmware `I_DC_MAX` (needs U5)
- an ESP32 control loop on the CAN current telemetry
- a hardware current limiter

At 3 A (126–164 W) the vehicle manages 6 km/h on the flat, 2.5–3.1 km/h at 2°, and about 1.3 km/h at 5°.

### P-07 Pack activation (constraint)

Without periodic CAN activation frames (ESP32, about every 5 s) the pack delivers only 1 A. If activation lapses, the pack cuts off, and R6 becomes the only protection.

### P-08 T2 dissipation at partial regeneration (solved, D-09)

With the gate discharged only through R3 (4.7 kΩ), T2 switched slowly and dissipated 23.7 W while chopping at about 44 % duty (427 W, R5 3.3 Ω). That was more than the 10.5 W when fully on at 1 kW. The push-pull driver cuts this to 6.6 W, so the worst case is fully on at about 10.6 W and HS1 ≥ 11 W is sufficient.

### P-09 Higher-current MOSFET alternative (rejected, D-06)

RU6888R (Ruichips 68 V/88 A, 6–8 mΩ, V_GS(th) 2–4 V, Q_g 65 nC) is acceptable only on the RPH0002 pack (≤ 54.6 V). The user's part marking "237 PJ638" is unverified.

### P-10 Mainboard over-voltage exposure (constraint)

The DC link reaches 57.7 V at 1 kW, which is 92 % of the 63 V cap rating, and the firmware has no over-voltage cut-off. Replacing the caps with 100 V parts is recommended.

### P-11 Model fidelity (open)

All semiconductors use generic models with datasheet corner values. Not modelled:
- F1
- wiring inductance
- BMS MOSFET body diodes
- temperature

In S1 the gate peaks at 12.7 V, slightly above the 12 V clamp. That is still well within the IRL540N's ±16 V; check it on the bench.

## Open items

- [ ] Size R5 from real motor data (armature resistance, back-EMF at top speed, braking duration).
- [ ] Clamp the motor's inductive spike at drive turn-off (freewheel path).
- [ ] Re-simulate with manufacturer models (2N5401, 2N5551, IRL540N, MBR10100).
- [ ] Bench test: supply 1 on n1 at 24 V; supply 2 through about 10 Ω on n2, ramp up. T2 must turn on at U_V + 0.7 V and off at U_V + 0.3…0.5 V. Repeat at 48 V and 60 V; measure gate rise and fall times and the T2 case temperature.
- [ ] Convert reference designators to DIN EN IEC 81346-2 letter codes if the diagram is redrawn.

## Using `brake_chopper.net`

```bash
ngspice -b brake_chopper.net                              # runs S1..S5
ngspice -b brake_chopper.net | grep -E '^(s[1-5]_|===)'   # key results only
```

| Parameter | Meaning | S1 | S2 / S3 | S4 / S5 |
| --- | --- | --- | --- | --- |
| `UV` | source voltage (V) | 60 | 54.6 | 54.6 |
| `RIB` | source internal resistance (Ω) | 1 m | 0.15 | 0.15 |
| `RBR` | R5 (Ω) | 12 | 3.3 | 3.3 |
| `RPD` | R6 (Ω; 1e12 = removed) | 10k | 10k | 10k / 1e12 |
| `ND1` | D1 parallel multiplier | 1 | 2 | 2 |
| `NC` | number of 220 µF caps | 3 | 8 | 8 |
| `KMOT` / `KMB` | test motor / mainboard active (0 or 1) | 1 / 0 | 0 / 1 | 0 / 1 |
| `TCUT` | time the source switch opens (s) | 10 (never) | 10 | 0.16 |
| `EMF0`, `EMF1` | test motor back-EMF ramp (V) | 49.8, 66.6 | – | – |
| `PDRV`, `PBRK`, `PHILL` | mainboard power profile (W) | – | 900, 500, 427 (S3: PHILL 1000) | 900, 500, 427 |

**Netlist conventions:**
- **Names:** T1 = `QT1`, T2 = `MT2`, T3 = `QT3`, T4 = `QT4`; the motor is `RM1` + `LM1` + `VEMK`. `SBMS`/`VCTL` model the BMS cut-off and `BMB` the mainboard.
- **Probes:** `v(n2)` bus, `v(a)` drive node, `v(g)` gate, `i(vir5)` = I_R5 = I_D(T2), `-i(vs)` source current.
- **Adding a scenario:** append inside `.control` the lines `alterparam …`, `reset`, `tran …`, `meas …`, `destroy all`. `alterparam` values persist, so restore anything the next block relies on.

### Regression targets

After any circuit change these must still hold:

| Check | Target |
| --- | --- |
| `s1_um_max` | ≈ 60.7 V (U_V + 0.6…0.8 V) |
| all `*_ichg_max` | ≤ 0 (source never charged) |
| `s2_pt2_hill` | < 10 W (P-08 stays solved) |
| `s3_udc_regen` | < 60 V |
| `s4_ugs_after` | > 10 V (T2 fully on after cut-off) |
| S5 | still fails (U_DC > 100 V). Otherwise the scenario no longer exercises P-05 |

## Reading the diagram (`bremschopper_din_gegentakt.png`)

- **Symbols and conventions:** DIN EN 60617 symbols, counting arrows per DIN 5489 and decimal commas per DIN 1333: "4,7 kΩ" = 4.7 kΩ, "2,2 MΩ" = 2.2 MΩ.
- **German terms:** "je" = each, "Versorgung" = supply.
- **Values shown:** the test build. For the full-power build, swap R5, D1 and the capacitor count as listed in [Parts](#parts).
- **Connections:** dots mark connections. Crossings without a dot are not connected: the R4 line crosses the T1 collector line and the R7 line. U_V and U_M are the counting arrows for the supply and motor-node voltages.
- **Not in the netlist:** F1. **Not in the diagram:** the source model (`RIB`, `SBMS`) and the mainboard load.

## Glossary

- **U_V:** source voltage at n1.
- **U_M:** motor node / DC-link voltage at n2.
- **Regeneration:** the motor acts as a generator while braking or going downhill.
- **Chopper:** the brake switch toggles at kHz to hold U_M in a narrow band.
- **Push-pull emitter follower:** a complementary NPN/PNP pair whose joined emitters follow the base voltage and can source or sink gate current quickly.
- **BMS:** the pack's battery management system.
- **FOC:** field-oriented control firmware on the hoverboard board.
