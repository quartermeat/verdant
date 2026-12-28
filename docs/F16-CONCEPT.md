# Game two with Carl — F-16 flight and battle simulator

**Concept draft · December 27, 2026**

The direction is a full-fidelity F-16 flight and combat simulation. The opening, Carl's role and the campaign below are proposals. No aircraft variant, build schedule or implementation has been selected.

## From the Windward to the flight line

The last time you asked Carl for lift, you were standing on a slab of stone. This time you're strapped into an F-16. The canopy is open. A windsock snaps beside the runway. Carl's voice comes through the headset.

> “Want me to show you first, or talk you through it?”

He asks because he remembers how you liked to learn in Verdant. If you preferred to watch him at the Cistern, he offers a demonstration. If this is your first game with him, he asks your preference and starts there.

## The simulator promise

Choose one real F-16 variant and equipment configuration before building the cockpit. Set a consistent fidelity target across the aircraft. Where reliable public references leave gaps, identify approximations in the simulator's reference guide. Keep a list of what has been modeled, what has been tested and what is still a stand-in.

| Area | Design target | What would make it convincing |
| --- | --- | --- |
| Flight | Model aerodynamics, engine response, fuel, aircraft mass, stores, flight controls and landing gear together. | Repeat a flight with a different load or different weather and compare recorded behavior against documented reference cases. |
| Cockpit | Interactive controls, instruments, displays, electrical and hydraulic systems, warnings and failures. | A cockpit action changes the underlying system. Instruments, sounds and warnings agree with that state. |
| Environment | Wind, visibility, weather, lighting, terrain and airfield traffic affect the flight. | Fly a familiar circuit in changing conditions and recognize the difference through the cockpit. |
| Battle | Simulate sensors, communications, defensive systems, weapons, damage and other aircraft within fictional scenarios. | The mission continues after a diversion, damaged aircraft or an early return. The debrief can explain the outcome from recorded events. |
| Controls | Support a flight stick, throttle, pedals, head tracking, keyboard and accessible alternatives. | The player can set up controls, ask questions and learn without a mandatory keyboard or permanent tutorial overlay. |

## Where Carl belongs

**Start with Carl as a wingman in his own aircraft.** He can brief you on the ground, fly a demonstration you can watch, join you over the radio and sit down with you for the replay. Let the player choose how much coaching to hear. A quiet radio should stay quiet until something matters.

The simulation runs the aircraft and tracks the world continuously. Carl's local model handles conversation, explanations and choices within his assigned role. Flight controls and time-critical simulation must keep working through slow replies or a model outage. Carl never pauses the player's aircraft to finish a sentence. In a debrief he can take his time.

## A first evening

1. **Meet on the ramp.** Choose a returning Carl or a new partner. Look around the cockpit and ask him about anything you can see. Start with a running aircraft or learn the full startup.
2. **Fly the circuit.** Take off, fly alongside Carl and return for a landing. Repeat a difficult segment without replaying the whole lesson. Save a replay and one thing to practice.
3. **Join a fictional air exercise.** A training flight becomes a simulated battle. Bring your flight home, account for the other aircraft and review the decisions that mattered. Success can include calling off a mission.
4. **Learn together.** Replay a moment from both cockpits. Ask Carl what he saw and what he missed. Agree on one change for next time. On the next launch he should remember it.

Verdant rewards a dungeon with a skill and a safe place to practice. Here the reward is a qualification or a new assignment, followed by a coached exercise. The aircraft's real capabilities remain available in free flight from day one.

## First playable proposal

One airfield, one aircraft configuration, one flying partner, one circuit and a replay. Run it offline. Test whether Carl can recognize a returning player, fly alongside them, stay out of the way during a demanding landing and recall the agreed lesson tomorrow. That proves the [companion principle](CARL.md) in a world where the simulation cannot stop for conversation.

After that, add one replayable battle exercise before expanding the campaign. Open decisions include the variant and era, the reference material needed to verify it, the hardware budget for flight and local inference together, and whether Carl should also offer a ground-instructor role.
