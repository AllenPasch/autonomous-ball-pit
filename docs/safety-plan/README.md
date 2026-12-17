# Ball pit safety concept

One teammate stays beside the pit whenever it is in use. The required build is a slow, manually driven ball pit. Obstacle assistance, phone controls and autonomous pickups are optional.

![A teammate stays beside the pit. The onboard controller checks for fresh input. The wheel firmware limits speed and turning, calculates both wheel targets and brakes locally if serial commands cease. Either physical stop cuts drive power independently.](figures/motion-overview.svg)

<img src="figures/vehicle-concept.jpg" width="520" alt="Concept drawing seen from the front and side. One padded step leads through the open short end. Netting covers the sides, back and roof. The rear drive wheel has a guard, and a red stop button is beside the entrance.">

The base is a carpeted **1 × 2 m Mott Praktikus Light Nr. 11003**. The deck with its panel weighs **34 kg**. The two rear drives are **10-inch Cool&Fun pneumatic hub wheels** (Ø254 mm, 35 psi). The team ordered the **Pi 5 (4 GB), one C1 lidar and eight sonars**. The second red stop goes at the rear. Wheel loads, sensor coverage and loaded stopping distance remain unverified. [Hardware and axle placement](../codex-initial-plan/platform-and-wheels.md)

**Motion limits.** Up to **2.5 km/h forward**, **0.5 km/h backward**, and **3.8°/s when turning**. The drive-wheel speed ramp gains at most **5 RPM/s**. Either red button cuts traction power independently. The chassis can coast after a power cut.

**Milestone 5 braking.** Release the control and the pit eases to a stop at **B90**. If an obstacle suddenly blocks the path, the Pi chooses the gentlest brake that fits the remaining space. If none fits, it asks for the strongest permitted stop. The Pi sends the braking strength. Once the wheel board accepts the stop, it can finish the speed changes locally even if the Pi falls behind. [What the levels mean](stopping-and-tests.md#powered-braking)

**What the simulation showed.** With a wall in view throughout the approach, the model stopped about 8 cm short. With an obstacle first seen 50 cm ahead at full speed, the strongest brake still resulted in contact. The two front sonars leave blind spots. [Software tests and assumptions](../../pi/README.md#simulation-results)

[Build milestones](#build-milestones) · [Control system](#who-can-command-the-wheels) · [Phone mockup](#what-the-driver-sees) · [Sensor placement and optional vehicle checks](stopping-and-tests.md)

## Build milestones

**Required** describes what gets built. Every team-run test or demonstration is optional, including in required milestones. Software development and delivery proceed even if the team runs none.

| Milestone | Commitment | What the team gets |
|---|---|---|
| **2 · Wheel proof** | **Required** | **Kitty’s** prototype drove the raised wheels from an iPhone over the ESP32 hotspot. The app also supports paired Bluetooth. [Recorded bench setup](../milestone-2/notes/2026-12-07-wheel-bench.md) |
| **3 · Firmware limits** | **Required** | The ESP32 stops sending serial commands when either iPhone input or wheel feedback expires. The motor board limits forward speed, reverse speed and turning. It brakes both wheels to zero locally when its serial timer expires. [Optional raised-wheel checks](../milestone-3/wheel-limits-and-timeout.md#what-to-record-on-the-raised-wheel-rig) |
| **4 · Rolling platform** | **Required** | Mount the two fixed drive wheels and two front swivel casters for supervised manual driving. Optional closed-floor trials cover the empty and ballasted platform and both physical stops. |
| **5 · Driver assistance (ADAS)** | Optional | The drive ESP32 relays phone input. A separate ESP32-S3 sends raw front sonar readings. Both use USB. The Pi filters the readings, uses Nav2 for approach and [checks speed against clearance](../milestone-5/stopping-lookup.md) through braking. Only the Pi writes to the wheels. New wheel firmware uses [one smooth trajectory](../milestone-5/braking.md) for driving and stopping. Losing driver input, sonar data or wheel reports calls for normal braking while the Pi can send commands. The supervisor watches the entire path, including the rear blind spot during reverse. [Milestone 5 design](../milestone-5/sonar-assisted-manual-driving.md) |
| **6 · Ball pit body** | **Required** | **M4, the construction lead,** designs the enclosure, padded front step and wheel guards on the platform. Reserve mounting space, clear sightlines and protected cable routes before fixing the net or panels. Compare stopping distance and balance. B60 is a candidate for the wheel watchdog. A rider observation is optional and subject to a separate safety assessment. [Placement sketch](stopping-and-tests.md#where-the-sensors-need-to-see) · [Standing-rider braking trial](stopping-and-tests.md#milestone-6-standing-rider-braking-trial) |
| **7 · Sensor installation** | Optional | Mount and wire the remaining sonars, C1 lidar and front entrance sensor. Their positions on the finished body must give full coverage for every enabled movement, including both ends during a pivot. Refine both turn zones and recalculate each sonar’s timeout for its final polling schedule. Inhibit movements that lose required coverage. Review rear protection, clearance and the installed wheel image. [Vehicle evidence](stopping-and-tests.md#milestone-7-vehicle-evidence) · [Placement and fault behaviour](stopping-and-tests.md#where-the-sensors-need-to-see) |
| **8 · Website and app** | Optional | Add guest and supervisor controls using the same driving rules. The mobile website covers guest use. The app can share its UI and add supported local functions. |
| **9 · Intention lights** | Optional | Keep the 40C3 state colour visible. Blink the turning side amber and the rear pale white for any permitted reverse travel. [Signal layout](stopping-and-tests.md#exterior-light-signals) |
| **10 · Wireless remote** | Optional | A dedicated handheld connects over **Bluetooth to the Raspberry Pi**. It requests manual movement with supervisor-level driving authority and the same onboard stop checks. |
| **11 · Autonomous trips** | Optional | Nav2 drives to queued map destinations while supervised. Manual takeover, entrance holds, obstacle checks and physical stops still take priority. |

## Who can command the wheels

![Initially the iPhone connects to the drive ESP32, which commands the wheel board directly. At milestone 5 the Raspberry Pi receives phone requests from the drive ESP32 and front sonar readings from a separate ESP32-S3 over two USB links. Only the Pi commands the wheel board over UART.](figures/command-paths.svg)

The attending operator watches the whole platform, including the rear corners during a turn. In the assisted build, the Pi requests B90 when driving permission ends. A [relevant stop-zone hit](../milestone-5/sonar-assisted-manual-driving.md#hard-brake-triggers) or explicit hard-stop command takes priority. A weaker request cannot interrupt a committed stop. During powered control the Pi keeps requesting a stop if wheel reports are lost. Freewheel stays silent. If commands stop reaching the board, the wheel watchdog takes over. A detected link failure or obstacle cancellation requires a fresh press after recovery. A [one-way command failure](../milestone-5/sonar-assisted-manual-driving.md#detected-and-undetected-loss) can escape detection. A delivered command may still take effect if the following neutral is lost. The team can still steer around a blocked route if the planner is down and the independent obstacle checks work.

The Bluetooth handheld needs a Pi in the command path even if the team skips milestone 5. Autonomous trips also need a usable map position. A sonar-only milestone 5 can demonstrate a manual veto before the pit can locate itself in the hall.

## What the driver sees

![Two example phones. Teal Fox sees “Obstacle blocks left turn.” The same reason appears beside Teal Fox in the supervisor’s user list. Both screens retain a red octagonal Stop.](figures/driver-and-supervisor.svg)

**Hold Forward to go straight, or hold one turn button to pivot.** Stop stays tappable even with another finger down. Any signed-in supervisor or unblocked guest can Stop even with an old driving ping or while someone else is steering. It cancels movement and applies the pressing person’s brake. Each connected supervisor sees an obstacle refusal beside the correct guest. The example is in English. The interface also supports German.

With assistance enabled, each press selects one direction. Lift and press again to change direction. A change during a hold cancels it. **Obstacle ahead · Forward blocked** explains why that direction is disabled. Stop stays available. After the pit stops, a fresh press can request a clear turn even while Forward remains blocked. Clearing the obstacle never restarts a held command. [How the Pi checks each movement](../milestone-5/sonar-assisted-manual-driving.md#which-directions-are-blocked)

In assisted mode, **Stop requested** means the phone is waiting for confirmation. **Drive inhibited** means the Pi has confirmed that movement commands are blocked. The pit may still be slowing. If confirmation is lost, the phone shows **Vehicle status unknown**. Only [fresh wheel evidence](stopping-and-tests.md#confirming-standstill) can indicate standstill.

Guest steering needs a phone location within **20 m** and at most **60 seconds** old. The check uses the pit’s last known position regardless of age and can pass through a booth wall. The attending supervisor watches the actual path. The current driver has a **2-second** reservation. Manual input preserves queued stops and pauses waypoint driving and new waypoint requests for **10 seconds**. A healthy supervisor round trip to the vehicle is required throughout web driving and autonomous operation.

## Feedback from the team

- Can the teammate walking alongside reach a physical stop from either end?
- Where would a shoe disappear behind the finished guards during a turn?
- Which failure would you most want to understand on the ballasted platform?

[What stops the pit and how to test it](stopping-and-tests.md) · [Detailed project concept](../codex-initial-plan/concepts_brief.md)

<details>
<summary>Vehicle illustration source</summary>

The built-in image generator produced the concept drawing with this prompt.

> A wide three-quarter concept drawing for a makerspace safety guide, showing the front and one long side of a homemade rideable ball pit. The narrow, padded open entrance and single full-width padded step are on the short front end of a 1 m wide by 2 m long carpeted metal deck. A tall box-shaped mesh net encloses both long sides, the rear and the roof. Low solid padded sidewalls hold the coloured balls. Show two small front swivel casters tucked under the front, and the visible rear hoverboard wheel protected by a rounded close-fitting guard. A red mushroom stop button is accessible beside the front entrance. Restrained technical pen and coloured-pencil illustration on warm white, shallow shadows, entire vehicle in view. No people, text, arrows or logos.

</details>
