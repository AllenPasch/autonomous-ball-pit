# Designing the 40C3 guest and supervisor experience

A guest should be able to open the website, ask for a pickup and walk over when the pit arrives. A nearby guest can use the same website to steer even if autonomous pickups never ship. A teammate beside the pit can see who is asking it to move, why it is waiting and whose brake they can release.

**Apply these safety decisions to every new or revised UI.** The layout, artwork, wording and widgets can change. Keep Stop reachable while a driver holds Forward. Show “Stop requested” while waiting for the vehicle to respond. Respect each role’s permissions for driving and viewing people’s locations. A supervisor can open a guest’s actions in a sheet or a menu. If the queue reorders while it is open, releasing the brake must still affect only the selected guest.

| What are you working on? | Where to start |
|---|---|
| Inviting someone, steering from a phone, supervising or blocking a guest | [Guests, supervisors and controls](people-and-controls.md) |
| Showing people on the map, choosing a pickup or handling a blocked aisle | [The map and pickup queue](map-and-pickups.md) |
| Reaching the pit over unreliable Wi-Fi, local Bluetooth, or adapting it to the venue | [Connections, venue and build ideas](connections-and-build.md) |

Guest accounts and the supervisor dashboard are planned for milestone 8. Autonomous pickups are planned for milestone 11. [Build milestones](../safety-plan/README.md#build-milestones)

## Where the safety decisions live

| When a UI change affects… | Use the existing decision |
|---|---|
| Who may steer, when a supervisor is present, proximity to the pit, or manual takeover | [Driving permissions and phone mockup](../safety-plan/README.md#what-the-driver-sees) |
| A Stop, an offline user, a boarding timer, an entrance hold, a detour limit or a light signal | [Stopping, boarding and signals](../safety-plan/stopping-and-tests.md) |
| What the wheel controller can accept or how it brakes | [Milestone 3 wheel limits and timeout](../milestone-3/wheel-limits-and-timeout.md) |
| Why manual movement is slowed or refused, or when a new press is needed | [Milestone 5 assisted driving](../milestone-5/design_draft.md) |

The speed tradeoff matters to the interface. The aim of roughly half walking pace on a straight is to make a trip across a hall practical. A pivot swings the front step towards people beside the pit, which is why turns have a lower limit. The crew take turns attending the pit, including while parked. They can intervene, look after removable electronics and see who has physical access to the connectors.
