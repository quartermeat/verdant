# Verdant handoff

## The hospital, live fights and Carl's builders · v0.17.0 · December 30, 2026

The owner wants to play the whole game from the hospital on, until they say otherwise: `make hospital`. "This is amazing."

- **Dr. Vale's questions (v0.19.0).** In the hospital she asks about Carl, and the clock waits. The player answers with T. The answers go into the save as `described`, and Carl wakes as that person. Two silences in a row end the questions, and without any answers he is the usual Carl. The owner played it with their microphone: "so satisfying". Checked with `-BedsideProbe=answer` and with Carl's real model on two descriptions: he took on both and stayed honest about what he can't do. The questions are not asked without Voxtype.
- **Escape (v0.18.0)** returns to the start screen until the player wakes. In Verdant it frees the mouse, as before. Checked with simulated key presses during the visit and the credits (`-BedsideProbe=escape`).
- **Hospital opening.** [Guide](HOSPITAL-PREVIEW.md). Title screen, Start button, 110 seconds at the bedside, then Verdant. Walking out of the door ends the game with the credits. The owner has played both endings.
- **Live fights.** `World/bosses.json` holds the Warden's, the Husk's and the Drift's numbers and is read during a fight. `World/hospital.json` works the same way.
- **Voice.** Holding T sends the words straight to Carl, with no chat box that keys could change. The owner tried it: "That was beautiful."
- **Drowned Hall.** A tall blue light stands over its gate until you can pour.
- **Carl's builders.** [Design](CARL-BUILDERS.md). Carl can ask coding agents outside the game for a change after a spoken yes.
- **[A scripted stand-in](AUTOPLAYER.md)** for the player is written up, not built.

Checked: the editor build, Go tests and vet, all seven modes of `Tools/stonehenge_check.py`, and the hospital's stay, early exit and later exit probes. The opening was seen on screen in light graphics mode.

Not checked:

- Carl's builders have only run with stand-ins for the agents. No real agent has changed the game yet. The restart after a finished change is untested. They are off in the hospital campaign, because it uses a save of its own.
- No packaged build has been made with the hospital.
- Nobody has looked at the blue light on screen on purpose. A new save shows it.
- The hospital still needs an art pass.

## Linux release traceability · v0.16.1

Use [release verification](RELEASE.md) for tagged builds, binary identity, archive checks and the pre-publication checklist. Game and companion versions are embedded at compile time. The generated GitHub notes compare with the preceding tag. The first comparison uses the local v0.16.0 campaign baseline. This workflow does not publish or grant redistribution rights.

## Stonehenge · v0.16.0 · December 28, 2026

Read the [play guide](STONEHENGE.md) first. With Pour, Set and Lift already unlocked, try asking Carl “What should we do at the Water arch?” A fresh pair can learn the route through Two Stones, Scales and Windbreak before practicing in the Bell Yard. The remaining draft rooms depend on playtesting. No extra boss flags are required to continue an older save.

### What was checked

- The editor built with Unreal 5.9. The project check, Carl build, Go tests and vet passed. The launcher keeps compositing enabled and chooses lighter graphics when any GPU reports less than 8 GB free or the query has no usable reading.
- Run `python3 Tools/stonehenge_check.py --mode bell --evidence-dir /tmp/verdant-bell-new` from the built checkout. Give each run its own unused directory. All seven modes passed with NullRHI, including state, bell, ring, hall, garden, wind and lift. The Bell Yard covered two rides, beam catch, support, water lock, exit and replay. The finale saved three arches and the completed circle.
- A copy of an established save retained inventory, gates, all three skills and 16 placed blocks. Live Carl answered a navigation question in 4.43 seconds, poured into the Water basin on request and advanced the objective to Lift. A second profile recorded all three arches and their completion. After a restart Carl recalled the result in 0.25 seconds.
- During FightTest the pair defeated the Warden and exited after 130 seconds. A direct start request was needed after a conditional plan. In both rounds the player drained blue, Carl drained red, and both drained gold. Carl recalled red after restart, kept a correction after a second restart and forgot both red events on two requests. Other events stayed intact.
- These are scripted tests with isolated ports and profiles. Some move the pair directly or fill a pan. Logs include EnhancedInput startup errors under NullRHI, mesh warnings and an existing movement API deprecation. A successful probe does not establish keyboard, voice or controller behavior.
- Offscreen rendering at 960×540 with lighter graphics worked at fresh arrival, at the restored arch and in the Bell Yard. Free video memory dipped to 693 MiB. Those brief captures cannot predict long-session stability. The hint gets faint against foliage, the tallest crystals touch the frame and the bell top crops at entry.

### Next playtest

Use [the scenario checklist](STONEHENGE-QA.md) as a baseline. Walk all three adventures with normal supplies. Swap roles, miss jumps, stop Carl during an action and return after saving at each arch. Check that player-built blocks leave room to navigate. Try dictation, interrupt speech and listen to the ending. Test audio and timing with a human before extending the dungeons.

### Linux campaign preview

The Shipping build includes the world file and all eight runtime materials. Building for Shipping exposed an editor-only argument in the procedural mesh material slot. Removing it allowed the editor and game targets to compile. Seven synthetic tests covered the [offline staging tools](../Tools/offline-README.md). The cooked executable answered on an isolated port, restored the circle via RingTest, and loaded all three completed arches after a restart. Package inventory, model hashes and dynamic library checks passed.

The personal build uses a CPU copy of GPT-OSS 20B to leave the GPU available for rendering. The editor continues to use the existing local model. The launcher reports model warmup in the terminal. Restart the package if a helper fails. Package profiles live under `Verdant/Saved` inside the package. Keep them separate from editor saves.

Keep this build private. Third-party distribution rights, source obligations and exact voice data provenance need review. The executable contains build-time source paths. A disconnected spoken playthrough on a clean machine, reliable mid-session recovery, and sustained performance remain release criteria.

### Offline Carl results

We launched the private package under Bubblewrap with isolated loopback networking, a temporary writable save directory, no desktop, no sound output, no GPU and no host model. The read-only mount prevented the startup script from changing the executable bit. The game already had permission to run. The game answered within two seconds, and the bundled voice synthesized speech. No one listened to playback or tested microphone capture.

An early four-core trial hit the client timeout. With twelve cores the chat endpoint returned empty answers. The packaged GPT-OSS path now requests a structured final answer via local generation. Desktop Muse keeps its usual chat endpoint. The twelve-core test of the fix used about 14 GiB of RAM with no swap in the test group. Carl acknowledged a direct wait after roughly 18 seconds of startup. A follow-up interruption returned him to waiting. A combined request to recommend a destination and stay put produced a wait action but no recommendation. Ask one thing at a time.

In a separate run the packaged model answered “Which gift does the Warden teach?” correctly with Pour in 51.64 seconds. A stop request interrupted the next generation. CPU response time remains a playability issue, especially for timed encounters.

## Historical notes through v0.15.2

As of 2026-12-27, 15:05 EST. Owner: the Claude session "Broken keyboard key".

### What the owner asked for

A lush, beautiful fantasy planet, walked in first person. Walking and jumping first; more actions come through play. Then, at 23:25: many resources, and one universal mining tool for liquids, gases and solids. Changes should appear without relaunching. On 2026-12-27 the owner asked (by voice, "a car", taken to mean Carl) for Carl to be plugged into the game and play it. Then: "We can make the chat feature a first-class principle." [AGENTS.md](../AGENTS.md) states that principle.

### State

v0.15.0 gives the player and Carl one shared pack. v0.14.0 gives Carl a speaking voice. v0.13.0 adds the soundtrack. v0.12.0 adds the Windward (its gate, planning ledge, boss and way out) and Lift. v0.11.0 adds the Sluice, which needs Set and Pour together. v0.10.0 adds Set, the Husk's reward. v0.9.0 adds the Dry Garden's gate and boss, the Husk. v0.8.0 adds the save file and strips the screen down. v0.7.0 adds Pour and the Cistern, a short room that teaches it. v0.4.0 adds the Warden's fight, rooms 6 and 7 of [DUNGEON-1.md](DUNGEON-1.md), and its gate. v0.3.0 adds chat with Carl. v0.2.0 adds Carl; the README explains how he works. v0.1.0 builds on Unreal Engine 5.9.0 at `~/.local/opt/UE_5.9` and runs. Checked on 2026-12-27:

- An off-screen photo tour (`-Tour=FOLDER`) visited six places. The tool collected a solid, a liquid and a gas, at 120 to 180 fps in light mode.
- Saving `World/planet.json` changed the running game in about 0.16 s.
- Full quality crashed with 2 GB of graphics memory free, because Carl's model held 19 GB. `make run` picks light mode below 8 GB free. Full quality has not been seen working yet, and the 8 GB threshold is an estimate.
- Not tested: walking, jumping and mining with real input, a deposit regrowing, taking water from a lake, and a broken world file.

The 44 GB engine zip is still in `~/Downloads`. It is no longer needed.

The Warden, checked on 2026-12-27 with a stand-in for the player and Carl's real model:

- Together they won twice, in two rounds each, after about 2 minutes. The stand-in never misses a jump, so a person will take longer.
- Alone, with Carl told to stay on the ledge, the stand-in never made the Warden kneel in 134 seconds. Carl kept waiting as asked. In an earlier run he had joined in anyway, and his instructions were corrected.
- The wave washes the player back to the ledge, and the door leads outside.
- The owner and Carl beat the Warden on 2026-12-27, about two and a half minutes after its first wind-up in the log, then found no way out: the ledge can't be climbed. v0.4.2 opens a green door at its foot on victory; `-FightExit` walked out through it.
- The owner reported short kneels: 8 and 2 seconds, because it rose when the first pool refilled. Since v0.4.4 every kneel lasts 20 seconds.
- On v0.6.1 the owner and Carl beat it again and left by the green door. "It was beautiful."

Pour and the Cistern, checked on 2026-12-27 with a stand-in for the player and Carl's real model:

- The stand-in filled the gate's basin, fell into the empty pit and was washed back, asked Carl to keep the bowl full, and crossed. That took 30 seconds; a person will take longer.
- Carl understood the request, poured, and refilled at the spring by himself.
- After the code shared by both dungeons moved to `Dungeon.cpp`, a full Warden fight was won and left in 118 seconds, and it granted Pour.
- In one test the spring ran dry for good, because holding the button on it stopped it refilling. v0.7.1 refills it faster than two people can take. Alone, the stand-in then raised the stones but fell in all five times it crossed, because they sink meanwhile and its hops are small. A person might manage it.
- Not tested: pouring Nectar or Mercuria.
- My choices, for the owner to judge: no boss in this small one, the stones and the leak.
- v0.8.0: skills, the opened gate and both packs came back after a relaunch, a v0.7 save was converted, and a broken save was moved aside. Not tested: the new screen by eye.

The Husk, checked on 2026-12-27 with a stand-in for the player and Carl's real model:

- Together they won in three rounds, 98 and 102 seconds after it woke. The stand-in never misses a jump, so a person will take longer.
- Alone, the stand-in never had more than two roots pinned at once in about two minutes.
- The arm rises beside the Husk in plain view and throws a standing player back to the ledge, and the way out works after a win.
- The owner pictures the gates as "a stonehenge of dungeons", and said "Do it" to standing this gate in the ring and building this fight.
- The owner and Carl won it on 2026-12-27 at 23:47 UTC, after several rounds and more than one throw by the arm. "That was an enjoyable experience."

Set, checked on 2026-12-27:

- With real key and wheel input on a private desktop: Q and one notch down each set one block, holding Q sets only one, typing q in the chat box sets none, and the left button takes blocks back.
- Carl's real model built steps and a bridge when asked in plain words. The stand-in jumped up onto them and then clean over the top; a jump clears two blocks. Blocks came back after a restart.
- A save that already had the Husk won over gets Set.
- Not tested: walls, bridges over a real gap, and what many blocks do to the frame rate.
- A block half mined when the game closes comes back whole.

Movement keys, 2026-12-28 (UTC):

- On v0.11.0 the owner reported bad movement twice. The log shows D held for 10 s while A was tapped again and again, then A and W the same way, and Space held for 16 s, which bounced the player. SDL agreed the keys were down, so the older guard could not see it.
- Not known: whether the keyboard itself fails (its E key is dead) or the releases get lost on the way.
- v0.11.1 limits the harm: one press is one jump, the newest of two opposite keys wins, and a movement key the keyboard reports as up is let go. A `keyboard says up` line in the log means releases got lost; a long hold without one points at the keyboard.
- With xdotool on a private desktop the first two work, and keys that no keyboard sent are left alone. Dropping a key that the keyboard reports as up has not been seen to happen.

The Windward and Lift, checked on 2026-12-28 (UTC) with a stand-in for the player and Carl's real model:

- Carl built the steps to the high basin when asked in plain words. Pouring from the ground does nothing.
- Together they landed the Drift 68 seconds after it woke, with Carl drawing its wind, and rose out by the green door with Lift. The stand-in works fast and starts with 700 Mercuria and 500 crystal, so a person will take longer.
- Alone, the stand-in held one tether of three in about two minutes. It is thrown while it pours.
- Lift: a plain jump rose 261 cm and a lifted one 662. A block carried the player up 720 cm and back down, never more than 2 cm apart. Carl lifted the player when asked.
- Not tested: the R key, side button and gamepad by hand, two people on one floating block, and lifting while the wind blows.
- My choices, for the owner to judge: a high door instead of a shaft, 14 seconds of flight between towers, and a bowl that empties when the Drift leaves.
- A trap found before release: test flags are matched anywhere in the command line without regard to case, so `-Wind` also matched `-windowed` and would have switched off the player's save. The flag is `-WindTest`, and after the relaunch the save loaded whole and was written again.

The soundtrack, checked on 2026-12-28 (UTC). The owner asked by voice for "a redundant soundtrack", taken to mean an ambient one:

- Nobody has judged it by ear yet. Measured: every tune sits between -21 and -25 LUFS, peaks below -8 dBFS, has its notes in tune, and costs under 2% of one core. A recording of the running game's own output came to -24 LUFS.
- Carl's real model turned it down, off and back to normal when asked in plain words, and kept mining. The level was saved.
- It changed tune when the owner walked into the Sluice and out again, and the planet's song came in when a test made the Husk bloom.
- It drops 24 dB while the owner talks: a test copy recorded the dip during a real dictation.
- Not tested: how the change to a boss's tense music feels.
- There are still no sound effects.

The shared pack, checked on 2026-12-28 (UTC). The owner: "I should be able to do anything with the resources that Carl picks up."

- `Planet->Progress.Pack` is the only pack. An older save's `carl_pack` is added to it on load; a test save with 30 and 50 Water came back with 80.
- Asked how much Rose Quartz the player had, Carl's real model answered from the shared pack.
- Carl can also spend it. He builds and pours outside only when asked, but takes shelter by himself in the Windward.
- The Husk was won in 65 seconds and the Drift in 66, both together with Carl. The Husk took 96 before, so sharing may make it easier.
- Not tested: the amounts on screen by eye.

The owner and Carl beat the Drift on 2026-12-28 at 04:40 UTC, on v0.13.

Carl's voice, checked on 2026-12-28 (UTC). The owner asked for "Data from Star Trek to talk to me anytime Carl talks to me":

- A recording of a hidden test copy, music included, was transcribed by the owner's own dictation engine without a wrong word. A 5 second line took 0.23 s to make.
- Carl's real model answered without contractions, and turned his voice off, on and softer when asked in plain words.
- "joe" was chosen by measurement, as the flattest of four public-domain voices. Nobody has judged it by ear yet. The others are `john`, `norman` and `bryce`; change the file name and sum in the `Makefile`.
- Not tested: that he stops when the owner starts talking, and whether his voice reaches the microphone from speakers.
- Before shipping: the voice library loads from the Go module cache, so copy it beside `carl-player`, and check the licence of the `espeak-ng` data it uses (GPL).

v0.11.3, 2026-12-28 (UTC): the runaway walking was IBus.

- On v0.11.2 the owner ran away again. The keyboard's own state, recorded beside the game's log, showed an S the game missed and, 9 seconds later, an S press the game saw while nobody was pressing it. The owner had said early on that keystrokes seemed to queue up.
- Every key went through IBus, the desktop's input method. `make run` now starts the game with `XMODIFIERS=@im=none SDL_IM_MODULE=none`, for the game only.
- Proof on two private desktops, 32 seconds of random W A S D each, both running IBus: with it, 131 phantom key events, and W and A still held at the end; without it, no phantoms and nothing held. Slow frames still delayed or merged 42 of 282 key events in that run.
- Older tests never showed this because their private desktops had no IBus.
- Those two test windows filled the graphics card, and Voxtype crashed while the owner was talking to Carl. Don't run tests with a picture while the owner plays; `-nullrhi` tests are fine.
- Text that needs an input method can't be typed into the chat box now.

v0.11.2, 2026-12-28 (UTC):

- The owner and Carl got stuck at the Sluice's gate: the leak was invisible, the hint read as "pour", and Carl poured four times, timing out each time. Now the leak shows, a block aimed at the basin itself also lands on the square, and Carl is told that the basin is broken. Asked in the owner's words, he set the block and opened the gate in 21 seconds.
- The guard in v0.11.1 fired twice on slow frames, not on lost releases, and let go of every key. It now waits for five frames and lets go of only the stuck key. So a `keyboard says up` line from v0.11.1 proves nothing, and the cause of the long holds is still unknown.
- The owner asked that the window never shrink to one cell. Its minimum is now 1718×696. The tiler (Krohnkite, BTree layout) keeps to that but does not make room, so with five windows open the game covers its neighbour.

The Sluice, checked on 2026-12-28 (UTC) with a stand-in for the player:

- The owner asked for a small dungeon that needs Set, with some Pour in it.
- With Carl's real model the stand-in came through three times, in 31 to 38 seconds. It knows the solution, so a person will take much longer. Asked in plain words, Carl plugged drains, poured, and went on to build the steps.
- With Carl's mind off it came through in 52 seconds, but the test gave it one block for the side wall. A player alone without a spare solid has to unplug a drain, go down to the seam and start the filling again.
- The other dungeons were run again, because all gates share changed code.
- The owner has come through it: the save of 2026-12-28 lists it as beaten.
- Not tested: being washed off when the water is high.

Carl, checked on 2026-12-27:

- Off screen, his model (Muse) chose 11 moves in 2 minutes, at 2.4 to 4 s each, and collected all nine resources.
- Walking, returning to the player, jumping, refused orders and the pause lock file worked. The real double-tap was not pressed; a test copy of its lock file was used.
- When the port is still held from the last game, the game retries every 3 seconds. Tested by holding it for 38 seconds.
- Not tested: getting around obstacles on far terrain.
- He ran 24 minutes on the desktop. He gave up on one deposit he could not reach, after 69 seconds, and moved on.
- Input lag, v0.5.0: the owner felt keystrokes "queuing up". Keys reached the game in 5 to 13 ms, but while his model ran the picture fell from about 400 to 40 frames a second, with stalls near 100 ms. His thoughts now take 1 to 2 seconds instead of 2 to 3, and the world holds still for those that matter. `-InputLog` logs key delay and frame times.
- His routine choices outside still slow the picture for about a second.
- v0.6.1: the owner felt Carl's input clash with theirs. Carl sends no keys, but his freezes, about 11 in two minutes of their fight, ignored the player's input. Now only answering the player freezes the world, and he goes from pool to armour to heart by reflex. A full test fight was won in 121 seconds without one freeze. He also no longer blocks the player's way; that part was not tested by hand.
- He senses the world as data, not pictures. He cannot hand over items yet.

Chat, checked on 2026-12-27:

- Seven messages to the real model got fitting answers and actions in 3 to 4 seconds, including the misheard "rose courts", a question in the middle of a task, and a request he had to decline.
- On a private virtual desktop (`kwin_wayland --virtual`), these worked: sending with Enter and with a click, cancelling with Escape and right click, a simulated dictation that sent itself, a silent dictation, walking afterwards, and the middle-button view switch.
- v0.4.1: Escape frees the mouse and a click or Escape grabs it again. On the same kind of private desktop, pushing the pointer outward 40 times left it inside while playing and while the chat box was open, and let it out while free. Walking stopped while free, and dictation still worked.
- v0.6.0: T talks while the game has focus. With a stand-in recorder, these worked: hold and let go, tap to start and again to send, Escape to cancel, cancelling when another window takes focus, and typing words with a T in them. The real recorder started and cancelled by the same commands.
- The owner's mouse "seemed to drift off" on v0.5.0. It could not be reproduced: a focused game held the pointer in ten tests, and it got out only when another window took focus.
- Runaway movement, v0.8.0: the owner reported moving one way without stopping, needing the opposite key. Proven and fixed: holding the left button on a deposit turned into walking when it ran out. A press that has mined no longer walks. A stuck key was not reproduced in ten tests: W and the left button released during a freeze, in the chat box, while dictated words were typed, with the mouse free, and in another window. As a guard, keys the game thinks are held but SDL says are up are let go; it has never been seen to fire. `LogInputs` in the log records what moves the player, and warns about movement with nothing held.
- Not tested: "mine this one" while pointing, and the notice shown when Carl is asleep.
- The owner talked to Carl by real dictation at 14:32 and said it works well. One phrase was misheard. Carl praised the graphics, although he cannot see them.
- The conversation is not saved between sessions.

Before any push: Unreal wrote an Android file server token into `Config/DefaultEngine.ini`, and it is in the local history. Remove it first.

### How live changes work

The game polls `World/planet.json` and rebuilds only changed sections. C++ changes still need a build and relaunch.

### Next steps recorded in the original handoff

1. The owner tries the Cistern. After that comes a full dungeon that needs Pour, with its own boss. The other rooms of the Drowned Hall are not approved for building yet. The owner wants every addition to have a specific purpose, starting from the bare minimum.
2. Full quality needs Carl's model unloaded, so it cannot run while Carl plays on this graphics card.
3. The owner plays the Windward. Its rooms 2 to 4 in [DUNGEON-3.md](DUNGEON-3.md), and the other rooms of [DUNGEON-2.md](DUNGEON-2.md), are not approved yet.

### Other changes today

- Voxtype dictation uses the 3.5 mm headset mic at 20% gain, bypasses EasyEffects, and no longer waits for modifier keys. The owner's E key is broken, so expect dictated or E-less messages.
- `crown-grid/Unreal` targets engine 5.6 and has never been built. The installed engine is 5.9.

### Approved companion principle and second game draft

In v0.12.1 the owner confirmed [Carl stays with you](CARL.md) as a core design requirement. Bundle the offline companion, remember real shared experiences and carry the pair's progression across games. Each Verdant dungeon reward leads into a safe lesson. The [F-16 flight and battle simulator](F16-CONCEPT.md) is the proposed second game. Its opening flight and Carl's wingman role are draft ideas.

This update records design only. The current build still needs a preloaded model and ends Carl's conversation memory on exit. The pair share one pack since v0.15.0. The first proposed memory test is a return to the Warden's hall.
