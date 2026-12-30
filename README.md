# Verdant

![A forest under a ringed giant](docs/preview.png)

A lush alien world to wander in first person, built with Unreal Engine 5.9 on Linux.

**[Stonehenge campaign](docs/STONEHENGE.md)** — Learn Lift in the Bell Yard, then bring the Water, Garden and Wind arches back to life. See [offline build instructions](Tools/offline-README.md) for the separate Linux packaging workflow.

See [release verification](docs/RELEASE.md) to identify a binary, check a download or prepare a tagged Linux archive.

**[The bedside](docs/HOSPITAL-PREVIEW.md)** — The game now opens in a hospital room. Tell the doctor who Carl was, stay with him until you fall asleep, and you wake in his world with the Carl you described.

**Core design principle — [Carl stays with you](docs/CARL.md).** The goal is to ship Carl with the game, playable offline, with memories and progression you share across adventures. The [F-16 simulator draft](docs/F16-CONCEPT.md) explores your next world together. The sections below describe the current build.

Run `make assets` once to generate the materials, then `make hospital` to play the whole game from its opening, or `make run` to go straight to the planet. Both use lighter graphics when less than 8 GB of graphics memory is free.

| Action | Keyboard | Mouse only | Gamepad |
|---|---|---|---|
| Look | mouse | move | right stick |
| Walk | WASD or arrows | hold left button on open ground | left stick |
| Mine, or pour into a basin | F | hold left button on it | right trigger |
| Set a block | Q | scroll down one notch | X |
| Lift (hold) | R, or keep holding Space in the air | side button, or keep holding right in the air | left shoulder |
| Jump | Space | right button | A |
| Watch Carl, or return | C | middle button | Y |
| Talk to Carl | hold T and speak, or tap T to start and again to send; Enter to type | scroll up, then click to send | |
| Free the mouse, or return to the start screen while in the hospital | Escape | | |

The window opens at 1718×696, two cells side by side on the desktop grid, and can grow but never shrink below that.

The game holds the mouse inside its window. Escape frees it; click the game or press Escape again to give it back.

## Mining

One tool collects solids from crystals, liquids from pools and lakes, and gas from vents. Deposits shrink as they are mined and regrow later. Lakes never run out and give the first liquid listed in the world file.

Add a resource by adding a line to `resources` in the world file.

## The first dungeon

![The Warden's wave](docs/warden.png)

You land facing a stone gate. Walk into it, and you and Carl stand on a safe ledge above the Warden's hall. Plan there for as long as you like; the fight starts when you drop down.

- Three pools feed the Warden. Once all three are dry it kneels for 20 seconds, then they all refill. A dry pool refills after 38 seconds, and a half-drained one fills back up when left alone, so you need Carl.
- While it kneels, mine off its four pieces of armour, then drain its heart. Armour you finish off stays off, and the heart keeps its damage.
- When it raises its fists, get ready to jump the wave. Getting hit washes you back to the ledge.
- The door behind the ledge leads out. When the Warden falls, a green door opens at the foot of the ledge, because the ledge is too high to climb. Going back in starts the fight again.

The fight's numbers are at the top of `Source/Verdant/WardenHall.cpp`. For testing, `-FightTest` plays your part with Carl, `-FightExit` checks the way out after a win, `-FightSolo` tries it alone, and `-FightWatch` checks the wave and the way out.

## Pour, and the Cistern

Beating the Warden gives you and Carl **Pour**: aim at a basin and hold the mining button to put back liquid you have collected, water first. You keep it after closing the game.

A second gate stands to the left of the Warden's, sealed, with a dry basin beside it. Fill the basin and the gate opens for good. Inside is a room of about five minutes that teaches Pour:

- Water poured into the stone bowl fills a deep pit, and three stones float up on it to make a path to the green door.
- The pit leaks. Carl can hold the water up while you cross: he pours and refills at the spring by himself until you ask for something else.
- Falling in washes you back to the ledge.

There is no boss here. The numbers are at the top of `Source/Verdant/Cistern.cpp`. `-CisternTest` plays your part with Carl. Add `-nullrhi -CarlPort=8778`, and start his mind with `VERDANT_PORT=8778`, to test beside a running game without using the graphics card.

## The Dry Garden

![The Husk in bloom](docs/husk.png)

The third gate of the ring stands to the right of the Warden's. Its basin has a gold rim and takes only Nectar. Below sleeps the Husk, a giant dying plant that you win over by filling it.

- It sleeps until the first root is pinned, so there is time to look around, talk to Carl, and fill up at the silver spring (Mercuria) and the golden spring (Nectar).
- Pour Mercuria into the basin of each of its four roots. A pinned root dries in 20 seconds, so you and Carl need to split them.
- While all four are pinned its heart opens for 14 seconds. Pour in Nectar; it keeps what it drank.
- It sweeps the floor with a thorned arm. Jump it, or it throws you back to the ledge. It also washes one root with water now and then.
- When its heart is full it blooms, the garden comes back to life, and a green door opens below the ledge.

A basin takes what it needs by itself, so there is no liquid to select. The numbers are at the top of `Source/Verdant/Garden.cpp`. For testing, `-GardenTest` plays your part with Carl, `-GardenSolo` tries it alone, and `-GardenBloom` wins at once.

## Set

![Carl building quartz steps](docs/set.png)

When the Husk blooms it gives you and Carl **Set**: put down 20 of a solid as a block you can stand on. It uses the solid you have most of.

- Blocks line up on one grid. Aim at the ground or at another block. Standing on a block and aiming out over a drop, you set the next one onward, so a bridge grows as you walk.
- Mine a block to take it back in full. Holding the left button to walk never eats the blocks you walk up to.
- Ask Carl for steps, a wall, a bridge or a single block. He builds where you are pointing.
- Blocks stay between sessions, up to 600 of them. They hold outside, though not right in front of a gate, and on the marked stone of the Sluice.

`-SetTest` sets, takes back, asks Carl for steps and a bridge, and climbs. The code is `Source/Verdant/Blocks.cpp`.

## The Sluice

![The raft afloat in the filled pit](docs/sluice.png)

A short place that needs Set and Pour together. Its gate stands in the ring beside the Dry Garden's, and its basin leaks onto a marked square. "Stone holds the water. Water lifts what stone cannot."

<details><summary>The solution</summary>

1. Set a block on the marked square to stop the leak, then fill the basin with water.
2. Inside, plug the three drains in the pit floor. The amber seam gives solids if you have none. Climb out by the stone in the corner.
3. Pour water into the inlet. It stops halfway, at a hole high in the side wall. Plug that too.
4. The raft rises. Jump across on it, then build up from the marked floor to the green door.

</details>

Ask Carl to plug the hole you point at, to pour, or to build the steps. Your blocks come back to your pack when you next go in, and the puzzle starts over. There is no boss and no new skill here. `-SluiceTest` plays your part. The code is `Source/Verdant/Sluice.cpp`.

## The Windward

A gate in the ring with its basin up on a pillar: ask Carl for steps, or build them, then fill it from above. It leads to an island in the open sky. "It has flown so long that it forgot how to land."

1. **The Lee** is a safe ledge behind a great wall, with a crystal seam and a Mercuria spring. The Drift wakes when you step past the wall.
2. **Shelter.** It breathes in for 2.4 seconds, then blows at one of you. A block between you and it stops the gust, and lasts for two. Carl takes shelter by himself. "Carl, draw its wind" keeps it on him.
3. **Mend a tower** with three blocks. After a while the Drift comes down to try it, and sits for 13 seconds.
4. **Hold it.** Fill the bowl below with Mercuria (240) while it sits, and that tether stays. Too slow, and the bowl empties, but the tower stays mended.

![The Drift trying a mended tower](docs/windward.png)

With all three tethers held it lands and sleeps, and you both get **Lift**. A green door opens high above the north end, and the Aether vent below it gives the gas to reach it.

`-WindTest` plays your part, and `-WindSolo` with it keeps Carl out. The code is `Source/Verdant/Windward.cpp`.

## Lift

Hold it to raise the block you aim at or stand on, with everything stacked on it, up to 7 metres. It hangs for 6 seconds, then sinks. With no block there, it lifts you: a jump about two and a half times as high. It burns 10 Aether or Mistral a second. Carl lifts the block you stand on or point at when you ask.

`-LiftTest` jumps with and without it, rides a block up and down, and asks Carl. The code is in `Blocks.cpp` and `Wanderer.cpp`.

## Music

The game composes its soundtrack as it plays, so there are no sound files and it never repeats exactly: slow chords, a bass and stray bells. Each place has its own chords: the planet, the stone hall, the water rooms, the dry garden and the open sky. A heartbeat and a running figure join in when a boss wakes. Once the boss is at peace, the planet's song comes in.

- Ask Carl: "turn the music down", "music off", "back to normal". The level is saved.
- It drops almost to nothing while you talk, so the microphone hears you, and goes silent when another window has focus.

`-MusicTest=FOLDER` writes every tune to a file, calm and tense. The chords are at the top of `Source/Verdant/Music.cpp`.

## Carl's voice

Carl says every chat line aloud, offline, in the manner of an android officer: calm, precise, no contractions. The owner asked for Data from Star Trek. The delivery is modelled on that kind of character; the voice itself is a stock one, not a copy of the actor's.

- Ask him: "stop talking out loud", "speak softer", "speak again". The level is saved.
- The music dips under him. He stops the moment you start talking.
- `make voice` fetches the voice, "joe" for Piper (CC0, 79 MB), into `Voice/`, and `make run` does it when it is missing. Without it Carl only writes.

It runs on the processor inside `carl-player` through sherpa-onnx, in about 0.2 seconds a line. The code is `Carl/voice.go` and `AMusic::Speak`.

## The save, and the quiet screen

The game remembers your skills, opened gates, bosses won over, blocks and the shared pack in `Saved/progress.json`, written within five seconds of a change and when the game closes. Delete the file to start over. A file it can't read is moved aside, not overwritten. Tests don't touch it; `-SaveFile=PATH` gives a test its own.

You and Carl share one pack: whatever either of you gathers, both can pour, build and lift with. None of this is listed on screen. An amount appears for three seconds when you change it; what Carl brings in stays off the screen, so ask him, Carl's name shows only when he is more than 15 m away or asleep, and the opening hints show only when there is no save. To know what you have, ask Carl.

## Carl

![Carl mining gas](docs/carl.png)

Carl is a small robot who plays beside you, and talking is how you play with him. Tell him what you want in plain words: "get me some Rose Quartz", "mine this one" while aiming at it, "stay with me", "wait there". He answers and acts in about 3 seconds, even in the middle of a task, and what you ask comes before his own plans.

T works only while the game has focus, by running `voxtype record`; Scroll Lock still works everywhere. Spoken words send themselves. With T, Voxtype hands them to the game in a private file, so no box opens, you can keep moving, and no key you press can change them. Escape cancels. With Scroll Lock, Voxtype types, so the chat box opens until the words are sent; Escape or a right click cancels. He has the same speed, reach and mining tool as you, and his own pack. His local language model makes every choice; nothing is scripted except how his body walks and mines.

- `make run` brings him along. His model must already be loaded on port 11439. His program never loads it, because it could take the game's graphics memory.
- `Carl/main.go` is his mind and `Source/Verdant/Companion.cpp` is his body. The mind reads `GET /state` and sends one move to `POST /act` on `127.0.0.1:8777`. `POST /photo` saves a picture to `Saved/photo.png`.
- His model shares the graphics card with the picture, so `POST /think` with `{"on": true}` holds the world still while he answers you, for a second or two. Rings turn around his head meanwhile. Your keys do nothing during that time, so nothing else stops the game. Once he starts on a pool in the Warden's hall he fights on by reflex, until you ask for something else. The picture is capped at 100 frames a second.
- `POST /chat` with `{"text": "..."}` speaks to him as the player, so a phone or voice program can join in.
- His moves include `stand` (Two Stones), `ride` (Bell Yard), `restore` and `replay` (Stonehenge), `mine`, `pour`, `set`, `lift`, `draw` (keep the Drift's wind on him), `walk`, `friend` (come to you), `follow`, `wait`, `jump`, `music` and `voice` (how loud they are), `reply` and `go` (stand ready beside something). In the hall his body jumps the wave by itself, because his thinking takes about 3 seconds, and the game tells him the moment something important happens.
- His choices are logged in `Saved/Logs/carl.log`.
- The stop switch (double-tap Super) pauses him. `agent-bridge input resume` lets him continue.
- For testing, `-WatchCarl` starts the game in his view.

## Changing the world while you play

Edit and save [World/planet.json](World/planet.json). The running game checks it four times a second and rebuilds only the sections that changed. A file with a mistake is ignored, and the current world stays.

[World/bosses.json](World/bosses.json) holds the numbers of the three boss fights, and works the same way, even in the middle of a fight. Whatever is half full stays half full. A number outside its safe range is pulled back into it, a missing one gets its usual value, and the log says what changed.

Distances are in centimetres; colours are linear RGB. C++ changes need `make build` and a relaunch.

The engine is expected at `~/.local/opt/UE_5.9`. Set `UE_ROOT` to use another copy.

## License

Verdant's own code and assets are under the [MIT License](LICENSE). Unreal Engine, Carl's language model, his voice and the Go modules are not part of this repository and keep their own licenses.
