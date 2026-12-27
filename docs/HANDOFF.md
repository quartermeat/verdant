# Verdant handoff

As of 2026-12-27, 00:50 EST. Owner: the Claude session "Broken keyboard key".

## What the owner asked for

A lush, beautiful fantasy planet, walked in first person. Walking and jumping first; more actions come through play. Then, at 23:25: many resources, and one universal mining tool for liquids, gases and solids. Changes should appear without relaunching.

## State

v0.1.0 builds on Unreal Engine 5.9.0 at `~/.local/opt/UE_5.9` and runs. Checked on 2026-12-27:

- An off-screen photo tour (`-Tour=FOLDER`) visited six places. The tool collected a solid, a liquid and a gas, at 120 to 180 fps in light mode.
- Saving `World/planet.json` changed the running game in about 0.16 s.
- Full quality crashed with 2 GB of graphics memory free, because Carl's model held 19 GB. `make run` picks light mode below 8 GB free. Full quality has not been seen working yet, and the 8 GB threshold is an estimate.
- Not tested: walking, jumping and mining with real input, a deposit regrowing, taking water from a lake, and a broken world file.

The 44 GB engine zip is still in `~/Downloads`. It is no longer needed.

## How live changes work

The game polls `World/planet.json` and rebuilds only changed sections. C++ changes still need a build and relaunch.

## Next

1. The owner plays it and says what to change.
2. Run it at full quality with Carl's model unloaded.
3. Save the pack between sessions, and give resources a use.

## Other changes today

- Voxtype dictation uses the 3.5 mm headset mic at 20% gain, bypasses EasyEffects, and no longer waits for modifier keys. The owner's E key is broken, so expect dictated or E-less messages.
- `crown-grid/Unreal` targets engine 5.6 and has never been built. The installed engine is 5.9.
