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
| Watch Carl, or return | C | middle button | Y |
| Talk to Carl | hold Scroll Lock and speak, or Enter or T to type | scroll up, then click to send | |

## Mining

One tool collects solids from crystals, liquids from pools and lakes, and gas from vents. Deposits shrink as they are mined and regrow later. Lakes never run out and give the first liquid listed in the world file. The pack is not saved between sessions yet.

Add a resource by adding a line to `resources` in the world file.

## Carl

![Carl mining gas](docs/carl.png)

Carl is a small robot who plays beside you, and talking is how you play with him. Tell him what you want in plain words: "get me some Rose Quartz", "mine this one" while aiming at it, "stay with me", "wait there". He answers and acts in about 3 seconds, even in the middle of a task, and what you ask comes before his own plans.

Spoken words send themselves. The game watches Voxtype's state, opens the chat when you stop speaking and sends what it types. Escape or a right click cancels. He has the same speed, reach and mining tool as you, and his own pack, shown on the right. His local language model makes every choice; nothing is scripted except how his body walks and mines.

- `make run` brings him along. His model must already be loaded on port 11439. His program never loads it, because it could take the game's graphics memory.
- `Carl/main.go` is his mind and `Source/Verdant/Companion.cpp` is his body. The mind reads `GET /state` and sends one move to `POST /act` on `127.0.0.1:8777`. `POST /photo` saves a picture to `Saved/photo.png`.
- `POST /chat` with `{"text": "..."}` speaks to him as the player, so a phone or voice program can join in.
- His moves are `mine`, `walk`, `friend` (come to you), `follow`, `wait`, `jump` and `reply`.
- His choices are logged in `Saved/Logs/carl.log`.
- The stop switch (double-tap Super) pauses him. `agent-bridge input resume` lets him continue.
- For testing, `-WatchCarl` starts the game in his view.

## Changing the world while you play

Edit and save [World/planet.json](World/planet.json). The running game checks it four times a second and rebuilds only the sections that changed. A file with a mistake is ignored, and the current world stays.

Distances are in centimetres; colours are linear RGB. C++ changes need `make build` and a relaunch.

The engine is expected at `~/.local/opt/UE_5.9`. Set `UE_ROOT` to use another copy.
