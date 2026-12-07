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

## Technical plan

*Approved on 7 December 2026.*

```text
Laptop reads the held control   →   ESP32 relays   →   Motor board checks freshness
Laptop sees what was accepted   ←   ESP32 relays   ←   Board sends status and keepalive

Inside the motor board
  speed + steering → mixer → RPM cap and ramp per wheel → output gate → wheels
                                                              ↑
                              armed + unexpired keepalive + healthy motors
```

The project’s `speed-ramp-limits` branch currently matches EFeru revision `4f141cbc`. At the milestone 2 handoff, record the donor board, working firmware revision, saved settings and the laptop and ESP32 programs. Confirm that commands and feedback both cross the wired serial link (UART). The file references below apply to this EFeru revision. [Serial build profile](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L325)

### How a held button stays live

The motor board sends a numbered keepalive ping to the laptop through the ESP32. The laptop can send **several updates per ping**. Its input loop reads the control for each update, so it can report a press or release as soon as it happens. The ESP32 relays messages in both directions. If the laptop freezes while **Forward** is held, repeating its last message must let drive expire.

Each update carries the protocol version, session, ping number, sample number and current control, with a checksum covering those fields. The sample number increases across the whole session, including when a new ping arrives. The board acknowledges the newest valid sample and ignores old-format, damaged, duplicate and out-of-order updates. For example, once sample 8 reports **released**, a late sample 7 reporting **Left held** cannot restart the turn. [Existing UART frame](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/util.h#L38) · [Existing receive handler](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1294)

Each ping expires a fixed time after the motor board **issued** it. All updates for that ping share its original deadline. Continuing drive beyond it requires a fresh laptop sample answering a newer ping before the current permission expires. Use a monotonic timer that keeps running if the serial loop stalls and compare times across counter rollover. Leave room inside the declared withdrawal deadline for the longest delay between expiry and both outputs switching off.

At power-up, expiry or reconnection, start with both outputs inhibited and discard the old session and ramp state. Give the new session an identifier distinct from earlier sessions, including after a board reset. Check expiry before accepting a waiting packet. To drive again, the laptop must observe the control released, send neutral, then report a new press. Reconnecting with **Forward** still held leaves the wheels unpowered.

### Where the motor board enforces the limits

| Change in the candidate firmware | What it enforces |
|---|---|
| Use the serial profile (`VARIANT_USART`) with field-oriented speed control (`FOC_CTRL` and `SPD_MODE`). The stock default requests voltage control. Apply the firmware ceiling after loading saved settings and prevent calibration or another input mode from raising it. Keep the existing motor, current and battery protections. [Control defaults](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L156) · [Saved limits](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L300) | Express the ceiling in wheel RPM. Convert using the effective limit of each speed controller. An invalid configuration keeps both outputs inhibited. |
| Keep the existing steering mixer. Apply the final RPM cap and ramp **after** it produces the two wheel requests. Upstream smooths speed and steering before mixing them. [Input ramp and wheel outputs](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/main.c#L329) | Limit each wheel in both directions. A pivot reverses one wheel. Each commanded reversal passes through zero at the declared RPM/s. Use elapsed time with fractional steps at low speeds and prevent a missed update from producing a catch-up jump. |
| Check the deadline in the motor-output update, which can run while the foreground serial loop is stalled. Both motors read the same accepted command and deadline. At expiry disable drive on both outputs, clear the stored targets and reset the ramp. [Motor enable and output switching](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/bldc.c#L136) | Expiry takes priority over the normal acceleration ramp. The board must remove propulsion within the declared deadline. A raised wheel may keep spinning after that point. |

### What to record on the raised-wheel rig

Before each run, record the firmware revision and the three provisional limits in **RPM per wheel, RPM/s and milliseconds to withdraw drive**.

1. **Speed and ramp.** Log board time, requested motion, both final wheel targets, both measured wheel speeds and drive-enable state. Existing UART feedback reports wheel speeds and echoes the input. Add final targets and enable state. Check the change in each target per unit time against the ramp limit. Compare both wheel speeds with an independent tachometer during a full forward request, each pivot and direction changes. If either wheel overshoots the bench cap, lower the commanded ceiling and repeat. [Existing feedback](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/main.c#L522)
2. **Loss of control.** First hold a constant command with live updates. Separately unplug UART, freeze laptop input while the ESP32 repeats the last frame, and interrupt only the return path. Measure time from the last fresh exchange to both outputs switching off. For example, a logic analyser can capture a marker for an accepted update and both wheel-drive signals even with UART unplugged. Compare the interval with the declared deadline. Record coast-to-rest separately.
3. **Restart.** Deliver an old packet after expiry, reconnect while still holding the button, and power-cycle with the saved settings. Both wheels must stay unpowered until release and a new press. Repeat the speed, ramp and expiry checks after the power cycle.
4. **Several updates per ping.** Repeat the same hold with evenly spaced updates and with updates arriving in a burst. Both runs must obey the same per-wheel RPM/s cap. Deliver an older **Left held** after a newer **released** and verify the turn stays cancelled. In a separate run, keep sending new held samples for a single ping and verify that drive expires at its original deadline.

## Alternatives considered

| Alternative | Milestone 3 decision | Reason |
|---|---|---|
| **One reply per ping** | Rejected by author | The board would track only one reply. Once that reply is used, a release or a new Nav2 speed request has to wait for the next ping. Several updates let the sender forward a change immediately, including a zero-speed request from Nav2’s Collision Monitor. The actual time saved on the Pi-to-board link still needs measurement. [Nav2 Collision Monitor](https://github.com/ros-navigation/navigation2/blob/jazzy/nav2_collision_monitor/README.md#design) |
| **Rely on the stock serial timeout** | Fails the approved frozen-laptop test | The timer detects an unplugged UART, but the stock receiver also resets it for every valid copy of the last command. An ESP32 repeating **Forward** could keep both wheels powered after the laptop freezes. [EFeru serial receive handler](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1294) |
| **Move one short step per press** | Early fallback, set aside | Repeated presses would interrupt steady driving. A timed step would still need a reliable end on the motor board and protection against an old packet starting another step. The approved bench goal is continuous motion while a live operator holds the control. |
| **Put the Raspberry Pi on the motor UART now** | Deferred to optional milestone 5 | The ESP32 already has this role in the milestone 2 setup. It can exercise the firmware limits on the bench. The Pi takes over the UART when driver assistance is added so it can veto unsafe requests. [Build milestones](../concepts_brief.md#build-milestones) |
| **Keep the Wii-controlled couch firmware** | Depends on the donor board | The couch setup is a working reference for the wiring. Record its configuration and check EFeru compatibility on the actual board. Whichever firmware runs milestone 3 must demonstrate the per-wheel speed cap, ramp and keepalive expiry. [Firmware options in the brainstorm](../concepts_brief.md#alternatives-weighed) |
