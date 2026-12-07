# Milestone 3 — Wheel speed, acceleration and loss of control

**Author** Ball pit build team · **Status** Approved · **Date** 7 December 2026

## Overview

The `BALL_PIT_USART` motor-board firmware now limits each wheel’s commanded speed and acceleration after mixing steering and forward input. The iPhone and browser use the same control page. Its ESP32 sender stops all motor frames when either the sampled control or wheel feedback expires. The motor board then requests drive withdrawal on its stock serial timeout. The motor board reads the donor settings without writing flash. A compatible save can tighten the compiled limits, and raw UART neutral maps to zero on both axes. [Review decisions](review/goldfish_review_report.md#resolution-status) · [Project brainstorm](../codex-initial-plan/concepts_brief.md) · [Optional vehicle checks](../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

**The command ceiling is 10 mechanical RPM per wheel in either direction. The initial ramp limit is 5 RPM/s per wheel.** On the nominal Ø254 mm Cool&Fun tyres, 10 RPM corresponds to 0.133 m/s (0.48 km/h) straight ahead with no slip. The original design chose about 0.5 km/h as a provisional crawl for the heavy platform near pedestrians. That is 10.44 RPM on these tyres. Rounding down to a whole RPM gives 10. The choice was an engineering judgement made before loaded stopping data were available. The four physical withdrawal targets are listed below. Team-run checks are optional. Actual wheel speed and loaded stopping distance remain unmeasured. [Selected wheels and speed conversion](../codex-initial-plan/platform-and-wheels.md#maximum-velocity)

## The problem

The iPhone control page can freeze while its last request is **Forward**. Every valid serial command resets the EFeru timeout, including an identical copy or a zero-speed command. The team accepts that a faulty sender repeating an old **Forward** can keep the wheels driven. We rely on the ESP32, and later the Raspberry Pi when it owns the motor UART, to discard stale movement and stop transmitting. [Candidate firmware’s serial receive handler](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1294)

## Goals

| Design goal | Expected behaviour |
|---|---|
| **Speed** | Full input, including a pivot, must respect the speed cap at each wheel in both directions. A tighter valid saved limit takes precedence. |
| **Acceleration** | A sudden input change produces a bounded ramp in each wheel’s commanded speed, including when starting a pivot. |
| **Loss of input** | If the iPhone control page freezes during **Forward** while the ESP32 and serial cable stay connected, command transmission ceases and both wheels lose drive within the design deadline from the last fresh input. Loss of UART alone also triggers the stock timeout. Restart requires fresh operator input. |

The firmware configuration specifies the wheel limit in RPM, the commanded ramp in RPM/s and the timing assumptions in milliseconds. Drive withdrawal and the end of coasting are distinct events.

## Non-goals

Milestone 2 supplies the working control link. Milestone 4 mounts the drive on the rolling platform. Optional floor trials can establish loaded acceleration, pivot sweep and stopping distance. The wheel-speed setting alone cannot establish those values. The broader design and later milestones stay in the [original concepts brief](../codex-initial-plan/concepts_brief.md#build-milestones).

## Technical plan

*The team approved the stock serial timeout and an optional frozen-controller procedure on 7 December 2026.*

```text
iPhone samples touch → Wi-Fi or BLE → ESP32 checks ticket + feedback → motor UART
iPhone receives ticket and status  ← ESP32 receives estimated RPM   ← motor UART

Live input    → motor board mixes speed and steering → caps and ramps each wheel
Frozen iPhone controls → ESP32 stops sending commands → board times out → both wheels lose drive
```

The milestone 2 bench record identifies a GD32F103RCT6 board, iPhone, ESP32, and 115200 baud UART. The recorded raised-wheel image used `VARIANT_USART`, speed mode and a 150 RPM setting. The separate milestone 3 candidate uses `BALL_PIT_USART` and the 10 RPM ceiling. The feedback frame does not identify which image is installed. [Milestone 2 bench record](../milestone-2/notes/2026-12-07-wheel-bench.md) · [ESP32 and app protocol](../../esp32/README.md#protocol)

### Who decides whether a command is still live

The ESP32 issues the current driver a random 64-bit ticket in status every 100 ms while wheel feedback is fresh. The page reads its captured pointer state every 50 ms **after** receiving a ticket. Each sample carries that ticket and an increasing sequence number. Several samples can share one ticket. Its deadline is 250 ms from issue on the ESP32 clock, including time in both transport queues. Another status, a duplicate or an out-of-order sample cannot extend a hold. [Control page](../../esp32/web/index.html) · [Drive gate](../../esp32/lib/ballpit/src/drive_gate.h)

Only one ESP32 writer can start an eight-byte motor frame. It checks both deadlines immediately before writing to an idle UART. To date feedback conservatively it uses the start of the preceding hardware FIFO snapshot. Bytes drained after a long pause cannot become fresh just because the loop ran again. At either expiry, the ramp is cleared, old tickets are discarded, and the sender goes silent, including neutral frames. A new ticket, fresh feedback, a released control and a neutral frame precede renewed movement. A held but centred stick counts as held. Explicit **Stop** works without a ticket and can send one prompt neutral while the previous authority is live. [UART service](../../esp32/src/main.cpp) · [Wheel writer](../../esp32/lib/ballpit/src/motion.h)

When the Pi takes over the UART, it checks each controlling device’s keepalive separately. Another user’s pings cannot keep a stale driver or a stale navigation command moving. An authenticated supervisor or unblocked guest can **Stop** even with an old or mismatched driving ping. The Pi applies that person’s brake, cancels pending movement and requests zero speed immediately. Driving still requires all brakes released and fresh authority. Guest accounts, personal brakes and Nav2 enter in later milestones. [Personal brakes and boarding](../safety-plan/stopping-and-tests.md#personal-brakes-and-boarding)

### Where the motor board enforces the limits

| Change in the candidate firmware | What it enforces |
|---|---|
| Use fixed field-oriented speed control in `BALL_PIT_USART` and load validated settings into RAM. [Settings reader](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/ball_pit_settings.c) | Each wheel gets the lower of its compiled and saved speed and motor-current limits. Invalid storage inhibits both motors. |
| Apply the RPM cap and ramp to each wheel **after** mixing steering and forward input. [Input ramp and wheel outputs](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/main.c#L329) | Each driven speed change fits the ramp rate times elapsed seconds. A held request reaches its reachable target. A reversal passes through zero and a late update gives no catch-up jump. |
| Use the stock `SERIAL_TIMEOUT` handler. It counts main-loop iterations after the last valid serial command. On expiry it requests `OPEN_MODE` and zeros both inputs. [Timeout setting](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L654) · [Expiry handling](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1032) | The upstream default is 160 counts, nominally 0.8 seconds. The bench deadline must cover the ESP32 detecting stale input, delivery of the last frame and actual withdrawal at both motors. A delayed main loop can lengthen the interval. Clear any stored wheel target and ramp state before a fresh start. |

### What to record on the raised-wheel rig

**These are provisional physical targets for the candidate.** The endpoint is sustained loss of propulsion at the **later of the two wheels**. The milestone 2 bench record contains no measurement of these four times.

| Fault and start of clock | Target to both wheels losing drive | What software establishes |
|---|---:|---|
| iPhone input freezes on Forward. Start at its last actual control sample. | **1,300 ms** | No UART write starts at or after the 250 ms sample deadline, even if status pings continue. Record freeze-to-last-write and freeze-to-each-wheel separately if measuring. |
| Command wire opens. Start at the last valid command **accepted by the motor board**. | **1,000 ms** | In the candidate binary, the stock timeout requests `OPEN_MODE` on service call 161 after acceptance. At a nominal 5 ms per call that is about 805 ms. The return link can remain healthy. |
| Return wire opens. Start when the last new checksum-valid feedback frame arrives at the ESP32. | **1,300 ms** | Fresh control samples cannot prolong transmission after feedback expiry, 250 ms. Old bytes drained late cannot restart it. |
| Power/configuration button is held during drive. Start at physical button assertion, with incoming commands interrupted during the hold. | **100 ms** | The candidate clears motor enable before waiting for release. This is the board's power button, separate from the vehicle's battery-cutoff buttons. |

The 1,000 ms target budgets about 195 ms beyond the nominal timeout for scheduling and withdrawal. The 1,300 ms targets allow 250 ms sender expiry, 1,000 ms board withdrawal and 50 ms for delivery and timing margin. An 8N1 eight-byte command takes about 0.695 ms on the wire at 115200 baud. The writer schedules starts at least 20 ms apart on its clock, nominally leaving 19.3 ms idle. Actual board acceptance and physical response on the donor remain unmeasured. The 100 ms button target allows time to observe the press and remove propulsion.

**Signals and evidence**

| Signal | What it shows |
|---|---|
| Page input and ESP32 UART frame | A sampled control and the steering/speed command the ESP32 transmitted. The optional board acceptance trace records only checksum-valid commands the board actually took. |
| `Feedback.cmd1`, `Feedback.cmd2` | Board-processed steering and speed. Identical frames can produce identical feedback. |
| Board ramp trace | Requested and applied **wheel commands**, tick, mode request and motor-enable state. Compare converted signed targets to the configured RPM/s limit. |
| `speedL`, `speedR` | Board estimates of mechanical wheel RPM. The phone's wheel-speed estimate uses the nominal 254 mm tyres. A pivot also spins both wheels. These readings alone cannot establish loss of propulsion or chassis stopping distance. |

**Optional bench procedure.** If used, keep the wheels raised with an independent cutoff. Use one recorder that survives a frozen phone. Align the last actual sample, freeze trigger, feedback ingress, wire bytes, accepted frame, button edge and left/right drive traces on a common timebase. Correlate a recognisable neutral/drive sequence with the wire record and include timestamp alignment and sampling uncertainty. If a necessary marker is missing the result is inconclusive.

In a `BALL_PIT_USART` build with `BALL_PIT_RAMP_TRACE` enabled, the firmware records the board tick, raw steering and raw speed each time it accepts a UART command. The trace stays in board RAM. Read `accepted_count` and the most recent 128 entries in `accepted_frames` through the SWD debugger. At 50 frames/s the history covers 2.56 s. [Firmware command receiver](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/util.c#L1317-L1327)

Establish per-wheel current or torque thresholds and the minimum duration that distinguishes sustained withdrawal from a zero crossing using known powered and coasting signals. Record time to rest separately. For each fault, the upper uncertainty bound for the later wheel must fit the table and transmission/restart behaviour must match the sender rule. A confirmed excess, prohibited write or restart from a cancelled hold fails. An interval crossing the target or indistinguishable propulsion and coasting is inconclusive. An optional repeat after power cycling with saved settings covers all four faults. Restore the command conductor after releasing Forward in the wire-only case. A sender-detected outage requires release and a new press. Loaded stopping distance belongs to milestone 4. The Pi sender inherits the freeze case in milestone 5. All physical checks are optional.

## Alternatives considered

| Alternative | Milestone 3 decision | Reason |
|---|---|---|
| **Stock serial timeout with freshness checked by the sender** | Selected by author | The ESP32, later the Pi, knows whose input is current and when to honour a Stop. It stops sending commands on lost input. The board times out on the resulting silence. The team accepts that a faulty sender repeating valid commands can keep resetting that timeout. |
| **Numbered pings issued by the motor board** | Superseded by the stock timeout decision | One reply per ping could delay a new movement. Allowing several replies avoided that wait, but both proposals required a custom motor command protocol. The application can accept several updates per keepalive and act on another user’s Stop while the motor board uses stock UART commands. |
| **Use only the stock input ramp** | Keep the ramp limit at each wheel | EFeru smooths speed and steering separately. As a straight command changes to a pivot, their effects can add at one wheel. Limiting each final wheel request gives both wheels the specified RPM/s bound. [EFeru wheel mixer](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1706) |
| **Move one short step per press** | Early fallback, set aside | The driver would need repeated presses to keep moving, with possible pauses between steps. A timed step would still need a reliable end on the motor board and protection against an old packet starting another step. The approved bench goal is continuous motion while a live operator holds the control. |
| **Put the Raspberry Pi on the motor UART now** | Deferred to optional milestone 5 | The ESP32 already has this role in the milestone 2 setup. It can exercise the firmware limits on the bench. The Pi takes over the UART when driver assistance is added so it can veto unsafe requests. [Build milestones](../codex-initial-plan/concepts_brief.md#build-milestones) |
| **Keep the Wii-controlled couch firmware** | Depends on the donor board | The couch setup is a working reference for the wiring. Record its configuration and check EFeru compatibility on the actual board. The chosen image must provide the agreed serial timeout, wheel speed cap and ramp. The same optional bench checks apply. [Firmware options in the brainstorm](../codex-initial-plan/concepts_brief.md#alternatives-weighed) |

## Detailed implementation plan

These steps use the `speed-ramp-limits` branch in the sibling `hoverboard-firmware-hack-ball-pit` checkout. Firmware paths below are relative to that repository. Its inspected revision is `4f141cbc97b297e194fd58e56444bd0322f902ac`. The iPhone app and ESP32 sender live in this repository. The wheel firmware lives in the sibling checkout.

1. **Preserve the donor.** The milestone 2 board is a 256 KiB GD32F103RCT6. On an explicit ST-LINK upload, the ball-pit profile checks the factory flash density, saves and verifies a full application-flash image, and checks its settings with the same decoder used at boot. It compares the backup with the donor again before sector programming, then verifies the candidate and the entire flash region from `0x08010000` onward. The backup remains available even when the settings check rejects the donor. [Upload code](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/tools/upload_ball_pit.py) · [Bench record](../milestone-2/notes/2026-12-07-wheel-bench.md)

2. **Build a dedicated serial profile.** In `./platformio.ini`, add `BALL_PIT_USART` based on `VARIANT_USART`, inheriting its board, compiler and linker flags. In `./Inc/config.h`, scope the chosen RPM ceiling and ramp to that profile and select `FOC_CTRL` with `SPD_MODE`. Use one command/feedback UART matching the identified wiring. Exclude alternate control inputs, runtime mode overrides, cruise control and field weakening from this profile. Keep the stock frame format, receive handler, `SERIAL_TIMEOUT` and `OPEN_MODE` expiry action. Retain the donor’s motor, current and battery protections. [PlatformIO base environment](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/platformio.ini#L48) · [Serial configuration](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L325)

3. **Read the settings before enabling drive.** The standard image requires a committed single-pair USART save with key `0x1002`. It validates both fixed digital axes (type 2, −1000 to +1000, centre 0, deadband 0) and signed speed/current limits before applying either limit. The motor-enable gate stays closed on incomplete saves, incompatible calibration or ambiguous storage. The boot and shutdown paths leave donor flash untouched. A held power button still disables drive before waiting for release. [Reader](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/ball_pit_settings.c) · [Boot gate](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/main.c)

   The recorded donor firmware used 2 KiB pages. Page 0 starts at `0x08010000`. For page 1 the donor used `0x08020000` for the header, `0x08030000` for records and `0x08018000` for erase. The reader accounts for all four regions. After rollover it checks the transferred fields and the remainder of the interrupted save as one sequence. A partial new save cannot borrow missing fields from an older one. The MCU page size and flash-density register are documented by the vendor. [Donor address definitions](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Inc/ball_pit_settings.h) · [GigaDevice manual, §§1.5–2.3](https://download.gigadevice.com/User_Manual/GD32F10x_User_Manual_Rev2.9.pdf#page=42)

   The default image inhibits drive if a previously configured donor later reads empty. The `BALL_PIT_USART_EMPTY_DONOR` bench image permits compiled defaults only for verified empty storage when commissioning. The uploader checks the chosen policy against the full readback before programming. The physical donor’s current contents remain unmeasured. [Boot policies](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/platformio.ini)

4. **Apply one limiter to each wheel.** The limits live in `Inc/wheel_limits.h`. In `Src/main.c`, the limiter runs after `mixerFcn` and motor polarity has been applied, just before publishing `pwml` and `pwmr`. The speed controller converts signed commands from −1,000 to +1,000 using each wheel’s effective `n_max`, stored in sixteenths of an RPM. The limiter in `Src/wheel_limits.c` bounds that converted target. [Mixer and outputs](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/main.c#L355) · [Speed-target conversion](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/BLDC_controller.c#L1882)

   The limiter chooses a period long enough for the largest gap between adjacent encoded speeds on either wheel. At the 10 RPM scale the gap is 1/16 RPM, so the earliest next step at 5 RPM/s is 13 ms. On each due tick, each wheel advances as far toward the request as one period allows. A held request reaches its reachable target. Normal reversals publish zero before changing sign. Duplicate or late updates and timer rollover cannot buy extra steps.

   Drive disable, a motor fault or stock timeout clears the wheel targets and upstream steering/speed ramp and filter state. Protective withdrawal bypasses the normal ramp. The next driven update starts at zero with a fresh clock. A build with `BALL_PIT_RAMP_TRACE` records the tick, requested and applied wheel commands, mode request and motor-enable state in a bounded in-memory trace.

5. **Expire the sampled control at the sender.** The iPhone's Swift shell forwards the shared control page over WebSocket or paired BLE and disconnects when inactive. The ESP32 owns all motor UART writes. Both transports use the [same freshness and release rules](#who-decides-whether-a-command-is-still-live). [iPhone links](../../app/BallPit/Sources/LinkController.swift) · [Wire protocol](../../esp32/README.md#protocol)

6. **Run automated software checks.** In the firmware repository, `make test-wheel-limits` runs the same C limiter linked into the motor board. It checks the signed target on each wheel at every step and requires a sustained request to reach its reachable target. Cases cover unequal steps, tighter wheel scales, straight-to-pivot transitions, reversals through zero, duplicate and late updates, timer rollover and reset mid-ramp. CI runs this test. The stock and ball-pit builds are `pio run -e VARIANT_USART` and `pio run -e BALL_PIT_USART`.

   The [native ESP32 regression suite](../../esp32/test/test_logic/test_logic.cpp) records frames produced by the real writer under a frozen sampler and feedback loss. It covers late queues, replay after release, reboot, a busy UART and clock rollover. The [ARM emulator check](../../esp32/tools/test_motor_faults.py) runs the candidate's actual accepted-frame handler, timeout and held-button code. The firmware’s `make test-ball-pit-settings` runs blank, complete, corrupt and interrupted storage through two simulated boots each, including a rollover produced by the original firmware. It checks both controllers’ effective limits and enable decision, signed UART inputs including neutral, mixed wheel requests, and byte preservation. The same target exercises backup and programming order with a simulated probe. [Firmware regressions](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/tests/test_ball_pit_settings.py)

7. **Optional raised-wheel checks.** The [fault table and procedure](#what-to-record-on-the-raised-wheel-rig) are shared with the safety guide. They do not gate software delivery.
