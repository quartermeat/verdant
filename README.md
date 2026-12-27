# Verdant

![A forest under a ringed giant](docs/preview.png)

A lush alien world to wander in first person, built with Unreal Engine 5.9 on Linux.

Run `make assets` once to generate the materials, then `make run` to play. It uses lighter graphics when less than 8 GB of graphics memory is free.

| Action | Keyboard | Mouse only | Gamepad |
|---|---|---|---|
| Look | mouse | move | right stick |
| Walk | WASD or arrows | hold left button on open ground | left stick |
| Mine | F | hold left button on a resource | right trigger |
| Jump | Space | right button | A |

## Mining

One tool collects solids from crystals, liquids from pools and lakes, and gas from vents. Deposits shrink as they are mined and regrow later. Lakes never run out and give the first liquid listed in the world file. The pack is not saved between sessions yet.

Add a resource by adding a line to `resources` in the world file.

## Changing the world while you play

Edit and save [World/planet.json](World/planet.json). The running game checks it four times a second and rebuilds only the sections that changed. A file with a mistake is ignored, and the current world stays.

Distances are in centimetres; colours are linear RGB. C++ changes need `make build` and a relaunch.

The engine is expected at `~/.local/opt/UE_5.9`. Set `UE_ROOT` to use another copy.
