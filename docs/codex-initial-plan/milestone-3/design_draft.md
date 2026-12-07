# Milestone 3 — Wheel speed, acceleration and loss of control

**Author** Ball pit build team · **Status** Draft · **Date** 7 December 2026

## Overview

Use the milestone 2 setup with the wheels raised. The ESP32 checks the operator’s laptop input over hotspot Wi-Fi and stops sending motor commands when that input goes stale. The hoverboard motor board caps each wheel’s speed and acceleration ramp. Its stock serial timeout withdraws drive when valid commands stop arriving. [Project brainstorm](../concepts_brief.md) · [Vehicle test plan](../../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

## The problem

A laptop can freeze while its last request is **Forward**. Every valid serial command resets the EFeru timeout, including an identical copy or a zero-speed command. The team accepts that a faulty sender repeating an old **Forward** can keep the wheels driven. We rely on the ESP32, and later the Raspberry Pi when it owns the motor UART, to discard stale movement and stop transmitting. [Candidate firmware’s serial receive handler](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1294)

## Goals

| Wheel-bench check | What must be observable |
|---|---|
| **Speed** | Even at full requested input, each powered wheel stays within the agreed bench speed cap. Measure both wheels in RPM during straight travel commands and pivots in both directions. |
| **Acceleration** | A sudden input change produces a bounded ramp in each wheel’s commanded speed. Record the requested and applied speeds over time and compare them with measured wheel RPM, including when starting a pivot. |
| **Loss of input** | Freeze the laptop while **Forward** is held. Leave the ESP32 running and the serial cable connected. Verify that command transmission ceases and measure when each wheel loses drive. Both must meet the predeclared deadline from the last fresh operator input. Separately unplug UART to exercise the stock timeout directly. Restart requires fresh operator input. |

Set and record provisional bench limits in RPM, RPM per second and milliseconds before testing. Repeat the checks after a power cycle with the board’s saved settings. Record when propulsion is withdrawn separately from when the wheels finish coasting.

## Non-goals

Milestone 2 supplies the working control link. Milestone 4 measures the loaded platform’s acceleration, pivot sweep and stopping distance on the floor. Those measurements determine the operating limits for the assembled vehicle. The broader design and later milestones stay in the [original concepts brief](../concepts_brief.md#build-milestones).

## Technical plan

*The team approved the stock serial timeout and the revised laptop-freeze test on 7 December 2026.*

```text
Laptop control + keepalive → ESP32 checks freshness → stock UART commands → motor board
Laptop sees link status    ← ESP32 checks feedback  ← stock UART feedback ← motor board

Live input    → motor board mixes speed and steering → caps and ramps each wheel
Frozen laptop → ESP32 stops sending commands → board times out → both wheels lose drive
```

The project’s `speed-ramp-limits` branch currently matches EFeru revision `4f141cbc`. At the milestone 2 handoff, record the donor board, working firmware revision, saved settings and the laptop and ESP32 programs. Confirm that commands and feedback both cross the wired serial link (UART). The file references below apply to this EFeru revision. [Serial build profile](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L325)

### Who decides whether a command is still live

The ESP32 is the only motor UART sender on the milestone 3 rig. It uses its own clock to check that the laptop’s controls and the motor board’s feedback are both fresh. Only the laptop’s live control loop can renew a held movement. It can send several movement updates between application keepalives. The ESP32 uses the latest fresh state from that control session. A duplicate or delayed movement cannot renew a hold or undo a release. The stock UART command contains a start marker, steering, speed and a checksum. [EFeru serial command](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/util.h#L38)

When input or return feedback expires, the ESP32 cancels the hold and discards queued movement. If the link is usable it may send one final neutral command, then it stops **all UART command frames**, including periodic zeros. At startup and after expiry or reconnection, the sender must observe the control released before a new press can drive.

When the Pi takes over the UART, it checks each controlling device’s keepalive separately. Another user’s pings cannot keep a stale driver or a stale navigation command moving. An authenticated supervisor or unblocked guest can **Stop** even with an old or mismatched driving ping. The Pi applies that person’s brake, cancels pending movement and requests zero speed immediately. Driving still requires all brakes released and fresh authority. The website and Nav2 enter in their respective later milestones.

### Where the motor board enforces the limits

| Change in the candidate firmware | What it enforces |
|---|---|
| Use the serial profile (`VARIANT_USART`) with field-oriented speed control (`FOC_CTRL` and `SPD_MODE`). The stock default requests voltage control. Apply the firmware ceiling after loading saved settings and prevent calibration or another input mode from raising it. Keep the existing motor, current and battery protections. [Control defaults](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L156) · [Saved limits](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L300) | Express the ceiling in wheel RPM. Convert using the effective limit of each speed controller. An invalid configuration keeps both outputs inhibited. |
| Keep the existing steering mixer. Apply the final RPM cap and ramp **after** it produces the two wheel requests. Upstream smooths speed and steering before mixing them. [Input ramp and wheel outputs](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/main.c#L329) | Limit each wheel in both directions. A pivot reverses one wheel. Each commanded reversal passes through zero at the declared RPM/s. Use elapsed time with fractional steps at low speeds and prevent a missed update from producing a catch-up jump. |
| Use the stock `SERIAL_TIMEOUT` handler. It counts main-loop iterations after the last valid serial command. On expiry it requests `OPEN_MODE` and zeros both inputs. [Timeout setting](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L654) · [Expiry handling](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1032) | The upstream default is 160 counts, nominally 0.8 seconds. The bench deadline must cover the ESP32 detecting stale input, delivery of the last frame and actual withdrawal at both motors. A delayed main loop can lengthen the interval. Clear any stored wheel target and ramp state before a fresh start. |

### What to record on the raised-wheel rig

Before each run, record the firmware revision, the provisional limits in **RPM per wheel, RPM/s and milliseconds to withdraw drive**, the ESP32 input expiry and the configured serial timeout. The nominal firmware timeout is only one part of the end-to-end measurement.

1. **Speed and ramp.** Existing UART feedback reports wheel speeds and echoes the input. Capture the final wheel targets in a bench trace. Check their change per second and compare the reported speeds with an independent tachometer during full forward commands, both pivots and direction changes. Try evenly spaced and bunched updates over the same hold. The same per-wheel limits apply. If either wheel overshoots the cap, lower the commanded ceiling and repeat. [Existing feedback](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/main.c#L522)
2. **Freeze the laptop.** Start with both wheels under drive. Freeze the laptop control loop while **Forward** is held. Keep Wi-Fi, the ESP32 and UART connected. On a common timebase, mark when the laptop produced its last fresh input, when it froze, when the last valid frame reached the motor board’s UART input (including a final neutral), and when each wheel lost drive. Verify command traffic stays silent through the outage. Use per-wheel drive measurements, such as motor current traces with powered and coasting states identified beforehand. The serial trace shows when commands ceased.
3. **Report the times.** Report the last UART command relative to the freeze and the elapsed time from the freeze until the left and right wheels each lose drive. For the pass check, take the **later** wheel’s loss-of-drive time minus the last fresh input time. It must fit the declared deadline. Record when the wheels finish coasting separately.
4. **Isolate faults and check restart.** Unplug the command UART during a live hold so a final neutral cannot reach the board. Measure from the last received frame to loss of drive at each wheel. In a separate run, interrupt only the return feedback and check the ESP32 goes silent. Capture drive withdrawal independently of serial feedback. Reconnect with the button held and deliver an old movement to the ESP32. It must wait for release and a fresh press. Repeat the speed, ramp and expiry checks after a power cycle with saved settings. Repeat the freeze test with the Pi as sole serial sender when it is fitted.

## Alternatives considered

| Alternative | Milestone 3 decision | Reason |
|---|---|---|
| **Stock serial timeout with freshness checked by the sender** | Selected by author | The ESP32, later the Pi, knows whose input is current and when to honour a Stop. It stops sending commands on lost input. The board times out on the resulting silence. The team accepts that a faulty sender repeating valid commands can keep resetting that timeout. |
| **Numbered pings issued by the motor board** | Superseded by the stock timeout decision | One reply per ping could delay a new movement. Allowing several replies avoided that wait, but both proposals required a custom motor command protocol. The application can accept several updates per keepalive and act on another user’s Stop while the motor board uses stock UART commands. |
| **Use only the stock input ramp** | Keep the ramp limit at each wheel | EFeru smooths speed and steering separately. As a straight command changes to a pivot, their effects can add at one wheel. Limiting each final wheel request gives both wheels the specified RPM/s bound. [EFeru wheel mixer](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1706) |
| **Move one short step per press** | Early fallback, set aside | The driver would need repeated presses to keep moving, with possible pauses between steps. A timed step would still need a reliable end on the motor board and protection against an old packet starting another step. The approved bench goal is continuous motion while a live operator holds the control. |
| **Put the Raspberry Pi on the motor UART now** | Deferred to optional milestone 5 | The ESP32 already has this role in the milestone 2 setup. It can exercise the firmware limits on the bench. The Pi takes over the UART when driver assistance is added so it can veto unsafe requests. [Build milestones](../concepts_brief.md#build-milestones) |
| **Keep the Wii-controlled couch firmware** | Depends on the donor board | The couch setup is a working reference for the wiring. Record its configuration and check EFeru compatibility on the actual board. The chosen image must provide the agreed serial timeout, wheel speed cap and ramp and pass the same raised-wheel tests. [Firmware options in the brainstorm](../concepts_brief.md#alternatives-weighed) |
