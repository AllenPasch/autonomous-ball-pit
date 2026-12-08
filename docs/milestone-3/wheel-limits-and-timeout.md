# Milestone 3 — Wheel speed, acceleration and loss of control

**Author** Ball pit build team · **Status** Approved · **Date** 7 December 2026

## Overview

The `BALL_PIT_USART` motor-board firmware now limits each wheel’s commanded speed and acceleration after mixing steering and forward input. The iPhone and browser use the same control page. Its ESP32 sender stops all motor frames when either the sampled control or wheel feedback expires. The motor board starts a local hard stop when its stock serial timeout expires, even if the UART stays silent. The motor board reads the donor settings without writing flash. A compatible save can tighten the compiled limits, and raw UART neutral maps to zero on both axes. [Review decisions](#egm-review-decisions) · [Project brainstorm](../codex-initial-plan/concepts_brief.md) · [Optional vehicle checks](../safety-plan/stopping-and-tests.md#how-we-decide-what-is-ready)

**Motion limits are 2.5 km/h forward, 0.5 km/h in reverse, and 3.8°/s of yaw.** Each wheel may gain at most 5 RPM/s. On the nominal 254 mm tyres these straight-line limits are 52.22 and 10.44 RPM. The firmware rounds down to reachable motor targets. For the proposed outboard hubs it uses 1,000 mm as a lower bound on tyre-centre spacing. A narrower build needs its own `BALL_PIT_TRACK_MM` value. The yaw bound applies to mixed commands as well as pivots. A saved donor limit can further reduce speed. [Platform geometry](../codex-initial-plan/platform-and-wheels.md#maximum-velocity)

| Powered stop from steady 2.5 km/h | Peak deceleration | Maximum change in deceleration (jerk) | Ideal time | Ideal travel |
|---|---:|---:|---:|---:|
| Normal release, parking brake or planned stop | 0.40 m/s² | 0.50 m/s³ | 2.54 s | 0.88 m |
| Hard stop for an immediate obstacle or an expired motor UART | 0.60 m/s² | 0.75 m/s³ | 1.96 s | 0.68 m |

These distances begin when braking starts on a level straight path. At the highest representable forward target (2.49 km/h) the automated 25 ms firmware test integrates **0.865 m in 2.525 s** for normal braking and **0.666 m in 1.950 s** for hard braking. Both sets of figures assume the wheels follow the speed targets. Allow for sensing and communication delay, movement of the farthest corner and pedestrian clearance. With sustained Forward followed by silence, the ARM test includes the nominal 805 ms watchdog interval. At full command it reaches the first zero wheel target **2.700 s and 1.226 m from the last frame**. Loss of traction power can leave the chassis coasting. Loaded performance remains unmeasured. All team-run checks are optional. [Wheel trajectory test](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/tests/test_wheel_limits.c)

## The problem

The iPhone control page can freeze while its last request is **Forward**. Every valid serial command resets the EFeru timeout, including an identical copy or a zero-speed command. The team accepts that a faulty sender repeating an old **Forward** can keep the wheels driven. We rely on the ESP32, and later the Raspberry Pi when it owns the motor UART, to discard stale movement and stop transmitting. [Candidate firmware’s serial receive handler](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/util.c)

## Goals

| Design goal | Expected behaviour |
|---|---|
| **Speed** | Respect the forward and reverse ceilings and the left–right speed difference for the configured track on every command. Tighter saved limits take precedence. |
| **Acceleration and braking** | Gain at most 5 RPM/s per wheel. A normal or hard powered stop eases braking in and out with the selected jerk limit. A UART timeout selects the hard profile. Drive disable or motor faults override either powered stop. |
| **Loss of input** | Frozen input or missing feedback silences the ESP32. The motor board starts hard braking at its own serial timeout and completes the stop without another frame. A fresh command arriving during that stop waits for standstill. |

The firmware configuration specifies the wheel limit in RPM, the commanded ramp in RPM/s and the timing assumptions in milliseconds. Braking onset, zero commanded RPM, measured wheel standstill and actual chassis rest are distinct events.

## Non-goals

Milestone 2 supplies the working control link. Milestone 4 mounts the drive on the rolling platform. Optional floor trials can establish loaded acceleration, pivot sweep and stopping distance. The wheel-speed setting alone cannot establish those values. The broader design and later milestones stay in the [original concepts brief](../codex-initial-plan/concepts_brief.md#build-milestones).

## Technical plan

*The stock serial timer and optional frozen-controller procedure were selected on 7 December 2026. The ball-pit profile uses the existing hard-stop ramp at expiry.*

```text
iPhone samples touch → Wi-Fi or BLE → ESP32 checks ticket + feedback → motor UART
iPhone receives ticket and status  ← ESP32 receives estimated RPM   ← motor UART

Live input    → motor board mixes speed and steering → caps and ramps each wheel
Frozen iPhone controls → ESP32 falls silent → UART timeout → wheel board hard-brakes to zero
```

The milestone 2 bench record identifies a GD32F103RCT6 board, iPhone, ESP32, and 115200 baud UART. The recorded raised-wheel image used `VARIANT_USART`, speed mode and a 150 RPM setting. The separate milestone 3 candidate uses the asymmetric speed and turn limits above. The feedback frame reports brake release on supported images and carries no firmware version. [Milestone 2 bench record](../milestone-2/notes/2026-12-07-wheel-bench.md) · [ESP32 and app protocol](../../esp32/README.md#protocol)

### Who decides whether a command is still live

The ESP32 issues the current driver a random 64-bit ticket in status every 100 ms while wheel feedback is fresh. The page reads its captured pointer state every 50 ms **after** receiving a ticket. Each sample carries that ticket and an increasing sequence number. Several samples can share one ticket. Its deadline is 250 ms from issue on the ESP32 clock, including time in both transport queues. Another status, a duplicate or an out-of-order sample cannot extend a hold. [Control page](../../esp32/web/index.html) · [Drive gate](../../esp32/lib/ballpit/src/drive_gate.h)

Only one ESP32 writer can start an eight-byte motor frame. It checks both deadlines immediately before writing to an idle UART. To date feedback conservatively it uses the start of the preceding hardware FIFO snapshot. Bytes drained after a long pause cannot become fresh just because the loop ran again. At either expiry, the ramp is cleared, old tickets are discarded, and the sender goes silent, including neutral frames. A new ticket, fresh feedback, a released control and a neutral frame precede renewed movement. A held but centred stick counts as held. Explicit **Stop** works without a ticket and can send one prompt neutral while the previous authority is live. [UART service](../../esp32/src/main.cpp) · [Wheel writer](../../esp32/lib/ballpit/src/motion.h)

When the Pi takes over the UART, it checks each controlling device’s keepalive separately. Another user’s pings cannot keep a stale driver or a stale navigation command moving. An authenticated supervisor or unblocked guest can **Stop** even with an old or mismatched driving ping. The Pi applies that person’s brake, cancels pending movement and requests zero speed immediately. Driving still requires all brakes released and fresh authority. Guest accounts, personal brakes and Nav2 enter in later milestones. [Personal brakes and boarding](../safety-plan/stopping-and-tests.md#personal-brakes-and-boarding)

### Motor UART commands

Each command is eight little-endian bytes at 115200 baud, 8N1. Send one frame per UART burst with an idle gap between frames. The ESP32 sends at most one every 20 ms. The four words are header, signed steering, signed speed and their 16-bit XOR.

| Request | Encoding |
|---|---|
| Ordinary motion | Header `0xABCD`. Both axes accept −1000 to +1000. Full forward is +1000. Full reverse is −500, matching the ESP32 remote, with stronger negative commands capped. A half-scale input in either direction requests half that direction’s speed. |
| Normal powered stop | Zero steering and speed on an ordinary frame. Bytes `CD AB 00 00 00 00 CD AB`. |
| Hard powered stop | Header `0xABCE` accepts only zero steering and speed. Bytes **`CE AB 00 00 00 00 CE AB`**. Stock donor images ignore this header. |

Unknown headers, malformed payloads and bad checksums leave both the active command and watchdog untouched.

A valid hard stop wins even if a motion frame arrives before the next motor-loop iteration. With a healthy link, repeated hard-stop or ordinary neutral frames allow the ramp to finish. If the sender falls silent, the motor board selects or continues hard braking on its own when the watchdog expires. It suppresses movement through reconnect until both wheel targets and both Hall speed estimates have stayed at zero continuously for 500 ms. At that point a still-silent board leaves speed control so the pit can be pushed. A live link can accept current motion under the ordinary sender rules. The two wheels are checked individually, including during pivots.

The board confirms release in bit 15 of the existing UART feedback LED word after both motor controllers enter open mode. The shared control page shows **Freewheel requested** until a fresh confirmation arrives. Both wireless ESP32 update paths require two continuous seconds of fresh neutral command echoes and zero wheel speeds, including in Freewheel. At very low speed, Hall estimates can read zero between pulses while a wheel is still rolling. Nav2 sends velocity commands through the Pi and UART. During a UART outage the motor board makes the release decision locally.

The current ESP32 driver can send the bench command `hard-stop` over the existing control link. The ordinary website Stop requests normal braking. In milestone 5 the Pi can enable Nav2 Collision Monitor’s `state_topic` to distinguish a STOP zone from a waypoint arrival. The Pi should maintain the powered zero command while the hazard persists and the control chain stays healthy. Nav2’s `stop_pub_timeout` defaults to 1 s, shorter than this hard-stop ramp at full speed. [ESP32 protocol](../../esp32/README.md#protocol) · [Nav2 Collision Monitor parameters](https://docs.nav2.org/jazzy/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/#state_topic)

### Where the motor board enforces the limits

| Change in the candidate firmware | What it enforces |
|---|---|
| Use fixed field-oriented speed control in `BALL_PIT_USART` and load validated settings into RAM. [Settings reader](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/ball_pit_settings.c) | Each wheel gets the lower of its compiled and saved speed and motor-current limits. Invalid storage inhibits both motors. |
| Mix the signed motion request in vehicle coordinates and limit the pair before encoding motor polarity. [Wheel limiter](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/wheel_limits.c) | Forward, reverse, yaw and ramp ceilings also hold during mixed requests and transitions. A requested reversal brakes through zero. A late update gives no catch-up jump. |
| Keep the stock `SERIAL_TIMEOUT` counter. An already-enabled ball-pit board stays in speed control and requests hard braking at expiry. [Motor-board timeout handler](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/util.c) | Timeout occurs on service call 161 after the last valid frame, nominally 805 ms at 5 ms per call. A late loop can extend that time. Motor faults and disable override the powered stop. A silent startup cannot arm the motors. |

### What to record on the raised-wheel rig

**The optional timing targets distinguish brake onset from rest.** For the three communication faults, time the start of hard braking at the later wheel. Also record time to zero commanded RPM, each wheel’s measured standstill and chassis travel to rest separately. For the physical button, time drive disable.

| Fault and start of clock | Target to begin braking or disable drive | What software establishes |
|---|---:|---|
| iPhone input freezes on Forward. Start at its last actual control sample. | **1,300 ms** | No UART write starts at or after the 250 ms sample deadline, even if status pings continue. Record freeze-to-last-write and freeze-to-brake-onset at each wheel separately if measuring. |
| Command wire opens. Start at the last valid frame **accepted by the motor board**. | **1,000 ms** | The powered wheel board selects the hard profile on service call 161. In the 5 ms ARM simulation this is 805 ms after the frame. The return link can remain healthy. |
| Return wire opens. Start when the last new checksum-valid feedback frame arrives at the ESP32. | **1,300 ms** | Fresh control samples cannot prolong transmission after feedback expiry, 250 ms. Old bytes drained late cannot restart it. |
| Power/configuration button is held during drive. Start at physical button assertion, with incoming commands interrupted during the hold. | **100 ms** | The candidate clears motor enable before waiting for release. This is the board's power button, separate from the vehicle's battery-cutoff buttons. |

The 1,000 ms target budgets about 195 ms beyond the nominal timeout for scheduling and brake onset. The 1,300 ms targets allow 250 ms sender expiry, 1,000 ms board brake onset and 50 ms for delivery and timing margin. An 8N1 eight-byte command takes about 0.695 ms on the wire at 115200 baud. The writer schedules starts at least 20 ms apart on its clock, nominally leaving 19.3 ms idle. Actual board acceptance and physical response on the donor remain unmeasured. The 100 ms button target allows time to observe the press and remove propulsion.

**Signals and evidence**

| Signal | What it shows |
|---|---|
| Page input and ESP32 UART frame | A sampled control and the steering/speed command the ESP32 transmitted. The optional board acceptance trace records only checksum-valid commands the board actually took. |
| `Feedback.cmd1`, `Feedback.cmd2` | Board-processed steering and speed. Identical frames can produce identical feedback. |
| Board ramp trace | Left/right requests in travel-direction sixteenths of an RPM, applied signed motor commands, tick, mode and motor-enable state. |
| `speedL`, `speedR` | Board estimates of mechanical wheel RPM. The phone's wheel-speed estimate uses the nominal 254 mm tyres. A pivot also spins both wheels. The timeout brake evaluates each estimate separately. Loaded travel to rest needs a floor reference. |

**Optional bench procedure.** If used, keep the wheels raised with an independent cutoff. Use one recorder that survives a frozen phone. Align the last actual sample, freeze trigger, feedback ingress, wire bytes, accepted frame, button edge and left/right drive traces on a common timebase. Correlate a recognisable neutral/drive sequence with the wire record and include timestamp alignment and sampling uncertainty. If a necessary marker is missing the result is inconclusive.

In a `BALL_PIT_USART` build with `BALL_PIT_RAMP_TRACE` enabled, the firmware records the board tick, accepted frame header, raw steering and raw speed each time it accepts a UART command. The trace stays in board RAM. Read `accepted_count` and the most recent 128 entries in `accepted_frames` through the SWD debugger. At 50 frames/s the history covers 2.56 s. [Firmware command receiver](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/util.c)

If collecting physical data, align UART expiry and both wheel targets with measured RPM and actual chassis travel. For the power button, use independent evidence of drive disable. Distinguish the start of braking from release of speed control at reported standstill. A sender-detected outage still requires release and a new press. Ground stopping distance belongs to milestone 4. The Pi sender inherits the freeze case in milestone 5. All physical checks are optional.

## Alternatives considered

| Alternative | Milestone 3 decision | Reason |
|---|---|---|
| **Stock serial timeout with freshness checked by the sender** | Selected by author | The ESP32, later the Pi, knows whose input is current and when to honour a Stop. It stops sending commands on lost input. The board retains the stock expiry count and actively brakes on the resulting silence. The team accepts that a faulty sender repeating valid commands can keep resetting that timeout. |
| **Numbered pings issued by the motor board** | Superseded by the stock timeout decision | One reply per ping could delay a new movement. Allowing several replies avoided that wait, but both proposals required a custom motor command protocol. The application can accept several updates per keepalive and act on another user’s Stop while the motor board uses stock UART commands. |
| **Use only the stock input ramp** | Keep the ramp limit at each wheel | EFeru smooths speed and steering separately. As a straight command changes to a pivot, their effects can add at one wheel. Limiting each final wheel request gives both wheels the specified RPM/s bound. [EFeru wheel mixer](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Src/util.c#L1706) |
| **Move one short step per press** | Early fallback, set aside | The driver would need repeated presses to keep moving, with possible pauses between steps. A timed step would still need a reliable end on the motor board and protection against an old packet starting another step. The approved bench goal is continuous motion while a live operator holds the control. |
| **Put the Raspberry Pi on the motor UART now** | Deferred to optional milestone 5 | The ESP32 already has this role in the milestone 2 setup. It can exercise the firmware limits on the bench. The Pi takes over the UART when driver assistance is added so it can veto unsafe requests. [Build milestones](../codex-initial-plan/concepts_brief.md#build-milestones) |
| **Keep the Wii-controlled couch firmware** | Depends on the donor board | The couch setup is a working reference for the wiring. Record its configuration and check EFeru compatibility on the actual board. The chosen image must provide the agreed serial timeout, wheel speed cap and ramp. The same optional bench checks apply. [Firmware options in the brainstorm](../codex-initial-plan/concepts_brief.md#alternatives-weighed) |

## Detailed implementation plan

These steps use the `speed-ramp-limits` branch in the sibling `hoverboard-firmware-hack-ball-pit` checkout. The upstream baseline was `4f141cb`. The milestone 3 implementation review covered `e61a8f9`. Firmware paths below are relative to that repository. The iPhone app and ESP32 sender live in this repository.

1. **Preserve the donor.** The milestone 2 board is a 256 KiB GD32F103RCT6. Make and PlatformIO use the same guarded ST-LINK uploader for ball-pit images. It checks flash density, saves and verifies a full backup, and checks its settings with the boot decoder. It compares the backup with the donor again before programming, then verifies the candidate and the entire region from `0x08010000` onward. The backup remains available even when the settings check rejects the donor. Make keeps stock, saved-donor and empty-donor builds in separate directories and rebuilds objects when included limit headers change. [Upload code](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/tools/upload_ball_pit.py) · [Bench record](../milestone-2/notes/2026-12-07-wheel-bench.md)

2. **Build a dedicated serial profile.** In `./platformio.ini`, add `BALL_PIT_USART` based on `VARIANT_USART`, inheriting its board, compiler and linker flags. In `./Inc/config.h`, scope the chosen RPM ceiling and ramp to that profile and select `FOC_CTRL` with `SPD_MODE`. Use one command/feedback UART matching the identified wiring. Exclude alternate control inputs, runtime mode overrides, cruise control and field weakening from this profile. Keep ordinary stock motion and feedback frames. Recognise the separate hard-stop frame and retain the stock `SERIAL_TIMEOUT` count. On expiry, the ball-pit build commands the hard profile locally. Retain the donor’s motor, current and battery protections. [PlatformIO base environment](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/platformio.ini#L48) · [Serial configuration](https://github.com/EFeru/hoverboard-firmware-hack-FOC/blob/4f141cbc97b297e194fd58e56444bd0322f902ac/Inc/config.h#L325)

3. **Read the settings before enabling drive.** The standard image requires a committed single-pair USART save with key `0x1002`. It validates both fixed digital axes (type 2, −1000 to +1000, centre 0, deadband 0) and signed speed/current limits before applying either limit. The motor-enable gate stays closed on incomplete saves, incompatible calibration or ambiguous storage. The boot and shutdown paths leave donor flash untouched. A held power button still disables drive before waiting for release. [Reader](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/ball_pit_settings.c) · [Boot gate](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Src/main.c)

   The recorded donor firmware used 2 KiB pages. Page 0 starts at `0x08010000`. For page 1 the donor used `0x08020000` for the header, `0x08030000` for records and `0x08018000` for erase. The reader accounts for all four regions. After rollover it checks the transferred fields and the remainder of the interrupted save as one sequence. A partial new save cannot borrow missing fields from an older one. The MCU page size and flash-density register are documented by the vendor. [Donor address definitions](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Inc/ball_pit_settings.h) · [GigaDevice manual, §§1.5–2.3](https://download.gigadevice.com/User_Manual/GD32F10x_User_Manual_Rev2.9.pdf#page=42)

   The default image inhibits drive if a previously configured donor later reads empty. The `BALL_PIT_USART_EMPTY_DONOR` bench image permits compiled defaults only for verified empty storage when commissioning. The uploader checks the chosen policy against the full readback before programming. The physical donor’s current contents remain unmeasured. [Boot policies](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/platformio.ini)

4. **Limit the wheel pair in vehicle coordinates.** The motor board scales signed speed and steering, bounds reverse travel and limits the wheel-speed difference using the configured track and tyre diameter. Steering gets its share of the permitted wheel speeds before straight travel uses the remainder. The pair moves together toward each feasible target. If either wheel must reverse direction, the pair brakes toward zero before that wheel reverses. For the default 1,000 mm track, unrestricted donor settings and nominal tyres, encoded maximum commands are 52.0 RPM forward, 10.4375 RPM backward and ±2.4375 RPM per wheel in a pure pivot (3.715°/s). [Limits](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/Inc/wheel_limits.h)

   The limiter takes one 25 ms step per due update and averages 32 wheel targets over 0.8 s. Limiting the difference between the incoming and departing steps bounds the braking jerk, including a switch to hard braking partway through a normal stop. The reference keeps fractional speed until the final conversion to sixteenths of an RPM. Duplicate updates add no steps. A late loop stretches the stop. Each exact signed target is encoded for the installed controller scale and motor polarity.

   Drive disable or a motor fault clears the ramp immediately. UART expiry preserves the ramp, selects hard braking and lets the wheel-speed controllers reach zero. After both commands and both wheel-speed estimates stay zero for 500 ms, continuing silence selects `OPEN_MODE`. The optional `BALL_PIT_RAMP_TRACE` records requests and commands independently of control.

5. **Expire the sampled control at the sender.** The iPhone's Swift shell forwards the shared control page over WebSocket or paired BLE and disconnects when inactive. The ESP32 owns all motor UART writes. Both transports use the [same freshness and release rules](#who-decides-whether-a-command-is-still-live). [iPhone links](../../app/BallPit/Sources/LinkController.swift) · [Wire protocol](../../esp32/README.md#protocol)

6. **Run automated software checks.** In the firmware repository, `make test-wheel-limits` runs the same C limiter linked into the motor board. It checks the signed target on each wheel at every step and requires a sustained request to reach its reachable target. The suite covers both speed directions, two track widths, mixed and reversing commands, tighter donor scales, normal and hard deceleration and jerk, integrated stopping distance, a mid-stop escalation, clock rollover, late updates and a reset mid-ramp. CI runs this test. The stock and ball-pit builds are `pio run -e VARIANT_USART` and `pio run -e BALL_PIT_USART`.

   The [native ESP32 regression suite](../../esp32/test/test_logic/test_logic.cpp) records frames produced by the real writer under a frozen sampler and feedback loss. It covers late queues, replay after release, reboot, a busy UART and clock rollover. The [ARM emulator check](../../esp32/tools/test_motor_faults.py) runs the candidate's actual accepted-frame handler, timeout and held-button code. The firmware’s `make test-ball-pit-settings` runs blank, complete, corrupt and interrupted storage through two simulated boots each, including a rollover produced by the original firmware. It checks both controllers’ effective limits and enable decision, signed UART inputs including neutral and malformed hard stops, both brake profiles, continuous silence after Forward or a single stop frame, delayed wheel standstill, a reconnect during a pivot, a motor fault while braking in reverse, and byte preservation. The same target exercises backup and programming order with a simulated probe. [Firmware regressions](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/speed-ramp-limits/tests/test_ball_pit_settings.py)

7. **Optional raised-wheel checks.** The [fault table and procedure](#what-to-record-on-the-raised-wheel-rig) are shared with the safety guide. They do not gate software delivery.

## EGM review decisions

Status: resolved · 8 December 2026. Six findings accepted, one declined. None remain contested, escalated or open.

| Finding | Decision | Outcome |
|---|---|---|
| B1 · Require a new press after a motor-board timeout | Declined | If only the command wire drops, the ESP32 can still see the driver holding Forward. After the hard stop, a fresh held command can resume motion once both wheel targets and measured speeds have stayed at zero for 500 ms. An outage detected by the ESP32 still requires a release and a new press. |
| B2 · Preserve saved settings | Accepted | Startup reads and validates the donor settings without writing flash. An incompatible save keeps both motors disabled. Automated boot tests check the settings and their preservation. |
| B3 · Make UART neutral exact | Accepted | Both axes use a fixed signed mapping. Automated receiver tests confirm that a valid `(0, 0)` frame requests zero on both axes. |
| M1 · Expire stale operator input | Accepted | The ESP32 stops sending motor frames when the control sample’s ticket or wheel feedback reaches its 250 ms deadline. Pings alone cannot extend a held command. |
| M2 · Bound the ramp and reach the target | Accepted | Each wheel can gain at most 5 RPM/s after steering and drive are mixed. Automated tests cover late updates and confirm that a sustained request reaches its attainable target. |
| M3 · Define fault timing | Accepted | Frozen input, loss of either UART direction and a held power button each have a defined start event and observable outcome. Automated checks cover all four. Physical response times remain unmeasured. |
| N1 · Identify the sender and signals | Accepted | The design traces the iPhone through the ESP32 to the motor board and distinguishes a request, an accepted UART frame, a wheel target and measured wheel speed. |

Hardware deployment is pending for the handoff to Kitty. The new limits take effect on the vehicle once the milestone 3 firmware is installed.
