# What stops the pit

[Back to the illustrated overview and milestones](README.md)

All team-run checks on this page are optional. The software can be built and delivered without bench, floor or venue tests. An unmeasured result stays unverified.

| What happens | Vehicle response | What permits motion again |
|---|---|---|
| Anyone presses the front or rear physical stop | Cut power from the battery to the drive. The chassis can coast. | Reset each pressed button locally. Reset alone cannot start motion. Recheck all permissions. |
| Driver releases the control, changes direction within an assisted press, applies a parking brake or the pit arrives at a stop | Request normal powered braking to zero (B90 in Milestone 5). During assisted manual braking, keep checking the path until [standstill is confirmed](../milestone-5/sonar-assisted-manual-driving.md#confirming-wheel-state). The Pi can request stronger braking only for an immediate hazard on that path or an explicit hard-stop. An uncertain zero or a pause after turning cannot trigger it. The [wheel watchdog](../milestone-5/braking.md#watchdog-choice) handles missing motor commands independently. | All applicable brakes clear and the ordinary driving permissions are healthy. |
| Either sonar detects an obstacle in a movement’s stop zone (from milestone 5) | Block the affected directions. A single raw hit in the immediate stop zone or a relevant Nav2 obstacle stop on the requested or still moving path cancels the press. The Pi [chooses how firmly to stop](#powered-braking). | Finish stopping. Each blocking sonar needs two consecutive clear readings for that direction. While slowing, check remaining motion. At confirmed rest check the fixed zone. Recheck the new request before moving. Confirm release, then require a new press. A clear turn may be available while Forward remains blocked. |
| Operator input freezes or the phone or relay link drops | In milestone 5, cancel motion and brake normally while the Pi can send commands. Keep any stronger stop. The direct ESP32 build goes silent. | Restore operator input, then follow [recovery after link loss](#recovery-after-link-loss). |
| Wheel reports stop arriving | During powered control, the Pi cancels the press after [250 ms without feedback](../milestone-5/sonar-assisted-manual-driving.md#wheel-feedback-expiry-and-recovery) and keeps sending normal braking commands. An obstacle stop or explicit hard stop still takes priority. The direct Milestone 3 ESP32 goes silent instead. Freewheel stays silent. | Restore fresh feedback, then follow [recovery after link loss](#recovery-after-link-loss). No manual reset. |
| Commands stop reaching the motor board | After nominally 805 ms without a valid command the powered, enabled board independently brakes at its [watchdog setting](../milestone-5/braking.md#watchdog-choice) or keeps an even stronger stop. Returning telemetry alone cannot reset its timer. | Detected loss cancels the press and requires rearming. If only the command wire fails, feedback may stay fresh. A command received during settling can take effect after release if the next neutral is lost. [Motor-link limits](../milestone-5/sonar-assisted-manual-driving.md#stopping-distance-budget) |
| Last supervisor drops out during phone or autonomous driving | Stop on the short onboard supervisor timeout. The driver also has a separate timeout. | A healthy supervisor round trip and all other permissions. An old manual press cannot restart. |
| Assisted movement is blocked, or required sensor data goes stale | Refuse or cancel the blocked movement. Stale data alone requests normal braking. Milestone 5 permits planned blind spots. From milestone 7, each movement requires sensor coverage of its whole path through stopping. Losing a required input inhibits assisted driving. | For manual driving, restore required inputs and coverage for that milestone, check that the chosen direction is clear, then release and press again. For a blocked autonomous route, retain the queue and replan when a safe path returns. |
| Someone uses the front entrance | With the entrance sensor fitted, stop and hold while anyone occupies it. A sensor fault inhibits movement. | Proposed timing is **10 continuous clear seconds at rest**. Re-entry restarts the count. The other brakes still apply. |

## Recovery after link loss

- **Assisted driving with the Pi.** Require confirmed rest, any pivot pause, release and a new press. A gap in wheel reports alone cannot identify a reboot.
- **Direct ESP32.** Require fresh feedback, a valid release and a neutral frame before fresh movement. The sender does not check for zero RPM. The wheel board still finishes a watchdog stop once it starts.

During powered control, the Pi sends brake commands until it confirms rest. It then goes silent if the driver is still absent. Without wheel feedback it cannot confirm rest, so it keeps braking while it can write. Freewheel stays silent. A separate inactivity timer can still turn the board off. Silence leaves wheel state unknown.

Every valid command resets the board’s timer, including neutral or a faulty sender repeating an old Forward command. In Milestone 5, [watchdog braking](../milestone-5/braking.md#watchdog-choice) ends only when the wheel calculation finishes and both targets and measured speeds have stayed zero for 0.5 s, even on reconnect. Continued silence then releases speed control. [Milestone 3 timeout handler](https://github.com/AllenPasch/hoverboard-firmware-hack-ball-pit/blob/586903671b6437bfbdc04ef82a0d93ec5ee3509b/Src/util.c#L985-L1006)

## Confirming standstill

**How the Pi checks for rest.** A slow wheel can report zero between sensor pulses. During powered braking the Pi waits for fresh neutral commands echoed by the board, zero speed readings from both wheels and the board’s [completion signal](../milestone-5/braking.md#wheel-completion). A valid pending drive command blocks that signal, even if the board has finished its watchdog stop. This still cannot rule out physical drift.

**Freewheel requested** means the phone is waiting for fresh confirmation from both wheel controllers. **Freewheel on** means they have released speed control. A wheel can still creep between Hall sensor pulses. Reconnecting never exits Freewheel. After an explicit exit, or a driver returning after driver-loss silence, the Pi repeats the [startup check](../milestone-5/sonar-assisted-manual-driving.md#confirming-wheel-state). On startup or return, the Pi waits for a fresh report matching its wheel profile before sending neutral. Driving still requires confirmed rest, release and a new press.

**After a turn**, the Pi waits for [1.67 seconds of fresh neutral feedback](../milestone-5/sonar-assisted-manual-driving.md#pause-after-a-pivot) before it allows a new press or Freewheel. Both wheels must report zero RPM for the final 0.5 seconds of that wait. Keep checking for hazards while slowing. A pause alone never requests hard braking.

**Wireless updates** require an [actual upload attempt](../milestone-5/sonar-assisted-manual-driving.md#freewheel-and-wireless-updates) and two seconds of fresh standstill evidence, even in Freewheel. A refused movement restarts this interval. Waiting for eligibility or denying an upload leaves driving available. Unused permission expires within 10 seconds of receipt. After a grant, even if the reply is lost, the Pi keeps driving disabled until the relay confirms no update is pending or active and the driver rearms.

## Powered braking

**Milestone 5 uses one way to move the wheels.** The Pi sends a number describing how firmly to stop. If a write is delayed, the Pi keeps the original obstacle distance and time and checks the remaining room again. The first brake or a stronger request can still arrive late.

The wheel board updates both speed targets locally, aiming for [5 ms between starts](../milestone-5/braking.md#wheel-trajectory). If delayed, it takes one step and skips missed steps. Once it accepts a committed stop, it keeps braking through missed messages. The board limits jerk, the rate at which acceleration changes. Ordinary speed changes use B90 jerk. Stronger braking continues from the current speed and acceleration.

```mermaid
flowchart TD
    approach["Wall ahead with room to slow"] -->|Nav2 lowers speed| track["Keep following the held control"]
    release["Release, Stop or lost permission"] --> routine["B90 · routine stop"]
    hazard["Obstacle requires a stop"] --> fit{"Room to stop?"}
    fit -->|Yes| auto["Gentlest permitted brake that fits"]
    fit -->|No or unknown| urgent["Strongest permitted brake"]
    explicit["Explicit hard-stop"] --> urgent
    link["Motor commands lost"] --> local["Local watchdog brake"]
    routine --> stop["Finish stopping before driving again"]
    auto --> stop
    urgent --> stop
    local --> stop
```

**B90 means 90 cm of nominal braking travel** from a steady 2.5 km/h if braking starts immediately. Smaller numbers mean stronger braking. A level describes the reference curve. The pit can travel farther while waiting for a sensor, while still accelerating or if the wheels slip.

| Setting | What it is for |
|---|---|
| B90 | Ordinary slowing, release, the phone’s **Stop**, a normal finish or lost permission. |
| B80 and B70 | Firmer reference settings. The Pi can also choose between levels for an immediate obstacle. |
| Emergency limit | An explicit `hard-stop`, a confirmed hazard without enough known stopping room, or a motor command timeout. The initial limits remain 0.60 m/s² and 0.75 m/s³. |
| B60 | [Milestone 6 watchdog candidate](#milestone-6-standing-rider-braking-trial). Disabled in operation. |
| B50, B40, B30 and possible B20 | Empty-vehicle modelling only. A phone or a passenger counter cannot enable them. |

**If requests overlap**, the strongest permitted brake wins. A committed stop must finish even if the obstacle disappears or the driver releases the button. A brief wait for Nav2 approval on a still-valid press can ease towards zero and resume before rest. The driver must rearm when the Pi cancels the press. [When stopping is mandatory](../milestone-5/braking.md#choosing-a-stop)

**Automated checks.** The planned [firmware tests](../milestone-5/braking.md#automated-checks) will check the strength the board actually decodes and the resulting travel. They will also fail if the completion signal arrives early or never appears. [Wall replays](../milestone-5/sonar-assisted-manual-driving.md#required-wall-replay) will check gradual approach and sudden hazards separately.

**Earlier results.** The [Milestone 3 model](../milestone-3/wheel-limits-and-timeout.md#overview) travelled 0.873 m in 2.525 s on normal braking and 0.674 m in 1.950 s on hard braking from the 2.49 km/h target. Those are historical wheel targets. The [new calculation](../milestone-5/braking.md) requires new stopping samples. Actual rider balance, wheel grip and loaded stopping distances remain unverified.

At 2.5 km/h each 100 ms before braking adds about **7 cm**. In milestone 5 the pit travels about **5.6 cm** between nominal readings from the same sonar. Eight sonars polled in turn at the same 40 ms spacing would give **320 ms** between looks and about **22 cm** of travel before any extra delays. The hard-stop distance can therefore exceed a metre from the first opportunity to detect someone. In short sightlines the assisted controller should already be at a crawl. A zero velocity alone does not identify a collision. The Pi uses the cause of the stop to select the motor frame. [Planned motor commands](../milestone-5/braking.md#motor-uart)

Milestone 5 enables supervised straight reverse up to **0.5 km/h** with both front sonars healthy. The supervisor watches behind the pit. A raw hit overlapping the padded body still blocks Reverse. No Milestone 5 stop or finish zone projects behind the deck. In the [rear-sonar simulation](../milestone-5/sonar-assisted-manual-driving.md#reverse-approach), Nav2 alone reduces speed for a wall behind the pit. The actual two front sonars cannot do this. Turning is capped at **3.8°/s** assuming at least 1.00 m between the powered tyre centres. With the proposed front step, the far corner travels about 0.48 km/h at that turn limit. [Geometry and effective wheel targets](../codex-initial-plan/platform-and-wheels.md#maximum-velocity)

### Milestone 6 standing-rider braking trial

**Should the wheel watchdog use B60?** Keep the current emergency setting for now. At full speed, the [5 ms model](../milestone-5/braking.md#watchdog-choice) predicts **1.23 m** from the last valid command to zero wheel target with the current limits and **1.15 m** with B60. Both include about **56 cm** before the nominal 805 ms timeout. B60 saves about **8 cm** at the cost of roughly **6% more peak deceleration and 33% more jerk**. Changing the watchdog would be a separate decision from raising the automatic obstacle limit.

**Optional balance observation.** Compare the profiles in simulation first. Any physical comparison starts empty or with secured ballast on the completed pit. Consider a supervised rider observation of the B60 candidate only if a separate safety assessment supports it. Keep B60 disabled in service. Test it only in an isolated configuration. The operating hard-stop uses the enabled emergency limit. Record seated and standing observations separately. A seated result cannot establish standing balance. Research on [standing passengers](https://pubmed.ncbi.nlm.nih.gov/34368094/) shows that the shape of the braking pulse matters. It provides no safe threshold for this vehicle.

- **Too abrupt?** For any rider observation, record the setting, posture and whether the rider stayed balanced, stepped or needed support.
- **Too slow?** Use empty or ballasted results to compare travel with clearance, grip and wheel loading. Record travel after the brake starts separately from the watchdog delay. Use the [profile update procedure](../milestone-5/stopping-lookup.md#updating-the-profile) for changes to braking, jerk, load or geometry. Rerun the lookup and wall tests even if no physical observations are available.

## Where the sensors need to see

![Proposed milestone 7 sensor mounts, seen from above. An entrance zone covers the full width of the step. The trial lidar shelf is beside the opening. During a left pivot the front moves left and the rear moves right. Red buttons are accessible at both ends.](figures/sensing-zones.svg)

| Reserve space in milestone 6 | Optional checks with the sensors installed in milestone 7 |
|---|---|
| Keep both approaches to the front step visible across its full width. Reserve mounts at both edges and protected cable routes. | A shoe entering, leaving or staying still triggers the hold. A loose ball alone should pass. A ball beside a foot must still trigger the hold. |
| Reserve a rigid, adjustable lidar shelf beside the opening, outside the net and inside the bumper. Keep padding and people clear of its scan plane where possible. | If lidar is fitted, move a soft leg target around the pit. Check below the scan plane, behind the net posts and at the far rear corner. |
| Leave mounting space low on the projecting corners and flanks, with clear views past the guards. Keep both red buttons reachable and the entrance clear. | If sonar is fitted, trial the front pair and step-edge pair. Check missed echoes and cross-talk. Repeat both pivot directions with all sensors running. |

**Milestone 5** alternates the two front sonars every **40 ms** (normally **80 ms** per sensor). If the previous measurement is still running, the next waits for completion or the **45 ms** timeout. A missing USB reply fails the poll at **80 ms**. The Pi expires raw readings after **350 ms**. Nav2 allows **450 ms** for each ROS stream. [Two-sonar timing budget](../milestone-5/sonar-assisted-manual-driving.md#sonar-freshness)

**One Nav2 Collision Monitor sets the approach speed.** The [four required speeds and continuous approach](../milestone-5/sonar-assisted-manual-driving.md#forward-approach) must keep working. The [Pi motor writer](../milestone-5/sonar-assisted-manual-driving.md#motor-command-interval) targets 5 ms between frames. The direct ESP32 stays at 20 ms. The Pi checks raw echoes and each proposed write against the [millimetre lookup](../milestone-5/stopping-lookup.md). Use the same Forward speed and shared turn rate limits through braking after release. A lower command alone cannot shrink the protected area. The motor board’s independent 805 ms timeout handles link loss separately. [Distance budget](../milestone-5/sonar-assisted-manual-driving.md#stopping-distance-budget)

**What counts as an obstacle stop?** See the [polygon drawing](../milestone-5/figures/nav2-polygons.svg) and [list of triggers](../milestone-5/sonar-assisted-manual-driving.md#hard-brake-triggers). A single raw echo inside an active inner zone or too close for the speed can commit the pit to stopping even when the median is clear. A new Nav2 stop for the active path also counts on its own. A late event from the same path can look current after a new press. The Pi never reuses a stored event to escalate a later fault. The Pi checks the [remaining stopping room](../milestone-5/stopping-lookup.md#choosing-the-brake) to select the strength. The Pi records possible contact if there is overlap, no brake fits or the available gap or motion is unknown for that hazard. Nav2’s approach prediction alone can slow the pit without requesting a hard stop.

**Turning near a wall.** The same monitor slows each turn according to the corner swing. In the [earlier stationary-wall simulation](../milestone-5/sonar-assisted-manual-driving.md#wall-and-turn-replays-on-14-december), a turn from 20 cm completed 90°. From 18 cm it slowed and stopped normally after a few degrees. Releasing Turn also requests normal braking. A hit in the front 10 cm turn zone still stops a pivot. Even if the point is just outside the corner’s swing, the Pi uses the measured gap along with any tighter limit. It can stop gently if there is enough room. A new immediate hazard in the sweep can still require hard braking. The two front sonars cannot see the whole sweep or distinguish a wall from a person. The replay does not establish a safe gap for people.

**A wall 50 cm away illustrates the difference.** After gradual slowing, the simulated pit can approach at a command of **0.875 km/h**. If an obstacle suddenly appears that close at full speed, the Pi immediately requests the maximum permitted brake. Even then the model can reach the obstacle before stopping. The wall replay does not establish clearance around people. The supervisor watches the whole path, including blind spots. A recognised `NO_ECHO` can mean an empty aisle or a missed obstacle.

| What a sonar sees | What happens |
|---|---|
| One echo indicating immediate danger | Block every movement whose path it threatens. If the requested or still moving path is affected, commit to stopping and choose the brake from the remaining room. We accept the risk of a false stop to avoid filtering out a person. |
| An obstacle with room to slow down | The ESP32-S3 sends raw readings. The Pi supplies Nav2 with each sonar’s latest reading and its three-reading median for gradual approach. The normal finish requests ordinary braking even during a pivot. A pause after turning cannot trigger hard braking. |
| The obstacle leaves a movement’s path | Two consecutive clear readings from that same sonar remove its block for that direction. A single gap between legs cannot restart the vehicle. |
| `FAULT`, a 45 ms Echo timeout or stale data | Cancel the press, inhibit driving and brake normally unless a hazard or explicit hard stop takes priority. Faults bypass the filter. |

[Milestone 5 filter rules](../milestone-5/sonar-assisted-manual-driving.md#what-the-filter-does) · [Nav2 Collision Monitor](https://docs.nav2.org/lyrical/configuration_and_development/configuration_guide/core_servers/collision_monitor/configuring_collision_monitor_node/)

**Milestone 7** requires full coverage on the finished pit. Milestone 6 reserves mounts and cable routes. In milestone 7, mount and wire the remaining sonars, C1 lidar and entrance sensor, keeping cables clear of the step and wheels. Cover the full stopping distance and clearance margin ahead of the padded step, along both sides, behind the pit during reverse, and around the front and opposite rear corner for each pivot. Adjust the mounts wherever the net, padding or guards leave a permanent blind spot. The healthy layout must support every enabled direction.

**Refine the turning zones in milestone 7.** Milestone 5 shares a front stop area between both pivots. Nav2 predicts each turn separately. With the remaining sensors installed, use the finished outline, axle, sensor positions and stopping allowance to check left and right turns separately. Include the step, guards and opposite rear corner throughout braking. In simulation, place obstacles along each turn’s path and outside it. Include a released turn while the wheels are still slowing and Nav2 receives zero velocity. Permit an unaffected turn only when the sensors cover its whole path. Keep the shared envelope wherever the two turns cannot be distinguished reliably. [Milestone 5 starting geometry](../milestone-5/sonar-assisted-manual-driving.md#which-directions-are-blocked)

**Recalculate sonar timeouts in milestone 7.** For each required sonar, use its longest planned revisit interval in the final polling order. Allow for the oldest reading in its median, one withheld `NO_ECHO`, echo and USB time, and a scheduling margin. Update Nav2’s `source_timeout` and check the raw-poll deadline separately. Replay healthy delays and one silent ROS feed with raw polls still arriving. Use the resulting maximum age at a wheel command to recalculate the stopping zones. If there is too little stopping room, poll the sensors for that direction more often or reduce the permitted speed.

If a loose wire, hardware failure or interrupted data link takes away coverage needed for a movement, refuse or cancel that movement until coverage returns. Loss of a required input or the shared Nav2 check inhibits all assisted driving. A fresh press is required after recovery. Physical coverage and loaded stopping distance remain unverified. Any physical trials are optional, and drive power stays off during setup trials with someone on the step.

### Milestone 7 vehicle evidence

**Add rear stopping protection in Milestone 7.** Add a reverse column to the [lookup](../milestone-5/stopping-lookup.md#updating-the-profile) with rear clearance and reverse stopping data. Use the finished outline and sensors to size the reverse approach, normal finish and immediate stop for actual travel during detection and braking. Simulate gradual backing, a sudden intrusion, turning near a rear obstacle, braking after release and sensor loss. Check the opposite rear corner for each turn. Keep a distant wall outside the immediate stop area. Review rear protection, rear coverage and clearance through a stop using the finished guards, padding and sensor positions. Record which parts of the rearward path the sensors can see. Any on-vehicle checks of coverage or loaded stopping distance are optional. Until observed, those results remain unverified.

For wheel firmware, use an existing successful guarded upload record if it identifies the exact board and `BALL_PIT_USART` build. Otherwise record the installed image as unknown. The planned braking compatibility identifier does not identify an exact firmware image. Milestone 5 can exercise the intended image and reverse behavior in software. [Wheel image and feedback](../milestone-3/wheel-limits-and-timeout.md#technical-plan)

## Personal brakes and boarding

![Guest Stop replaces the map with a round green Release Brake button. On arrival the guest sees a boarding invitation, countdown and Release Brake. With 45 seconds left, the +1 minute control is visible.](figures/guest-brakes.svg)

- **Personal Stop** inhibits drive and clears only that user’s waypoint. Each person releases their own brake. Supervisors can release a guest’s brake. Each supervisor controls their own. Blocking a guest ends their command, clears their brake and waypoint, and disables all their web commands, including Stop. Anyone can still press a physical button.
- **Two continuous minutes offline** clear that user’s personal brake and waypoint, including a supervisor’s. An earlier reconnect preserves both. This grace period never extends permission to drive.
- **At a pickup**, reaching 5 m of any member’s pin completes the group at any heading. Once stopped, invite all its online guests together. Each gets two minutes and can add one minute with less than a minute left, capped at two minutes by the backend. Departure waits for every brake and the independent entrance hold.
- **On an autonomous trip**, an extra pickup may add up to 25% to the remaining distance per addition and must preserve the next 10 m of the accepted path exactly. An obstacle can still stop the trip anywhere along that path. If the route is blocked, notify users with waypoints and all connected supervisors.
- **Optional Bluetooth handheld** uses an authenticated, encrypted link to the Pi. Pre-enrol authorised supervisors or their devices before the event. Loss of the active remote ends its command even with another supervisor online. Reconnecting requires fresh input.

## Exterior light signals

The optional lights keep a steady 40C3 status colour visible. Use the first condition that applies. [40C3 palette](https://events.ccc.de/congress/2026/infos/styleguide/)

| 🔴 Red | 🟡 Yellow | 🟢 Green | 🔵 Blue |
|---|---|---|---|
| Stop, entrance hold or fault | Only automatic boarding holds the pit | Permitted, with a driving objective | Permitted, idle |

Use separate indicator segments for the accepted chassis movement. Left and right are relative to the front entrance.

| Movement | What someone beside the pit sees |
|---|---|
| Left or right turn, including a pivot | Both corners on the turning side flash amber `#FAB93E` together. The opposite side keeps its steady status colour. |
| Accepted backward chassis travel | Rear-facing reverse segments blink pale white using the palette neutral `#DFEED5`. A pivot has zero backward chassis travel, even when one wheel runs backward. |
| Straight forward, idle, refused movement or stop | Direction segments stop blinking. The steady status remains visible, including red for a safety stop and yellow for a boarding-only hold. |

Use the accepted manual or autonomous motion after the onboard checks. A queued waypoint or a denied reverse request cannot light a direction signal. Keep status lighting powered when a physical stop disconnects traction.

## How we decide what is ready

Software checks can verify command logic. The optional checks below address behaviour of the physical pit. Leaving them unrun leaves wheel speed, stopping distance and sensor coverage unverified on this vehicle.

![Stopping allowance includes sensor sampling, command delay and actual motion to rest, plus space for a person approaching and variation between tests.](figures/stopping-distance.svg)

| Build stage | Optional check |
|---|---|
| **Wheel bench · 2–3** | The native sender and emulated wheel-board checks cover local braking through silence and immediate power-button disable. The optional physical procedure defines separate clocks for a frozen iPhone, command-wire loss, feedback-wire loss and a held power button. It distinguishes processed controls, wheel targets, estimated RPM and the time to brake onset and rest at each wheel. [Fault targets and evidence](../milestone-3/wheel-limits-and-timeout.md#what-to-record-on-the-raised-wheel-rig) |
| **Bare platform · 4** | Trial the 200 mm rear axle setback. Weigh all four contacts and check the mounts, traction and tipping as ballast moves to the step, rear edge and corners. Start empty. Progress to secured ballast representing two seated adults (140 kg) and three standing adults (210 kg). Measure Forward and both pivots on the intended surfaces. Press each physical button independently and measure the coast. Check that the parked chassis stays put as weight transfers during boarding. |
| **Body (6) and optional sensing (5, 7)** | Reweigh the finished vehicle and repeat stops and stability tests. Compare the B60 watchdog candidate separately from any optional rider observation. At milestone 7, test coverage with the step, guards and net installed. Disconnect the entrance sensor and verify drive is inhibited. Re-enter the clear entrance at nine seconds. Compare a covered cord with a restrained obstruction. Stop pushing on sustained lack of chassis progress, even if a wheel spins. [Standing-rider braking trial](#milestone-6-standing-rider-braking-trial) |
| **Interfaces and trips · 8–11 as fitted** | During a held turn, have a different unblocked user press Stop with a mismatched driving ping. Verify their brake takes effect immediately and older movement stays cancelled. Hide the active phone, lose the last supervisor and disconnect the handheld. Verify the driver and supervisor see the same refusal. Check the Pi under navigation load. Block the next waypoint, steer around it if safe and verify the queue resumes from the actual position. |
| **Lights · 9** | Observe both pivots from front and rear. Only the turning side flashes. With traction disabled, exercise a permitted reverse indication and a rejected reverse request. Apply Stop mid-turn and verify the direction blink clears while red stays visible with traction power cut. |
| **Proposed venue routes** | Walk the same-level route with the finished footprint. Check turns, boarding space, escape-route clearance, crowd sightlines and link coverage in the event layout. The plan assumes organiser permission. |

**What the stopping distance means.** Calculate clearance separately for each movement. Include travel of the farthest-moving loaded edge from detectable hazard to rest, plus space for an approaching person and variation between stops. During a pivot that edge can be a corner. A slow platform can still pin a foot against a wall. Load, wheel mounts, speed and sensing can change that distance. The plate’s **750 kg/m²** distributed live-load rating applies to the original stage supports. Capacity at individual wheel mounts on the converted chassis remains unverified. [Platform label and load cases](../codex-initial-plan/platform-and-wheels.md)
