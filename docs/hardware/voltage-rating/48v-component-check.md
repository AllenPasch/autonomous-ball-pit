---
title: "Hoverboard mainboard on 48 V: component check and RPH0002 supply"
board: "Hoverboard mainboard, single-board STM32F103RCT6, schematic family 20150722 (Variant 0), board marking 20150911"
supply: "Reypu RPH0002 (Tier/Okai ES400B swappable pack), 13S3P, 47 V nominal, 54.6 V full"
firmware: "EFeru/hoverboard-firmware-hack-FOC"
status: "desk study; not yet verified on hardware"
last_updated: 2026-12-22
related:
  - component-database.md
  - regen-protection-options.md
---

# Hoverboard mainboard on 48 V: component check and RPH0002 supply

## Summary

The stock mainboard can most likely run directly from the RPH0002 (13S, up to 54.6 V). On the reverse-engineered schematic, every semiconductor in the battery path is rated 80 V or more. The weak point is the 63 V electrolytic capacitors, which sit at 87 % of their rating on a full pack. The real risk is braking, not the steady voltage. The pack accepts at most 5 A of charge current, and its BMS can disconnect. If that happens during regenerative braking, the DC link rises past 63 V within milliseconds, and the firmware has no overvoltage cut-off. The project wiki itself rates stock boards only up to 50.4 V (12S).

- **Steady state, 48–54.6 V:** within all ratings on the 20150722 schematic. Every semiconductor on the battery rail is rated 80 V or more. The only weak parts are the capacitors on that rail.
- **Must-haves:**
  - Wake the pack over CAN (otherwise it supplies only 1 A).
  - Keep total battery current under 20 A and regen under 5 A.
  - Cap braking current in the firmware.
  - Set `BAT_CELLS` to 13.
- **Recommended hardware changes:** replace the 63 V electrolytics with 100 V types, along with C4 and C01 unless they are already 100 V parts. Add a brake chopper at about 57 V.
- **Board:** a single-board STM32 of the 20150722 family (Variant 0), marked 20150911. Read the real part markings before relying on the table below.

## The supply: RPH0002 voltage and current window

The RPH0002 is a 13S3P pack, so it spans roughly 39–54.6 V. That range starts at about where a stock 10S hoverboard pack ends (42 V).

| Parameter | Value | Source |
|---|---|---|
| Cells | 13S3P, Samsung INR21700-50E | [OKAI ES400B manual](https://www.manualslib.com/manual/4134098/Okai-Es400b.html) |
| Rating | 47 V, 14.7 Ah, 690.9 Wh | [SGS certificate](https://storage.mtender.gov.md/get/d9d4598b-5615-4815-9255-7dda9387b792-1719910995606) |
| Full charge | 54.6 V (13 × 4.2 V), 13S charger up to 5 A | [RPH0002 connector project](https://git.cuvoodoo.info/kingkevin/board/src/branch/RPH0002_connector) |
| Nominal | 46.8 V (13 × 3.6 V) | calculated |
| Empty | about 39 V at 3.0 V/cell. The actual BMS cut-off is not documented. | estimate |
| Continuous discharge | 20 A | [OKAI ES400B manual](https://www.manualslib.com/manual/4134098/Okai-Es400b.html) |
| Overcurrent behaviour | Output switches off about 10 s after drawing 24–32 A and comes back after 60 s | [RPH0002 connector project](https://git.cuvoodoo.info/kingkevin/board/src/branch/RPH0002_connector) |
| Max charge current | 5 A | [OKAI ES400B manual](https://www.manualslib.com/manual/4134098/Okai-Es400b.html) |
| Output without CAN activation | 1 A; above that the output turns off after 5 s | [RPH0002 connector project](https://git.cuvoodoo.info/kingkevin/board/src/branch/RPH0002_connector) |
| CAN bit rate | 250 kbit/s | [Tindie listing](https://www.tindie.com/products/34839) |
| Regen through the output terminals | Not documented | open point |

These figures have three consequences for the hoverboard:

- **Without CAN activation the board will idle but not drive.** It draws 80–170 mA at idle, but the 1 A limit rules out motor current. Your ESP32 must send the activation frames.
- **Two motors at firmware defaults can exceed the pack’s 20 A.** If the BMS then disconnects, the DC link is left floating.
- **Braking energy can go back into the pack at no more than 5 A.** Whether the BMS accepts it through the output terminals at all has to be tested.

## Component check against the schematic

On the reverse-engineered [20150722 schematic](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf), the electrolytic capacitors set the voltage limit, not the semiconductors. As anecdotal support, the original firmware hack’s README reports testing up to [40 A / 60 V with no dead board](https://github.com/goosst/hoverboard-firmware-hack).

| Part (qty) | Where | Rating | Stress at 54.6 V | Verdict |
|---|---|---|---|---|
| [STP110N8F6](https://www.digikey.de/en/products/detail/stmicroelectronics/STP110N8F6/5455752) MOSFET (12) | Half-bridges | V_DS 80 V | 68 % of rating, before switching overshoot | OK. Measure the overshoot. |
| C0 47 µF electrolytic (6, circled in red) | Across each half-bridge | 63 V rated, [79 V surge typical](https://richeycap.com/?p=14493) | 87 % | Tight. Replace with 100 V parts. |
| Bulk electrolytics (4, top edge) | DC link | 63 V per the [wiki](https://github.com/EFeru/hoverboard-firmware-hack-FOC/wiki/Battery); values not in the schematic | 87 % | Tight. Replace with 100 V parts. |
| C4 ceramic (6) | Across each half-bridge | Not readable | Unknown | Check the rating, or fit 100 V parts. |
| Q1 [MMBT5551](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) (6) | High-side level shifter | V_CEO 160 V | About 70 V (bus plus bootstrap) | OK |
| D0 1N4007 (6) | Bootstrap diode | 1000 V | 54.6 V | OK. Slow recovery, so slightly more loss. |
| Q0/Q2 L8550H, Q3–Q5 L8050H/L8550H | Floating and low-side drivers | Small-signal | Only about VSW (12–15 V) | Unaffected |
| R11 10 kΩ (6) | Phase to bridge ground | Package power | 149 mW at 50 % duty, 298 mW with the phase held high (88/176 mW at 42 V) | Check the package size. |
| Q2 [TIP127](https://www.onsemi.com/products/discrete-power-modules/darlington-transistors/tip127) | Power latch | V_CEO 100 V | 54.6 V | OK |
| Q3 TIP127, D3 RS3M, Q4/Q5 MMBT5551 | Discrete hysteretic buck for VSW | 100 V / 1000 V / 160 V | 54.6 V | OK. Check the voltage of input capacitor C01. |
| R53+R54 30 kΩ / R55 1 kΩ | Battery sense to the ADC | ADC 3.3 V ↔ 102 V | 1.76 V at the pin | OK |
| R1 30 kΩ / R3 2 kΩ, then 51 kΩ to PA1 | Power button | 3.6 V pin limit | 3.41 V | OK. Current is in the µA range. |
| R23+R24 40 kΩ | Phase-sense amplifier input | — | 1.3 mA, 33 mW per resistor | OK |

No IC sees the battery voltage. The 15 V rail comes from a discrete buck with a TIP127 as the switch. The 5 V rail (L7805) and the 3.3 V rail (AMS1117) are fed from that rail, not from the battery. Phase currents are measured across the [low-side MOSFET RDS(on)](https://code.brunner.ninja/EFeru/hoverboard-firmware-hack-FOC/wiki/Firmware-Compatibility), and the DC-link current through two parallel 7 mΩ shunts. Neither measurement depends on bus voltage.

The 15 V rail (VSW) comes from a self-oscillating, hysteretic buck with no controller IC. Q3 (TIP127) switches the battery rail, D3 (RS3M) freewheels, and L and C3 filter the output. Zener D4 (5.1 V) and Q5 compare half of VSW against their threshold and turn Q3 off through Q4. C17 and R13 feed the switch-node edge back, which gives the loop its hysteresis.

- **Output voltage:** about 11.5 V with the schematic’s values. The rail is documented as 12/15 V, so measure it on your board.
- **Effect of 13S:** at 54.6 V the duty cycle drops from about 0.29 to 0.22, and Q3’s switching losses rise by about 30 %.
- **Minimum input:** the input must stay above roughly VSW + 2 V.
- **Q4 wiring:** the drawing does not close around Q4. Verify its wiring on the board before building a model from it.

## Power distribution tree

The tree follows the supply from the battery to every component group on the 20150722 schematic. Everything above the 15 V buck (VSW) sees the full battery voltage and decides whether 13S is safe. Everything below it runs from regulated rails and does not care what the pack voltage is.

Legend: [BUS] = sees the full battery voltage; [REG] = runs from a regulated rail.

- [BUS] **Battery: RPH0002, 13S**: XT60, +BATT up to 54.6 V, −BATT = GND
  - [BUS] **DC link (+BATT, always connected)**: Not switched by the power button
    - [BUS] **Bulk electrolytics, 4×**: 63 V rated, values not in the schematic
    - [BUS] **Left power stage, 3 half-bridges**: 6× 110N8F6 (80 V), 3× C0 47 µF 63 V + C4, 3× R11 10 kΩ, shunt 2× 7 mΩ
    - [BUS] **Right power stage, 3 half-bridges**: Same parts as the left stage
    - [BUS] **Power button divider**: R1 30 kΩ / R3 2 kΩ → D1 1N4007 → SUPPLY_EN; R2 51 kΩ → PA1
    - [BUS] **Charge port**: 6A10 diode to +BATT; R59 100 kΩ, R58 51 kΩ / R57 1k5 → Q7 MMBT5551 → PA12
  - [BUS] **Power latch Q2 TIP127 (100 V)**: Held on by Q1 MMBT5551 from SUPPLY_EN / PA5; R7 10 kΩ, R8 51 kΩ
    - [BUS] **Battery sense divider**: R53 + R54 30 kΩ / R55 1 kΩ → PC2 (1.76 V at 54.6 V)
    - [BUS] **VSW buck, discrete hysteretic**: Q3 TIP127 switch, D3 RS3M, L, C01/C3; Q4/Q5 MMBT5551, BZT52-C5V1 → VSW 12–15 V
      - [BUS] **Gate drivers, 6 phases**: Low side L8050H/L8550H; bootstrap D0 1N4007 + C1 47 µF; high side L8550H; D0 and level shifter Q1 MMBT5551 block the full bus voltage
      - [REG] **Sideboard connectors, left and right**: VSW out, 200 mA max each
      - [REG] **Buzzer**: Driven by Q6 MMBT5551 from PA4
      - [REG] **L7805 linear regulator**: VSW → +5 V
        - [REG] **Hall sensors, left and right**: +5 V via 1N4007, 100 mA max each
        - [REG] **AMS1117-3.3 LDO**: +5 V → +3.3 V
          - [REG] **STM32F103RCT6**: VDD, VDDA, VBAT; SWD header (30 mA max), status LED
          - [REG] **Current-sense op-amps**: Phase sense U4 L/R, DC-link current U5 L/R
          - [REG] **Overcurrent comparators and pull-ups**: Q2 MMBT5551 L/R, hall pull-ups 2k2, driver input dividers

The two exceptions inside the gate drivers are the bootstrap diode D0 and the level shifter Q1. Both are powered from VSW but block the full bus voltage when the high-side MOSFET is on.

## Component database

The [component database](component-database.md) lists all 39 component groups on the 20150722 schematic. Each row gives the part’s datasheet ratings, the stress it sees on a full 13S pack, and a status. Of the 39 rows:

- 14 are OK
- 19 are unaffected by pack voltage, including both op-amps and the bootstrap capacitors C1
- 2 are tight
- 4 need checking on the real board

Full table: [component-database.md](component-database.md)

Every semiconductor in the battery path is rated 80 V or more. The L8050H/L8550H driver transistors are rated for only 25 V, but they sit on the ~15 V VSW rail and never see the bus. The remaining work is on passives:

| Part | Ref (qty) | Status | Action before running 13S |
|---|---|---|---|
| Electrolytic 47 µF 63 V | C0 per phase (6) | Tight | Replace with 100 V low-ESR, same or larger capacitance, or clear them by measuring peak voltage and case temperature |
| Bulk electrolytics 63 V | Top edge (4) | Tight | Read the value from the sleeve, then replace with 100 V |
| Ceramic capacitor | C4 per phase (6) | Check | Read or measure it, or fit 100 V X7R parts |
| Resistor 10 kΩ | R11 per phase (6) | Check | Check the package. The worst case is about 0.3 W, which would overload an 0805 (0.125 W) |
| Buck input electrolytic | C01 (1) | Check | Read the voltage: it needs 63 V or more, better 100 V |
| Buck inductor | L (1) | Check | Check for saturation under load. Ripple current rises with input voltage |
| Dual op-amps | U4 L/R, U5 (3) | Unaffected | None for 13S: both run from 3.3 V. Part numbers unknown (LM358 or LMV358 type). U5 was not found on the 20150911 board |
| Bootstrap electrolytic 47 µF | C1 per phase (6) | Unaffected | None for 13S: it sees only about 14 V from VSW at any pack voltage. Any rating of 25 V or more is fine |

## Transients and regenerative braking

Regen into a disconnected pack is the failure mode that kills boards. With only the 47 µF phase capacitors, 5 A of regen lifts the DC link from 54.6 V to 63 V in under half a millisecond.

**Switching overshoot.** The spike is roughly V = L_stray × di/dt. At 20 nH and 0.2 A/ns it is about 4 V. At 50 nH and 0.5 A/ns it is about 25 V, which would take a full pack to the 80 V MOSFET rating. These are estimates, so measure on the real board (see the procedure below).

**DC-link pumping when the pack stops accepting current.** The voltage rises at dV/dt = I / C.

| DC-link capacitance | Regen current | 54.6 → 63 V | 54.6 → 80 V |
|---|---|---|---|
| 282 µF (6 × 47 µF only) | 5 A | 0.47 ms | 1.4 ms |
| 282 µF | 15 A | 0.16 ms | 0.48 ms |
| 2.2 mF (with 4 × 470 µF bulk, assumed) | 5 A | 3.6 ms | 11 ms |
| 2.2 mF | 15 A | 1.2 ms | 3.7 ms |

The capacitors cannot buffer the braking energy. Between 54.6 V and 63 V, 2.2 mF absorbs only about 1 J. A 100 kg load at 15 km/h carries about 870 J. The pack or a brake resistor has to take that energy.

The pack stops accepting current in any of these situations:

- It is full and the BMS blocks charging.
- Regen current exceeds its 5 A charge limit.
- A discharge overcurrent trip opens the output.
- CAN activation lapses.

The firmware won’t catch this. The [config.h](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/Inc/config.h) defines no overvoltage limit, and the [wiki](https://github.com/EFeru/hoverboard-firmware-hack-FOC/wiki/Battery) warns that regen and field weakening can overcharge the pack and trip the BMS. So the clamp has to be in hardware:

- **Brake chopper:** a comparator, a MOSFET and a power resistor, switching in at about 57 V. This absorbs the energy. It is sized in the regen protection plan below.
- **No TVS:** the window between 54.6 V and 80 V is too narrow. A TVS that stays off at 54.6 V clamps at about 80–90 V under pulse current, which is above the MOSFET rating. Low-ESR 100 V capacitors plus the chopper do the job instead.

## Regen protection plan for the target vehicle

The target vehicle (300 kg on four casters, 6 km/h) carries only about 420 J at top speed. A gentle stop fits inside the pack’s 5 A charge limit, so slopes are the design case for the brake chopper. The figures below assume a full pack (54.6 V) and ignore motor and board losses, so real regen current is somewhat lower.

| Deceleration | Peak braking power | Regen current | Stop time / distance |
|---|---|---|---|
| 0.25 m/s² | 125 W | 2.3 A | 6.7 s / 5.6 m |
| 0.5 m/s² | 250 W | 4.6 A | 3.3 s / 2.8 m |
| 1.0 m/s² | 500 W | 9.2 A | 1.7 s / 1.4 m |

| Downhill slope at 6 km/h | Continuous regen | Current |
|---|---|---|
| 1° | 86 W | 1.6 A |
| 2° | 171 W | 3.1 A |
| 5° | 427 W | 7.8 A |

Protection comes in three layers, each catching what the one before misses.

1. **Firmware: limit how much regen is produced.**
    - Keep deceleration at or below about 0.5 m/s².
    - Cap braking current separately from drive current.
    - Set braking torque to zero above about 57 V.
    - Prefer TORQUE mode with ramps. SPEED mode brakes hard by itself on every setpoint drop.
2. **Pack: keep it able to absorb current.**
    - Charge to about 52 V (4.0 V/cell).
    - Keep discharge under 20 A.
    - Have the ESP32 refresh the CAN activation on a watchdog.
    - Test once that the pack accepts current through its output.
3. **Hardware: brake chopper on the DC link.**
    - A comparator with hysteresis: on at about 57 V, off at about 56 V.
    - A MOSFET rated 100 V or more.
    - A 5.6–6.8 Ω, 100–200 W aluminium-housed resistor, which takes 8–10 A at 57 V. Fit a freewheel diode across it if it is wirewound.
    - Power the comparator from the DC link, not from VSW. A vehicle that is pushed or rolls downhill pumps up the bus even with the board off, because the MOSFET body diodes rectify the motor’s back-EMF.
    - Mount it close to the board’s DC-link input.

## Firmware settings for 13S

Only one setting is required: `BAT_CELLS` = 13. The rest limit the risks described above. Defaults below are from [config.h](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/Inc/config.h).

| Setting | Default | For the RPH0002 |
|---|---|---|
| `BAT_CELLS` | 10 | 13 |
| `BAT_LVL2` / `BAT_LVL1` / `BAT_DEAD` | 3.60 / 3.50 / 3.37 V per cell | Gives 46.8 / 45.5 / 43.8 V. Keep these, or lower them to use more of the pack. |
| `BAT_CALIB_REAL_VOLTAGE` / `BAT_CALIB_ADC` | 4300 / board value | Recalibrate. At 54.6 V the ADC pin sees 1.76 V (about 2190 counts), so there is no saturation. |
| `I_MOT_MAX` / `I_DC_MAX` | 15 A / 17 A | Set so the sum of both sides stays below about 18 A, to keep under the pack’s 20 A limit. |
| `ELECTRIC_BRAKE_ENABLE`, `FIELD_WEAK_ENA` | Off | Leave off until the regen path has been tested. Turning the brake off only stops automatic braking at zero torque request in TORQUE mode. A negative torque request in TORQUE mode still regenerates, and so does every slow-down in SPEED and VOLTAGE mode. |
| `N_MOT_MAX` | 1000 rpm | Cap it near what the vehicle needs: 6 km/h is about 190 rpm on 6.5″ wheels. No-load speed rises 1.3× from 42 V to 54.6 V. |

The power button works across the whole pack range. Its divider puts 2.4–3.4 V on the input between 39 V and 54.6 V, below PA1’s 3.6 V limit.

Two changes go beyond config.h, both described in the regen protection plan above:

- **Separate braking-current cap:** needed because `I_MOT_MAX` limits driving and braking alike.
- **Overvoltage check in the control interrupt:** sets braking torque to zero above about 57 V.

## Options and recommendation

The recommended route is option 2: connect directly, swap the capacitors to 100 V parts, and add a DC-link clamp. For first tests before any soldering, use option 3.

| Option | What it takes | Gains | Drawbacks |
|---|---|---|---|
| 1. Direct, stock board | CAN activation, current limits, firmware set to 13S | Simplest wiring | Capacitors at 87 % of rating. A regen event into a disconnected pack is unprotected. |
| 2. Direct, 100 V capacitors and a clamp | Replace 10 electrolytics (6 phase + 4 bulk), add a chopper at about 57 V | Restores margin and survives a pack disconnect | Soldering, plus a power resistor to mount |
| 3. Charge the pack only to 50.4 V | Adjustable CC/CV charger set to 3.88 V/cell | Matches the wiki’s 12S limit with no board changes | Gives up roughly the top fifth of capacity (estimate). Regen risk unchanged. |
| 4. Your planned 48 → 36 V buck | Converter rated for full motor current, plus a return diode from the 36 V bus to the pack | Board stays in its stock range | The planned 3 A is far too small (motors take up to 15 A each). Regen still needs a chopper on the 36 V side. |

Option 4 brings one useful idea to the others. A diode from the board’s DC link back to the pack only conducts once the bus rises above the pack voltage, which is 48–55 V. That is still below 63 V, so it acts as a passive clamp, but only while the pack accepts current.

## Verification procedure

Work through the steps in order. Each one has to pass before the next adds stress.

1. **Read the markings on your board** (rev. 20150911):
    - The MOSFETs, which sit under the PCB on the bracket
    - All 10 electrolytics (sleeve voltage)
    - The C4 ceramics (measure them, or simply replace them)
    - C01
    - The package of R11, and whether U5 is fitted (DC-link current sensing)
   Compare each against the component table. Any MOSFET under 80 V, or any capacitor under 63 V, ends the test here.
2. **Wake the pack over CAN** and check the open-circuit voltage. Draw 5 A and then 15 A from a resistive load, and confirm the output stays on.
3. **Test whether the pack accepts regen current through its output.** Feed it from a lab supply set 0.5 V above the pack voltage and limited to 0.5 A, and watch the current direction. If the pack blocks it, every brake event needs the chopper.
4. **Bench power-up without motors.** Use a current-limited supply ramped 36 → 54.6 V. Idle current should be 80–90 mA. Check that VSW, 5 V and 3.3 V hold steady at each step. Then hold 54.6 V for several minutes. Idle current that creeps up means a capacitor is leaking near its limit.
5. **Switching overshoot.** Run the motors with no load and a low current limit. Scope drain–source on one low-side MOSFET with a short ground spring. The peak must stay below about 70 V. Also scope across one C0: its peaks, including during braking, must stay clearly below 63 V.
6. **Braking with the clamp fitted.** Start at a partly charged pack. Log the DC link via debug UART and the scope. Confirm the BMS does not trip and the chopper switches in where intended.
7. **Thermal check after a load run:** the MOSFETs, both TIP127s, the R11 resistors, and the electrolytic cans, which should stay within about 10 K of ambient.


## Later findings (2026-12-20)

These results come from the follow-up study in [regen-protection-options.md](regen-protection-options.md) and refine statements above. Where they conflict, the later finding applies.

- **Back-EMF at the target speed is far below the bus.** Kv is about 17 rpm/V and the wheel turns about 193 rpm at 6 km/h, so back-EMF is about 11 V peak line to line against a 54 V bus. Pushing or rolling the vehicle with the board off therefore cannot pump up the bus at this speed. That only happens above roughly 29 km/h (54.6 V × 17 rpm/V = 928 rpm on a 6.5″ wheel). The advice above to power the chopper comparator from the DC link rather than VSW is therefore optional for this vehicle.
- **The stock firmware battery reading is too slow for overvoltage protection.** `batVoltage` is updated every 62.5 ms through a low-pass filter (`BAT_FILT_COEF` = 0.01), a time constant of about 6 s. A firmware bus limiter must use the raw ADC value.
- **Chopper threshold accuracy:** with a standard-grade TL431 (2 %) and 1 % resistors, the switch-off point can fall to 53.8 V. Use a TL431A or TL431B.
- **Chopper resistor caps braking:** 6.8 Ω at 57 V takes 8.4 A, about 0.9 m/s² at 6 km/h. Firmware must cap braking below that.

## Open points and sources

- **Board identity:** confirmed as a single-board STM32 of the 20150722 family. It is Variant 0: 5-wire hall cables, button on PA1, latch on PA5, charger on PA12. Parts on the 20150911 revision may still differ from the schematic.
- **The other schematic in the FOC repo:** [20190620_at32_hover_sch.pdf](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20190620_at32_hover_sch.pdf) covers AT32 boards (U3115S driver IC, SS210 bootstrap diode). It does not apply to this board.
- **U5 missing:** the U5 marking (A42S) was not found on this board, so DC-link current sensing may be missing. If so, run FOC and limit current with `I_MOT_MAX`, or read pack current over CAN.
- **Bulk capacitor values:** not in the schematic. The 2.2 mF figure above is an assumption.
- **RPH0002 BMS unknowns:** the overvoltage threshold, whether regen is accepted through the output, and the CAN activation frames.
- **VSW buck:** Q4’s wiring in the drawing does not close. Verify it before modelling the buck.
- **Simulator:** the regen and overshoot figures use assumed C, L and I values. The real DC-link capacitance and braking profile from your simulator would sharpen them.

**Sources**

- [EFeru wiki: Battery](https://github.com/EFeru/hoverboard-firmware-hack-FOC/wiki/Battery)
- [Reverse-engineered mainboard schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf)
- [config.h](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/Inc/config.h)
- [Firmware compatibility wiki (mirror)](https://code.brunner.ninja/EFeru/hoverboard-firmware-hack-FOC/wiki/Firmware-Compatibility)
- [Original hack README, tested to 40 A / 60 V](https://github.com/goosst/hoverboard-firmware-hack)
- [STP110N8F6](https://www.digikey.de/en/products/detail/stmicroelectronics/STP110N8F6/5455752)
- [TIP127](https://www.onsemi.com/products/discrete-power-modules/darlington-transistors/tip127)
- [MMBT5551](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713)
- [63 V electrolytic with 79 V surge rating](https://richeycap.com/?p=14493)
- [Chemi-Con: surge voltage](https://www.chemi-con.co.jp/en/faq/detail.php?id=Surge)
- [OKAI ES400B operator’s manual](https://www.manualslib.com/manual/4134098/Okai-Es400b.html)
- [SGS certificate RPH0002](https://storage.mtender.gov.md/get/d9d4598b-5615-4815-9255-7dda9387b792-1719910995606)
- [RPH0002 connector project](https://git.cuvoodoo.info/kingkevin/board/src/branch/RPH0002_connector)
- [RPH0002 connector kit (Tindie)](https://www.tindie.com/products/34839)
