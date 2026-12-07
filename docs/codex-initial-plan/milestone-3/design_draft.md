# Milestone 3 — Wheel speed, acceleration and loss of control

**Author** Ball pit build team · **Status** Draft · **Date** 7 December 2026

## Overview

Use the milestone 2 setup with the wheels raised. The operator’s laptop sends commands over the Wi-Fi hotspot to the ESP32, which controls the hoverboard motor board. The motor-board firmware must cap both wheels at a very low speed, limit how quickly it commands them to accelerate, and withdraw drive when the operator’s keepalive expires. [Project brainstorm](../concepts_brief.md) · [Vehicle test plan](../../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

## The problem

A laptop can freeze while its last request is “Forward.” The ESP32 can still be running and sending that same request. In the EFeru firmware under consideration, each valid serial frame resets the receive timeout, even if its contents repeat. A steady, deliberately held command and a frozen command can therefore look identical at the motor board. The design has to preserve evidence that the operator is still in control. The donor board and installed firmware still need to be identified on the milestone 2 rig. [Candidate firmware’s serial receive handler](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1294)

## Goals

| Wheel-bench check | What must be observable |
|---|---|
| **Speed** | Even at full requested input, each powered wheel stays within the agreed bench speed cap. Measure both wheels in RPM during straight travel commands and pivots in both directions. |
| **Acceleration** | A sudden input change produces a bounded ramp in each wheel’s commanded speed. Record the requested and applied speeds over time and compare them with measured wheel RPM, including when starting a pivot. |
| **Keepalive expiry** | A held command can continue at constant speed while fresh operator keepalives reach the board. Unplug the motor serial link, then run a separate test where laptop updates stop while the ESP32 keeps sending the old command. In both cases, drive at both wheels must be withdrawn within the agreed deadline after the last fresh end-to-end keepalive. Restart requires fresh operator input. |

Set and record provisional bench limits in RPM, RPM per second and milliseconds before testing. Repeat the checks after a power cycle with the board’s saved settings. Record when propulsion is withdrawn separately from when the wheels finish coasting.

## Non-goals

Milestone 2 supplies the working control link. Milestone 4 measures the loaded platform’s acceleration, pivot sweep and stopping distance on the floor. Those measurements determine the operating limits for the assembled vehicle. The broader design and later milestones stay in the [original concepts brief](../concepts_brief.md#build-milestones).
