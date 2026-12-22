---
title: "Hoverboard mainboard component database (13S / 54.6 V check)"
board: "Hoverboard mainboard, schematic family 20150722, board marking 20150911"
schematic: "https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf"
rows: 39
last_updated: 2026-12-22
related:
  - 48v-component-check.md
---

# Hoverboard mainboard component database

One row per component group on the 20150722 schematic, checked against a full 13S pack (54.6 V). Row IDs (C01–C39) are stable references for issues and commits; they are not schematic designators.

## Status counts

- OK: 14
- Unaffected: 19
- Tight: 2
- Check: 4
- Unknown part: 0

## Column definitions

| Column | Meaning |
|---|---|
| ID | Stable row ID in this file |
| Part | Part type and marking as identified |
| Ref (20150722 schematic) | Designator(s) on the schematic; "per phase" = 6×, "per side" = 2× |
| Qty | Number of parts in the group (blank = several, not counted) |
| Status at 13S | One of the values below |
| Function | What the part does in the circuit |
| Rail | Supply net the part sits on (+BATT = full battery voltage; VSW = 12–15 V buck output) |
| Key ratings | Datasheet limits that matter for this check |
| Stress at 54.6 V | Voltage, power or current the part sees on a full 13S pack |
| Datasheet / source | Where the rating comes from |

## Status values

| Status | Meaning |
|---|---|
| OK | Rated for 54.6 V with margin; no action |
| Unaffected | Not exposed to battery voltage (regulated rail); no action for 13S |
| Tight | Within rating but with little margin (above about 80 % of rated voltage); replace or verify by measurement |
| Check | Rating unknown from the schematic; read the marking or measure on the real board |
| Unknown part | Part could not be identified (no rows use this value at present) |

## Components

| ID | Part | Ref (20150722 schematic) | Qty | Status at 13S | Function | Rail | Key ratings | Stress at 54.6 V | Datasheet / source |
|---|---|---|---|---|---|---|---|---|---|
| C01 | XT60 connector (Amass) | Main power input (hack adapter) | 1 | OK | Battery input | +BATT | 30 A continuous, 60 A for 1 min, 500 V DC, 0.55 mΩ | 54.6 V; pack limit 20 A | [XT60 spec sheet](https://mrsdprojects.ri.cmu.edu/2025teamb/wp-content/uploads/sites/84/2025/05/xt60.pdf) |
| C02 | STP110N8F6 N-MOSFET, TO-220 | V0, V1 per phase | 12 | OK | Half-bridge switches, both motors | +BATT | V_DS 80 V, I_D 110 A, R_DS(on) ≤ 6.5 mΩ, V_GS ±20 V, Q_g 150 nC | 68 % of V_DS before switching overshoot | [STP110N8F6 (DigiKey)](https://www.digikey.de/en/products/detail/stmicroelectronics/STP110N8F6/5455752) |
| C03 | Electrolytic 47 µF 63 V | C0 per phase (circled in photo) | 6 | Tight | Local DC-link decoupling per half-bridge | +BATT | 63 V rated; surge rating typically 79 V | 87 % of rated voltage | [63 V cap with 79 V surge](https://richeycap.com/?p=14493) |
| C04 | Electrolytic, 63 V, value not documented | 4 bulk caps at board top (not in schematic) | 4 | Tight | Main DC-link capacitors | +BATT | 63 V rated | 87 % of rated voltage | [EFeru wiki: Battery](https://github.com/EFeru/hoverboard-firmware-hack-FOC/wiki/Battery) |
| C05 | Ceramic capacitor | C4 per phase | 6 | Check | HF decoupling across each half-bridge | +BATT | Value and voltage not given | Unknown; replace with 100 V parts if unsure | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C06 | Resistor 10 kΩ | R11 per phase | 6 | Check | Phase node to bridge ground | +BATT | Package and power rating not given | 149 mW at 50 % duty, 298 mW with phase held high (88/176 mW at 42 V) | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C07 | Shunt 7 mΩ | R0NL, R0N1L, R0NR, R0N1R | 4 | Unaffected | DC-link current shunts, two in parallel per side (3.5 mΩ) | −BATT return | Power rating not given | Voltage-independent | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C08 | MMBT5551 NPN, SOT-23 | Q1 per phase | 6 | OK | High-side level shifter | +BATT + bootstrap | V_CEO 160 V, I_C 600 mA, P 300 mW | About 70 V (bus plus bootstrap) | [MMBT5551 (DigiKey)](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) |
| C09 | 1N4007 rectifier | D0 per phase | 6 | OK | Bootstrap diode | VSW to bootstrap | V_RRM 1000 V, I_F 1 A, V_F 1.1 V, slow recovery | 54.6 V reverse | [1N4007 (Vishay)](https://assets.rs-online.com/v1698967669/Datasheets/13e6e46c15cf22864bd07ab7e9c4439c.pdf) |
| C10 | Electrolytic 47 µF | C1 per phase | 6 | Unaffected | Bootstrap capacitor | Bootstrap (≈ VSW) | Voltage not given | About 14 V at any pack voltage (fed from VSW); any rating of 25 V or more is fine | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C11 | L8550H PNP (LRC), SOT-23 | Q0, Q2 per phase | 12 | Unaffected | Floating high-side driver | Bootstrap (≈ VSW) | V_CEO 25 V, I_C 1.5 A, P 225 mW | About 15 V | [L8550HRLT1G (LCSC)](https://lcsc.com/product-detail/Bipolar-BJT_LRC-L8550HRLT1G_C67247.html) |
| C12 | L8550H PNP (LRC), SOT-23 | Q3 per phase | 6 | Unaffected | Low-side gate pull-up | VSW | V_CEO 25 V, I_C 1.5 A, P 225 mW | About 15 V | [L8550HRLT1G (LCSC)](https://lcsc.com/product-detail/Bipolar-BJT_LRC-L8550HRLT1G_C67247.html) |
| C13 | L8050H NPN (LRC), SOT-23 | Q4, Q5 per phase | 12 | Unaffected | Low-side driver input and gate pull-down | VSW / +3.3 V | V_CEO 25 V, I_C 1.5 A, P 300 mW | About 15 V | [L8050HRLT1G (LCSC)](https://lcsc.com/product-detail/Bipolar-BJT_LRC-L8050HRLT1G_C78092.html) |
| C14 | 1N4148WS switching diode | D1 per phase | 6 | Unaffected | High-side gate charge path | Bootstrap | V_RRM 75 V, V_RSM 100 V, I_F 150 mA, t_rr 4 ns | About 15 V | [1N4148WS (onsemi)](https://www.onsemi.com/download/data-sheet/pdf/1n4148ws-d.pdf) |
| C15 | 1N4007 rectifier | D1 (connectors) | 1 | OK | Power button to SUPPLY_EN | +BATT divider | V_RRM 1000 V, I_F 1 A | Below 4 V | [1N4007 (Vishay)](https://assets.rs-online.com/v1698967669/Datasheets/13e6e46c15cf22864bd07ab7e9c4439c.pdf) |
| C16 | Resistors 30 kΩ / 2 kΩ, 51 kΩ | R1, R3, R2 (connectors) | 3 | OK | Power button divider, sense to PA1 | +BATT | — | 3.41 V on PA1 (pin limit 3.6 V) | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C17 | 6A10 rectifier | Charge port diode | 1 | OK | Charge input to +BATT | +BATT | V_RRM 1000 V, I_F 6 A; obsolete part | 54.6 V | [6A10 (DigiKey)](https://www.digikey.de/en/products/detail/smc-diode-solutions/6A10/5993173) |
| C18 | MMBT5551 NPN, SOT-23 | Q7 (connectors) | 1 | OK | Charger detect to PA12 | Charge port divider | V_CEO 160 V | Low; behind R58 51 kΩ / R57 1.5 kΩ | [MMBT5551 (DigiKey)](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) |
| C19 | TIP127 PNP Darlington, TO-220 | Q2 (supplies) | 1 | OK | Power latch | +BATT | V_CEO 100 V, I_C 5 A, V_CE(sat) 2 V at 3 A | 54.6 V | [TIP127 (onsemi)](https://www.onsemi.com/products/discrete-power-modules/darlington-transistors/tip127) |
| C20 | MMBT5551 NPN, SOT-23 | Q1 (supplies) | 1 | OK | Latch drive from SUPPLY_EN / PA5 | +BATT via R7 10 kΩ | V_CEO 160 V | 54.6 V | [MMBT5551 (DigiKey)](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) |
| C21 | Resistors 15 kΩ + 15 kΩ / 1 kΩ | R53, R54 / R55 | 3 | OK | Battery voltage sense to PC2 | Switched +BATT | ADC full scale 3.3 V ↔ 102 V | 1.76 V at the pin | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C22 | Electrolytic, value not readable | C01 | 1 | Check | Buck input capacitor | Switched +BATT | Voltage not readable | 54.6 V | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C23 | TIP127 PNP Darlington, TO-220 | Q3 (supplies) | 1 | OK | Switch of the discrete VSW buck | Switched +BATT | V_CEO 100 V, I_C 5 A, V_CE(sat) 2 V at 3 A | 54.6 V | [TIP127 (onsemi)](https://www.onsemi.com/products/discrete-power-modules/darlington-transistors/tip127) |
| C24 | MMBT5551 NPN, SOT-23 | Q4, Q5 (supplies) | 2 | OK | Buck control | Switched +BATT | V_CEO 160 V | Up to 54.6 V | [MMBT5551 (DigiKey)](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) |
| C25 | RS3M fast rectifier, SMC | D3 (supplies) | 1 | OK | Buck freewheel diode | Switched +BATT | V_RRM 1000 V, I_F 3 A, V_F 1.3 V, t_rr ≤ 500 ns | 54.6 V | [RS3M (Diodes Inc.)](https://www.diodes.com/part/view/RS3M) |
| C26 | BZT52C5V1S zener, SOD-323 | D4 (supplies) | 1 | Unaffected | Buck feedback reference | VSW | V_Z 5.1 V, 200 mW | — | [BZT52C5V1S (LCSC)](https://www.lcsc.com/product-detail/C151348.html) |
| C27 | Inductor, value not given | L (supplies) | 1 | Check | Buck inductor | VSW | Value and current rating not given | Ripple current rises with input voltage | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C28 | Electrolytic, value not readable | C3 (supplies) | 1 | Unaffected | Buck output (VSW) | VSW | Voltage not readable | About 15 V | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C29 | L7805 linear regulator | U1 | 1 | Unaffected | +5 V regulator | VSW in | V_in max 35 V, I_out 1.5 A | Input stays at VSW | [L7805 (Arrow)](https://www.arrow.com/en/products/l7805cv/stmicroelectronics.html?region=europe) |
| C30 | AMS1117-3.3 LDO | U2 | 1 | Unaffected | +3.3 V regulator | +5 V in | V_in max 15 V, dropout ≤ 1.3 V | Input 5 V | [AMS1117 datasheet](https://files.waveshare.com/upload/b/b8/AMS1117-datasheet.pdf) |
| C31 | STM32F103RCT6 MCU, LQFP64 | U3 | 1 | Unaffected | Controller (FOC firmware) | +3.3 V | Cortex-M3 72 MHz, 256 KB flash, 48 KB SRAM, 2.0–3.6 V, 3 × 12-bit ADC | No pin sees bus voltage directly | [STM32F103RC (ST)](https://www.st.com/en/microcontrollers-microprocessors/stm32f103rc.html) |
| C32 | Dual op-amp, marking SD51 1548C (no logo; LM358 or LMV358 type) | U4 L/R | 2 | Unaffected | Phase current amplifiers | +3.3 V | Part not identified; needs single 3.3 V supply, input range to ground, standard SOP-8 dual pinout | Not directly affected: runs from 3.3 V. Phase input via 40 kΩ is clamped by 1N4148; clamp current rises from 0.97 to 1.3 mA | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C33 | Dual op-amp, marking A42S FYFh (not found on the 20150911 board) | U5 | 1 | Unaffected | DC-link current amplifiers | +3.3 V | Part not identified; may be missing or substituted on this board | Not affected: runs from 3.3 V and sees only the shunt voltage | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C34 | 1N4148WS switching diode | D4, D5 per side (phase sense) | 4 | Unaffected | Op-amp input clamps | +3.3 V | V_RRM 75 V, I_F 150 mA | About 1.3 mA clamp current at 54.6 V | [1N4148WS (onsemi)](https://www.onsemi.com/download/data-sheet/pdf/1n4148ws-d.pdf) |
| C35 | MMBT5551 NPN, SOT-23 | Q2L, Q2R (current sense) | 2 | Unaffected | Overcurrent comparators | +3.3 V | V_CEO 160 V | — | [MMBT5551 (DigiKey)](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) |
| C36 | 1N4007 rectifier | DOAL1 (connectors) | 1 | Unaffected | Hall sensor supply feed | +5 V | V_RRM 1000 V, I_F 1 A | — | [1N4007 (Vishay)](https://assets.rs-online.com/v1698967669/Datasheets/13e6e46c15cf22864bd07ab7e9c4439c.pdf) |
| C37 | Resistors 2.2 kΩ / 3.3 kΩ, capacitors | R16–R21, C7–C9 L/R |  | Unaffected | Hall signal pull-ups and RC filters | +3.3 V | — | — | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |
| C38 | MMBT5551 NPN, SOT-23 | Q6 (MCU sheet) | 1 | Unaffected | Buzzer driver from PA4 | VSW | V_CEO 160 V | — | [MMBT5551 (DigiKey)](https://www.digikey.com/en/products/detail/diodes-incorporated/MMBT5551-7-F/1154713) |
| C39 | 1N4148 diode | D1AR (MCU sheet) | 1 | Unaffected | Buzzer flyback diode | VSW | — | — | [Schematic 20150722](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/master/docs/20150722_hoverboard_sch.pdf) |

## Notes

- Source of truth while this repo is being set up: the Claude Sheet "Hoverboard mainboard component database", exported 2026-12-22.
- Values marked "not given" or "not readable" are not in the schematic and must be read from the board.
- Actions for the Tight and Check rows are in [48v-component-check.md](48v-component-check.md), section "Component database".
