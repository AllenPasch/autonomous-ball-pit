# Guests, supervisors and controls

The website has two roles. A guest can request a pickup and steer from a nearby phone. Supervisors have the guest controls plus a view of everyone using the pit. Several supervisors can use it at once. The permission to move, personal brakes and manual handover apply across all their screens. [Driving rules](../safety-plan/README.md#what-the-driver-sees) · [Personal brakes and boarding](../safety-plan/stopping-and-tests.md#personal-brakes-and-boarding)

## Invite a guest

| What happens | Decision and reason |
|---|---|
| A supervisor taps **Add User** | Show a QR code and editable colour and animal. Choose randomly among the combinations most distinct from the avatars already on the list. An avatar helps the supervisor remember whom they invited and recognise repeated misuse. Display the animal’s name so colour vision is unnecessary. |
| Someone scans the code | The website immediately trades the one-time code in the URL for a guest session. Only the first successful claim counts, even if two phones scan together. The supervisor can edit either avatar field before or after the claim. Both refer to the same guest. |
| The invitation goes unused | It expires two minutes after generation. Editing the avatar or redisplaying the QR keeps the same deadline. **Generate new QR code** gives that guest one fresh invitation, even if tapped twice, and keeps their colour and animal. The expired code stays unusable. |
| The guest returns the next day | The same browser on that device remembers the guest and their avatar. Signing in again should not take the supervisor’s time. The separate offline rules still expire driving permissions, brakes and waypoints. |
| The event sign-in ends | Use **00:00 on 31 December 2026, Europe/Berlin**, the end of 30 December in Hamburg. The backend closes open guest sessions and rejects later guest commands, reconnects and QR claims. This is the chosen cutoff even if Congress ends earlier. |

## The guest’s phone

- **Steering.** The driver can watch one movement at a time by turning in place, then driving straight. During a press only the held button and Stop stay active. A second finger on a disabled button does nothing, even when the first finger lifts. Cancelling the touch ends the movement. If Stop interrupts Forward, the original finger cannot restart it when the brake is released. Manual driving needs a new press. [Driver mockup and controls](../safety-plan/README.md#what-the-driver-sees)
- **Location permission is for steering.** Offer **Share location to steer**. A guest can decline and still choose a pickup or apply their brake. Explain whether steering is locked because the phone needs a current fix, the pit has no known position or the guest is too far away. Use the reported horizontal distance to the drive axle directly. Counting uncertainty against the distance could lock out someone standing beside the pit indoors. A booth wall between the phone and pit does not disqualify the guest. The supervisor beside the vehicle watches its path. [Distance and age limits](../safety-plan/README.md#what-the-driver-sees)
- **A live phone and a fresh location are different things.** Recheck eligibility on a position change and throughout a hold. Only a new phone fix advances the location timestamp. Withdrawing permission or losing eligibility ends the gesture. A fresh eligible fix enables a new press. A refused press takes no driver reservation and adds no delay to pickups.
- **A hidden driving interface stops participating.** When the controls leave the foreground, that session stops sending keepalives. This applies when someone switches tabs or applications, minimises the window or locks the phone. A live second supervisor cannot keep the first person’s gesture going. Show “Stop requested” while awaiting a reply, “Drive inhibited” on confirmation or “Vehicle status unknown” if feedback is lost. Claiming the pit is at rest requires current evidence of standstill.
- **While a brake is on**, guests cannot steer or add a new destination. Another unblocked guest can still apply their own Stop, release their own brake or clear their existing waypoint. On reload, show the current brake or boarding screen, including any time left. The disconnect grace period keeps a brief Wi-Fi interruption from releasing someone’s brake, while allowing the pit to leave if a phone is abandoned. [Guest brake screens](../safety-plan/figures/guest-brakes.svg)

## The supervisor’s view

Show each person once. Use the first matching row below, with blocked guests always last. The order lets the person beside the pit find the upcoming rider or the person who just moved it.

| Order | People to show |
|---|---|
| 1 | People with a pickup, in stop order. Put the stop number inside a target icon. People sharing a stop have the same number. |
| 2 | Recent manual drivers, most recent first. The sorting window is open. |
| 3 | Other supervisors with a healthy keepalive. |
| 4 | Guests with a healthy keepalive. |
| 5 | Remaining users, by most recent action. |
| 6 | Blocked guests. |

- Keep the dashboard visible while the supervisor’s own brake is on. The proposed bottom-right Stop changes in place to the round green **Release Brake** for that supervisor. Releasing guest brakes takes an individual action in each guest’s row. Supervisors cannot block one another or release one another’s brakes.
- The proposed visual treatment shows held commands, including Stop, at full opacity. When a command ends, its icon drops to 33% opacity and fades out over five minutes. Dim a disconnected user’s **identity** to 33%. When a waypoint or personal brake is due to expire, count down to the backend deadline inside the disconnected Wi-Fi icon, ticking once per second. A reconnect cancels the countdown. Someone with nothing expiring just looks offline. A redesign should still distinguish “holding Stop”, “recently stopped” and “offline with a brake about to expire”.
- Make the avatar and its status icons one tap target. From that row, remove a waypoint at any queue position, release a guest brake, edit colour and animal, or block/unblock the guest. Keep the menu and any movement refusal attached to the same person through a reorder. Show the refusal in each viewer’s language.
- **Blocking takes effect across every tab.** The backend withdraws the guest’s current control and denies all commands and new connections before notifying open tabs. Each tab replaces the entire UI with a blocked message, disconnects and stops all requests, including polling and reconnects. A tab that missed the notice gets the message on its next attempt. [Effect on the guest’s brake and pickup](../safety-plan/stopping-and-tests.md#personal-brakes-and-boarding)
- **Unblocking is quiet.** After a browser reload, check the guest’s existing identity once. If still blocked, show only the message. Otherwise restore normal access for that avatar, with the current vehicle state. Old commands, brakes and removed pickups stay cleared. A useful message is “A supervisor has blocked your access. Reload this page after they unblock you.”

## Language and visual choices

Start with the 40C3 palette and its Jersey 10 and Hack typefaces. Adapt the layout for small screens and longer German labels. Keep Stop and Release Brake distinguishable by shape and reachable with a thumb. Default to English. Use German if the browser’s first preferred language is `de` or a regional variant such as `de-AT`. Read `navigator.languages[0]` with `navigator.language` as fallback. Translate both roles, including refusal reasons and countdown instructions. Example labels are **Clear waypoint / Ziel löschen** and **Release brake / Bremse lösen**. [40C3 style guide and assets](https://events.ccc.de/congress/2026/infos/styleguide/)
