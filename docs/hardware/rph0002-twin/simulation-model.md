# RPH0002 e-scooter battery: behaviour and simulation model

A self-contained description of the RPH0002 battery pack and of a simulation model of it, written for AI agents and developers. It holds everything needed to talk to the battery, to understand what it does, or to rebuild the model.

The model was built in Simulink with a Python CAN layer. That code is not part of this file. Section 7 has a short Python version of the pack model that you can run directly.

As of 2026-12-22. Unofficial: based on public reverse engineering, datasheets and photos, not on manufacturer documentation of the battery electronics.

**Contents:** 1 Confidence levels · 2 Overview · 3 Hardware · 4 Behaviour · 5 CAN interface · 6 Firmware model and protections · 7 Electrical and thermal model · 8 Known errors of the model · 9 Open questions · 10 Safety · 11 Sources

## 1. Confidence levels

Every fact carries one of these tags, or has its level in a "Confidence" column.

| Tag | Meaning | How to use it |
|---|---|---|
| [High] | Read directly from the label or a datasheet, seen on real packs, or used by firmware that works with real packs | Rely on it |
| [Medium] | One credible source, not confirmed for this exact battery, or a single observation | Use it, but check before anything critical |
| [Low] | Concluded from indirect evidence, such as a blurry photo or a related product | Treat as a starting point |
| [Guess] | No source; a value was needed to make the model run | Replace it as soon as you can measure |
| [Unknown] | Nothing is known | Do not assume anything |
| [Model] | Describes the simulation, checked in its code or by running it | True for the model; says nothing about the real battery |

- A tag covers the statement or value directly before it. In a table without a "Confidence" column, each cell has its own tag.
- The levels are the author's judgement of the sources, not statistics.
- **The model has not been fitted to measurements on a real pack.** [Model]
- One healthy pack has been used at up to 150 W, about 3.2 A. [High] Statements about higher power rest on published data only.

**What the model is good for**

| Use | Confidence in the results |
|---|---|
| CAN frame format, activation logic | [High] |
| 1 A limit and its timing | [High] |
| Other trip and recovery times | [Medium] |
| Normal charging, constant current then constant voltage | [Medium] |
| Voltage under load up to about 3 A | [Low] |
| Voltage and heating at high power | [Guess] |
| Runtime near empty, short circuit, inrush, wrong wiring, fuses | Not usable, see section 8 |

## 2. Overview

| Fact | Confidence |
|---|---|
| Swappable battery, model RPH0002, made by Jinyun Reypu | [High] |
| Used in the Okai ES400B and ES600 scooters | [High] |
| Used by the rental company Tier | [High] |
| Label rating: 47 V, 14.7 Ah, 690.9 Wh | [High] |
| 13 cell groups in series | [High] |
| 3 cells in parallel per group, 39 in total | [High] |
| Cell type Samsung INR21700-50E | [Medium] |
| Full at 54.6 V (4.20 V per cell) | [High] |
| Cell limit when empty: 2.5 V, or 32.5 V for the pack | [High] for the cell, [Low] as the pack's real cut-off |
| Charger: up to 54.6 V and 5 A | [High] |
| Output limited to 1 A until activated over CAN | [High] |
| About 20 A continuous after activation | [Medium] |
| 1000 W limit after activation | [Medium]; the original author writes "probably" |
| CAN 2.0B, 250 kbit/s, 29-bit IDs | [High] |
| A variant with LG cells exists: 14.4 Ah, 676.8 Wh | [Medium] |

## 3. Hardware

### Connector

| Fact | Confidence |
|---|---|
| Original part HT-F-Z1460A with 14 slots | [High] |
| Reversible: tab *n* is connected to tab 15 − *n* inside the pack | [High] |

| Tabs | Signal | Use | Confidence |
|---|---|---|---|
| 1 + 14 | +BATT | Plus for charging and discharging | [High] |
| 2 + 13 | CAN-H | | [High] |
| 3 + 12 | CHG− | Charge minus | [High] |
| 4 + 11 | GND | Discharge minus | [High] |
| 5 + 10 | unused | Connected as a pair, purpose [Unknown] | [Medium] |
| 6 + 9 | CAN-L | | [High] |
| 7 + 8 | VSENSE | Output enable | [High] |

- The signals are confirmed by an open-source connector that works with real packs, and mostly by a labelled photo from a second source. [High]
- Which physical slot carries which tab number has not been checked with a meter. [Medium] Do that before connecting anything.
- The open-source connector limits the current into VSENSE to 50 µA for safety. [High] What the pin tolerates is [Unknown].

### Power path

```
cells + ───────────────────────────────────────────── +BATT
cells − ── current shunt ─┬─ discharge MOSFETs ─ fuse ─ GND
                          └─ charge MOSFETs ──── fuse ─ CHG−
```

| Fact | Confidence |
|---|---|
| Plus is shared; the battery switches the minus side | [High] |
| Separate paths for charging and discharging | [High] |
| Board RP-13S-35A-007 V1.1 | [High] for the photographed pack, [Medium] for others |
| Board potted in resin | [High] |
| 8 large MOSFETs | [Medium], counted from a photo |
| 6 of them for discharging, 2 for charging | [Low] |
| Separate charge and discharge fuses | [Medium], from the error codes |
| Position of the fuses in the drawing | [Low] |
| Fuse ratings | [Unknown] |
| Current shunt made of two resistors in parallel | [Medium], from a photo |
| Shunt value | [Unknown] |
| Controller from the STM32F0 family with read protection | [Low], seen on a different board by the same maker |
| Two cell temperature sensors, one MOSFET sensor, one controller sensor | [Medium], from the error codes |

**Consequences**

- Charging through GND bypasses the charge protection, because the discharge MOSFETs contain a diode that conducts in that direction. [Medium]
- With the output on, current can also flow into the pack through GND without protection. [High]
- At rest the charge path is open, and CHG− reads 0 V against +BATT until a charger is detected. [Medium]
- A charger that waits to see battery voltage may therefore never start. [Medium]

## 4. Behaviour

**Getting power out**

1. Tie VSENSE to +BATT and keep it there. The output turns on, limited to 1 A. [High]
2. Send the 4-frame activation sequence from section 5. The output then allows full power. [High]
3. Repeat the sequence every 5 s. [High] that this works; whether a longer interval is enough is [Unknown].

| Situation | What the battery does | Confidence |
|---|---|---|
| VSENSE floating | Output off | [High] |
| More than 1 A without activation | Output off after 5 s | [High] |
| After that trip | Output back on after 60 s | [High] |
| 24 A or 32 A when activated | Output off after 10 s, back on after 60 s | [High], observed |
| VSENSE tied to GND | Output resets periodically, light blinks red | [High] |
| Output switched off through VSENSE | Light turns red and clears after 10 min | [High] |
| Output on | The battery's own display is off | [High] |
| Charger connected | The percentage on the display blinks | [High] |
| Charger connected without activation | Charges normally | [Medium] |

A voltage measured on a switched-off output says nothing about the state of the pack. [Medium]

## 5. CAN interface

Classic CAN, 8 bytes per frame. [High] Bytes count from 0, data is in hex.

### Host to battery

| ID | Data | Purpose | Confidence |
|---|---|---|---|
| 0x03FF1605 | `01 00 00 00 00 00 00 00` | Status request | [High] |
| 0x03FF1602 | `F2 43 27 00 00 00 00 00` | Activation 1 of 4 | [High] |
| 0x02FF2602 | `98 40 EC DB 09 D1 69 0B` | Activation 2 of 4 | [High] |
| 0x03FF1602 | `02 3D 62 00 00 00 04 1A` | Activation 3 of 4 | [High] |
| 0x02FF2602 | `C4 1E BD 7F 24 E3 7E D3` | Activation 4 of 4 | [High] |

- Replaying these fixed frames works; no changing code is needed. [High]
- Sending a status request every 10 s works. [High]
- A status request expires after 15 s. [Medium]
- The same activation works on packs used by the rental company Bolt. [Medium]
- How to switch full power off again is [Unknown]. All-zero frames to the two activation IDs have no known effect. [Medium]

### Battery to host

Byte order is mixed: cell voltages are little-endian, all other 16-bit values are big-endian. [High]

| ID | Bytes | Content | Confidence |
|---|---|---|---|
| 0x05FF4602 | 0–7 | Cells 1–4, uint16 little-endian, mV | [High] |
| 0x05FF4603 | 0–7 | Cells 5–8, same format | [High] |
| 0x05FF4604 | 0–7 | Cells 9–12, same format | [High] |
| 0x05FF4605 | 0–1 | Cell 13, same format | [High] |
| 0x05FF4606 | 0, 1, 2 | Temperatures 1–3, one byte each, °C | [High] |
| 0x05FF4607 | 0, 1, 2 | Temperatures 4–6 | [High] |
| 0x05FF4608 | 1 | Temperature 7 (byte 1, not byte 0) | [High] |
| 0x05FF4609 | 0 | Output mode: 1 = 1 A only, 3 = full power | [High] |
| 0x05FF4609 | 2–3 | State of charge, uint16, 0.1 % | [High] |
| 0x05FF4610 | 2–3 | Pack voltage, uint16, mV | [High] |
| 0x05FF4610 | 6–7 | Pack current, int16, mA | [High] |
| 0x05FF4000 | 7 | 0x20 when above 1000 W in full mode | [High] |
| 0x05FF4001 | 3 | 0x04 when above 1 A in the 1 A mode | [High] |
| 0x05FF4400 | 2–3 | Counter, uint16 | [High] |
| 0x05FF4400 | 2–3 | Counts up about every 10 s, not exactly | [Medium] |

- Other values of the mode byte are [Unknown].
- The meaning of all bytes not listed is [Unknown].
- The sign of the current is [Unknown].
- How temperatures below 0 °C are sent is [Unknown].
- Which frames the battery sends without being asked is [Unknown].
- A current in mA as int16 cannot exceed ±32.8 A. [High]

**What the model assumes**

| Assumption | Confidence |
|---|---|
| Positive current means discharge | [Guess] |
| All 46xx frames are the answer to a status request | [Guess] |
| The 40xx and 4400 frames are sent once a second | [Guess] |
| Unknown bytes are 0 | [Guess] |
| The four activation frames must arrive in order | [Guess] |
| They must arrive within 1 s | [Guess] |

## 6. Firmware model and protections

The model works in steps of 10 ms. [Model] "Confidence" here says how well each rule matches the real battery.

### States

| State | Output | Mode byte |
|---|---|---|
| OFF | off [High] | 0 [Guess] |
| LIMITED | on, 1 A [High] | 1 [High] |
| FULL | on [High] | 3 [High] |
| LOCKOUT | off [High] | 0 [Guess] |
| SENSE_GND | 1 s on, 2 s off: cycling [High], times [Guess] | 1 [Guess] |

| From | To | When | Confidence |
|---|---|---|---|
| any | OFF | VSENSE floating | [High] |
| OFF | LIMITED | VSENSE tied to +BATT | [High] |
| OFF, LIMITED, FULL | SENSE_GND | VSENSE tied to GND | [High] |
| SENSE_GND | LIMITED | VSENSE tied to +BATT | [Medium] |
| LIMITED | LOCKOUT | More than 1 A for 5 s without a break | [High] |
| LOCKOUT | LIMITED | After 60 s, if VSENSE is tied to +BATT | [High] |
| LIMITED | FULL | Activation received | [High] |
| FULL | LIMITED | 15 s without a new activation | [Guess] |

| Rule in the model | Confidence |
|---|---|
| In LOCKOUT, tying VSENSE to GND is ignored | [Guess] |
| Activation counts only in LIMITED and FULL; earlier frames are lost | [Guess] |
| After a protection trip the state and mode byte stay the same while the output is off | [Guess] |
| 1000 W only sets a flag and does not limit the power | [Low], see section 8 |
| Charging does not depend on these states | [Medium] |

### Protections

"Blocks" is [Medium] for all rows. "Threshold", "For" and "Recovers" are tagged one by one.

| Code | Threshold | For | Recovers | Blocks |
|---|---|---|---|---|
| E16 | Charge > 6 A [Guess] | 1 s [Guess] | after 30 min [Medium] | charge |
| E17 | Any cell < 3.2 V [Medium] | 1 h [Medium] | pack > 46 V [Medium] | discharge |
| E18 | Pack < 32.5 V [Low] | 1 s [Guess] | pack > 40 V [Medium] | discharge |
| E19 | Any cell > 4.25 V [Medium] | 1 s [Guess] | pack < 53.5 V [Medium] | charge |
| E20 | Pack > 56.5 V [Medium] | 1 s [Guess] | pack < 52 V [Medium] | charge |
| E21 | Discharge > 25 A [Medium] | 10 s [High] | after 60 s [High] | discharge |
| E22 | Discharge > 40 A [Medium] | 2 s [Medium] | after 180 s [Medium] | discharge |
| E23 | Discharge > 60 A [Medium] | 0.32 s [Medium] | after 180 s [Guess] | discharge |
| E24 | Discharge > 100 A [Medium] | 0.4 ms [Medium] | after 180 s [Guess] | discharge |
| E25 | Cell > 55 °C while charging [Medium] | 5 s [Medium] | < 50 °C [Medium] | charge |
| E26 | Cell > 70 °C [Medium] | 5 s [Medium] | < 65 °C [Medium] | discharge |
| E27 | Cell < 0 °C while charging [Medium] | 5 s [Medium] | > 5 °C [Medium] | charge |
| E28 | Cell < −15 °C [Medium] | 5 s [Medium] | > −10 °C [Medium] | discharge |
| E29 | MOSFET > 110 °C [Medium] | 1 s [Guess] | < 80 °C [Medium] | both |

- E21: the error-code table says it recovers after 3 min. The model uses the 60 s observed on real packs. [High]
- E23 and E24: the error-code table says a charger must be connected to recover. [Medium] The model uses a fixed time instead.
- E24: the model needs one full 10 ms step to react, not 0.4 ms. [Model]
- Temperature recoveries must hold for 5 s. [Medium]
- The other recoveries that depend on a value must hold for the trip time, at most 5 s. [Guess]
- The model refuses to charge while any cell is below 2.0 V. [Guess]
- If several protections are active, the model reports the lowest code. [Guess]

**Error codes the model does not include.** They come from the same table for the ES400 scooter family.

| Codes | Meaning | Confidence |
|---|---|---|
| E01, E02, E03 | Fault in the protection chip, current measurement or flash memory | [Medium] |
| E04, E32 | Drop or impact detected | [Medium] |
| E05, E06 | Charge or discharge MOSFET fault | [Medium] |
| E07, E08 | Controller memory fault | [Medium] |
| E09 | Cell temperature sensors failed | [Medium] |
| E10 | Cells differ by more than 15 °C (no charging) or 25 °C (no discharging) | [Medium] |
| E11, E12 | Charge or discharge fuse blown | [Medium] |
| E13, E14 | Cell groups too far apart, or a cell connection broken | [Medium] |
| E15 | Configuration fault | [Medium] |
| E30 | Controller too hot | [Medium] |
| E31 | More than 1 A without CAN communication; the model covers this with LOCKOUT but reports no code | [Medium] |

## 7. Electrical and thermal model

Each of the 13 groups is a voltage source with a fast resistance and one slow resistance (RC pair). Positive current means discharge. [Model]

| Parameter | Value | Confidence | Basis |
|---|---|---|---|
| Cell capacity | 4.9 Ah, times 3 per group | [High] | Datasheet and label, for a new pack |
| Fast resistance per cell | 14 mΩ | [Medium] | Datasheet, AC value for a new cell |
| Connection resistance per group | 0.5 mΩ | [Guess] | |
| Slow resistance per cell | 10 mΩ | [Guess] | |
| Time constant of the slow part | 20 s | [Guess] | |
| Heat capacity per group | 210 J/K | [Low] | Estimated from the cell mass |
| Cooling per group | 0.15 W/K | [Guess] | |
| Resistance of the discharge MOSFETs | 0.6 mΩ | [Low] | Typical parts, count from a photo |
| Heat capacity and cooling of the MOSFETs | 5 J/K, 0.05 W/K | [Guess] | |
| Controller temperature | ambient + 5 °C | [Guess] | |
| Charger stops below | 0.3 A | [Guess] | |

**Resting voltage against state of charge.** The 100 % value is the cell's charging limit [High]. All other values are a generic curve for this cell chemistry, not measured on these cells [Low].

| Charge | Cell | Pack | Confidence |
|---|---|---|---|
| 0 % | 3.00 V | 39.0 V | [Low] |
| 5 % | 3.30 V | 42.9 V | [Low] |
| 10 % | 3.45 V | 44.9 V | [Low] |
| 20 % | 3.55 V | 46.2 V | [Low] |
| 30 % | 3.62 V | 47.1 V | [Low] |
| 40 % | 3.68 V | 47.8 V | [Low] |
| 50 % | 3.74 V | 48.6 V | [Low] |
| 60 % | 3.82 V | 49.7 V | [Low] |
| 70 % | 3.90 V | 50.7 V | [Low] |
| 80 % | 3.98 V | 51.7 V | [Low] |
| 90 % | 4.07 V | 52.9 V | [Low] |
| 100 % | 4.20 V | 54.6 V | [High] |

**Voltage drop under load, whole pack**

| Fact | Confidence for the real battery |
|---|---|
| 67 mΩ × current at once | [Low] |
| 110 mΩ × current after about a minute | [Guess] |

**Temperature channels.** The battery reports seven. [High] Which point each one measures is [Unknown]; the model uses:

| Channel | Source in the model | Confidence |
|---|---|---|
| 1 | Cell group 3 | [Guess] |
| 2 | Cell group 11 | [Guess] |
| 3, 4, 5 | Average of groups 3 and 11 | [Guess] |
| 6 | MOSFET | [Guess] |
| 7 | Controller | [Guess] |

### Runnable version

This models a pack with 13 identical groups, using only the Python standard library. It leaves out the firmware and the protections. It matches the Simulink model to within rounding. [Model]

```python
import math

# Tags give the confidence for the real battery.
SOC = [0, .05, .1, .2, .3, .4, .5, .6, .7, .8, .9, 1]
OCV = [3.00, 3.30, 3.45, 3.55, 3.62, 3.68, 3.74, 3.82, 3.90, 3.98, 4.07, 4.20]  # [Low], 4.20 [High]
NS = 13                                # groups in series [High]
TS = 0.01                              # time step in s [Model]
R0 = 0.014 / 3 + 0.0005                # fast resistance per group, ohm: cell [Medium], connection [Guess]
R1 = 0.010 / 3                         # slow resistance per group, ohm [Guess]
TAU = 20.0                             # its time constant in s [Guess]
CAP = 3 * 4.9 * 3600                   # capacity in As [High]
C_CELL, G_CELL = 210.0, 0.15           # J/K [Low], W/K [Guess]
R_FET = 0.0006                         # ohm [Low]
C_FET, G_FET = 5.0, 0.05               # J/K, W/K [Guess]
I_STOP = 0.3                           # charger stops below this current, A [Guess]


def ocv(soc):
    soc = min(max(soc, 0.0), 1.0)
    for i in range(len(SOC) - 1):
        if soc <= SOC[i + 1]:
            return OCV[i] + (OCV[i + 1] - OCV[i]) * (soc - SOC[i]) / (SOC[i + 1] - SOC[i])


class Pack:
    def __init__(self, soc=0.6, ambient=23.0):
        self.soc, self.v1, self.ambient = soc, 0.0, ambient
        self.t_cell = self.t_fet = ambient
        self.charge_done = False

    def step(self, load_a=0.0, charger=False, charger_v=54.6, charger_a=5.0):
        """Advance by TS. Returns (pack voltage, current); positive current = discharge."""
        e = ocv(self.soc)
        i_chg = 0.0
        if not charger:
            self.charge_done = False   # switching the charger off re-arms it
        elif not self.charge_done:
            i_chg = min(max((charger_v - NS * (e - self.v1)) / (NS * R0), 0.0), charger_a)
            if i_chg < I_STOP and i_chg < charger_a:
                self.charge_done, i_chg = True, 0.0
        i = load_a - i_chg
        a = math.exp(-TS / TAU)
        self.v1 = self.v1 * a + R1 * (1 - a) * i
        self.soc -= i * TS / CAP
        volts = NS * (e - self.v1 - R0 * i)
        heat = i * i * R0 + self.v1 ** 2 / R1
        self.t_cell += TS / C_CELL * (heat - G_CELL * (self.t_cell - self.ambient))
        self.t_fet += TS / C_FET * (i * i * R_FET - G_FET * (self.t_fet - self.ambient))
        return volts, i


if __name__ == "__main__":
    pack = Pack(soc=0.6)
    for n in range(120001):
        t = n * TS
        load = 0.0 if t < 5 else 3.2 if t < 300 else 22.0 if t < 900 else 0.0
        volts, amps = pack.step(load)
        if n in (0, 29900, 30100, 42000, 89900, 120000):
            print(f"{t:6.0f} s  {amps:5.1f} A  {volts:.2f} V  {pack.soc * 100:.1f} %  {pack.t_cell:.0f} C")
```

### Reference results

From the full Simulink model, for checking your own version. They are not measurements.

**Discharge from 60 %, activated:** 3.2 A from 5 s, 22 A from 300 s, no load from 900 s, 23 °C ambient. The real battery may switch off during the 22 A part, see section 8.

| Time | Current | Pack voltage | Charge | Cell temperature | Confidence |
|---|---|---|---|---|---|
| 0 s | 0 A | 49.66 V | 60.0 % | 23 °C | [Model] |
| 299 s | 3.2 A | 49.12 V | 58.2 % | 23 °C | [Model] |
| 301 s | 22 A | 47.81 V | 58.2 % | 23 °C | [Model] |
| 420 s | 22 A | 46.53 V | 53.2 % | 25 °C | [Model] |
| 899 s | 22 A | 44.89 V | 33.3 % | 32 °C | [Model] |
| 1200 s | 0 A | 47.32 V | 33.3 % | 31 °C | [Model] |

**Charge from 90 %, charger on at 1 s**

- 5 A until the pack reaches 54.6 V after about 12 min, then falling current. [Model]
- The charger stops after about 28 min at 99.8 %. [Model]

**1.5 A without activation, from 1 s**

- The output switches off at 6 s, comes back at 66 s, and switches off again at 71 s. [Model]
- The real battery follows the same 5 s and 60 s pattern. [High]

## 8. Known errors of the model

What the model does is [Model] in every row. The last column rates the claim that the real battery differs.

| # | What the model does | Real battery | Confidence |
|---|---|---|---|
| 1 | Keeps delivering below 0 %, until E17 trips one hour after a cell drops below 3.2 V. From 5 % at 3.2 A that is about 2.6 Ah too much. | Cannot deliver charge it does not have | [High] |
| 2 | Does not trip at 24 A, because E21 starts above 25 A | Was seen switching off after 10 s at 24 A | [High] |
| 3 | Delivers more than 1000 W without limit, for example 22 A | May switch off; the 24 A trip could be a power limit | [Low] |
| 4 | E18 would need about 59 A to trip on an empty pack, which rests at 39 V | Voltage falls towards 32.5 V when empty | [High] |
| 5 | Load is a fixed current, so short-circuit and inrush currents cannot be predicted | Current depends on voltage and resistance | [High] |
| 6 | Pack voltage is the sum of the cells | Lower at the connector, due to MOSFETs, shunt, fuse and wiring | [High] |
| 7 | State of charge is exact, without sensor noise | Has estimation and sensor errors | [High] |
| 8 | No self-discharge or ageing | Both happen | [High] |
| 9 | No cell balancing | Whether the battery balances its cells is [Unknown] | [Unknown] |
| 10 | Charger current is calculated as if there were no load | Load and charger influence each other | [High] |
| 11 | 710 Wh from 100 % to 0 % at 3.2 A | 690.9 Wh on the label | [High] |

For runtime estimates, stop counting at 0 %.

## 9. Open questions

| Question | Best assumption so far | How to find out |
|---|---|---|
| Which frames are sent unasked, and what do the unknown bytes mean? | None of the 46xx frames [Guess] | Record the bus while listening only, then with status requests and a changing load |
| Which sign does the current have? | Discharge is positive [Guess] | Record once while charging and once while discharging |
| How long does activation last? | 15 s [Guess] | Stop sending it and time the change of the mode byte |
| What is the overload limit: 25 A, or 1000 W? | 25 A [Medium], but see section 8 | Raise the load in steps between 18 and 26 A, with suitable equipment |
| What is the real resting voltage curve? | Table in section 7 [Low] | Slow discharge with pauses, recorded over CAN |
| What are the real resistances? | 67 and 110 mΩ [Low] | Load steps, for example up to 3 A |
| Does the 1 A mode run through a resistor? | No [Guess] | Compare the output voltage at 0 A and 0.5 A without activation; a drop of more than a few hundred mV points to one |
| Which temperature channel is which? | Table in section 7 [Guess] | Warm one spot gently and see which value moves |

## 10. Safety

This file is no proof that something is safe on real hardware. A lower confidence level never makes a warning optional.

- A lithium-ion pack of this size can cause a serious fire. [High]
- Charge only between +BATT and CHG−, never through GND, because that bypasses the charge protection. [Medium]
- Put a fuse in the output. Once activated, it can deliver more than 20 A. [High]
- Do not connect packs in parallel without balancing them first. [High]
- Do not bypass the battery electronics. That removes the over-current and low-voltage protection. [High]
- Do not charge a deeply discharged or damaged pack. [High]

## 11. Sources

| Source | Used for | Reliability |
|---|---|---|
| kingkevin, RPH0002 connector board, firmware and schematic: https://git.cuvoodoo.info/kingkevin/board/src/branch/RPH0002_connector | CAN frames, activation, connector, 1 A mode, observed trips | [High], used with real packs |
| Rating label of an RPH0002 pack | Ratings, maker, cell arrangement | [High] |
| Samsung SDI, INR21700-50E specification V1.0 | Cell limits, capacity, resistance | [High] |
| Levy Electric, Okai ES400 error codes: https://support.levyelectric.com/articles/25336503694868-Okai-ES400-Error-Codes | Protections, error codes | [Medium], for the scooter family, not this exact battery |
| Levy Fleets, Okai ES600: https://fleets.levyelectric.com/vehicles/okai-es600 | LG variant, potted electronics | [Medium] |
| "Unlock Your Electricity" brochure, 2024: https://infokiosques.net/IMG/pdf/unlock_your_electricity-32p-a4-page-par-page.pdf | Board name, power path, connector check | [High] for names and wiring, [Medium] for photo details |
| TI E2E forum, thread 1500836: https://e2e.ti.com/support/power-management-group/power-management/f/power-management-forum/1500836 | Charge pins at 0 V | [Medium], one observation |
| EEVblog forum, Okai battery electronics: https://www.eevblog.com/forum/reviews/okay-es200-lithium-battery-bms/ | Controller family | [Low], different board |

Okai, Tier, Bolt, Samsung and the other names belong to their owners. This project is not connected to them.
