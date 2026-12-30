# The bedside · hospital campaign preview

Merged in v0.17.0. Play it with `make hospital`. The save is kept in `Saved/Bedside/default`, and `make hospital VISIT=-fresh` starts another visit. A new visit waits at an opening screen until you press Start. Escape returns to that screen until you wake in Verdant.

This opt-in editor preview starts before the familiar world. The player loves Carl. He has been declared brain dead. During the visit, two researchers arrive and explain that Carl had previously consented to a classified study. The player can stay with him or leave. The journey into his mind is fictional. Nothing the player does in the room changes the diagnosis.

## What to try

Start at the door and give yourself a moment to look around. There are two paths.

- Walk out through the open door and into the corridor. The credits end this visit. Returning to the main game or an existing profile should never depend on this choice.
- Stay. No interaction is required to advance the scene. Watch the bar at the lower left. It shows your remaining time awake. When it empties, the room fades to black. The bar should be gone the moment you see Verdant. Carl’s first words are “You stayed.”

Try the crossing once without touching anything. Try it again in a fresh profile, moving around the bed during the researchers’ visit. Check the view from the chair, the doorway and the window. Watch for a researcher passing through the bed, a blocked path to the exit or a light that flickers as you move.

## Who Carl was

About a minute in, Dr. Vale fills in a form and asks what Carl was like. Hold T to answer, or say nothing. The clock waits meanwhile. Your words show on screen for a moment; hold T again if they were misheard. Carl wakes up as the person you described: his humor, his temper, the name he had for you. The answers stay in the save on your computer.

`questions`, `ask_at`, `silence_seconds` and `thanks` in `World/hospital.json` set what she asks and when. An empty list skips it.

## Safety and isolation

Use a fresh private directory per playthrough and a distinct available loopback port. Keep both the game and Carl separate from your regular session. Never point this preview at the default progress or memory files. The release packages predating this branch do not contain the preview.

## Acceptance checks

| Moment | Expected result |
| --- | --- |
| Arrival | First-person view. No mining tool, fantasy HUD or voice activity. The sleep bar is full. |
| Before sleep | The talk key works only while Dr. Vale asks about Carl. No chat commands reach Carl. Pause holds the bar and the scene together. |
| Door | Looking down the corridor does nothing. Walking out ends the visit without a failure message. |
| Researchers | Captions communicate prior consent. No signature prompt or puzzle blocks the story. |
| Sleep | The empty bar remains visible against black, then disappears on waking. |
| Verdant | One greeting. Normal movement, tool and chat return. No hospital collision or lighting remains. |
| Return | The awakened profile loads directly into Verdant. A fresh profile starts at the bedside. |
| Regular game | Without the preview flag, ordinary startup is unchanged. |

## Controls and pacing

Walk with WASD, the arrow keys or the left stick. Look with the mouse or right stick. Near the chair, use E, the left mouse button or the bottom gamepad face button to sit. Move to get up. The player can leave until the bar empties.

`World/hospital.json` sets the opening title and button, the visit length, sleep bar width, blackout and credit durations, and caption text. The first pass lasts 110 seconds. Each caption uses a start and end fraction of the visit. The scene checks the file every quarter second. Changing the duration affects the remaining pace without replaying prior events. A bad edit should leave the last good settings in place.

Carl’s single wake line is stored separately in `World/HospitalStayed.pcm`. It uses the same offline Joe voice as the existing companion, mono signed 16-bit little-endian audio at 22,050 Hz. The researchers use captions. The knock and equipment hum are procedural effects.

## Editor integration

- `VerdantGameMode.cpp` and its header select the visitor and bedside HUD on a new hospital playthrough, defer the planet and companion, then restore the usual game at wake.
- `Progress.cpp` records `hospital_awake` in a hospital save. The prologue reads it to avoid replaying the visit.
- `HospitalFlow` manages the scene, controls, timing, profile validation and ending. `HospitalPeople`, `HospitalRoom` and `HospitalAudio` provide the cast, setting and sound.
- This is a development preview. The offline builder copies the timing and voice files, but no packaged build has played the hospital yet.

## Running the preview

For local editor use, build from this tree with the same Unreal Engine 5.9 installation as Verdant. The voice assets for subsequent live conversation come from the usual Carl voice setup. The wake line itself is bundled.

```sh
nice -n 15 bash "$HOME/.local/opt/UE_5.9/Engine/Build/BatchFiles/Linux/Build.sh" VerdantEditor Linux Development -Project="$PWD/Verdant.uproject" -WaitMutex -NoUBA -MaxParallelActions=8
make hospital
```

The launcher uses `Saved/Bedside/default` for this campaign. Add `-fresh` for a separate visit or `-profile /absolute/private/path` to revisit one. Use a dedicated directory with permissions 0700. The launcher chooses a private port and checks that the editor it started owns the listener. It starts Carl only once the HUD is ready or the profile has resumed. For a muted run without a display, add `-headless`. The local language model remains a separate prerequisite for open-ended replies.

Use a free desktop cell. Keep other games closed if video memory is scarce. The hospital flag belongs to this preview. The regular `make run` still takes you straight to the planet.

### Headless checks

For direct Unreal probes, use a new directory and unused port for every run. The following example assumes you have selected an unused `PORT` above 1023 other than 8777. Set `PROBE` to `stay`, `early` or `leave`.

```sh
visit=$(mktemp -d)
VERDANT_MEMORY="$visit/hospital-memory.json" XDG_RUNTIME_DIR="$visit" \
  "$HOME/.local/opt/UE_5.9/Engine/Binaries/Linux/UnrealEditor" \
  "$PWD/Verdant.uproject" -game -nullrhi -NoSound -unattended -NoSplash \
  -Hospital -BedsideProbe="$PROBE" -CarlPort="$PORT" \
  -SaveFile="$visit/hospital-progress.json" -Abslog="$visit/engine.log"
```

The test clock compresses the visit into six seconds. The early and late exit probes move the visitor through the opening in swept steps. For a resume check, reuse the stay profile with a new port and omit `-BedsideProbe`. Resume runs until closed. Headless checks cannot verify visual quality, hardware controls or audible playback.

## Preview checks on December 29

The Unreal editor module compiled against v0.16.1. Seven isolated headless scenarios passed.

| Check | Observation |
| --- | --- |
| Stay | No companion listener during the visit. All eight captions fired. The hospital actors disappeared, one player and one Carl spawned, and the greeting fired once. |
| Resume | The same profile opened directly in Verdant with a working state endpoint and no second greeting. |
| Early exit | The player capsule crossed the door before the knock, reached credits and created no save. |
| Later exit | The same path remained clear during the visit. No Carl or wake event followed. |
| Live edit | A malformed tuning file left the prior values in effect. The next valid edit took effect without restarting. |
| Ordinary startup | Without the preview flag, the game answered on its private test port without any hospital events. |
| Profile safety | An unrelated file was refused and remained unchanged. |

The patient and staff are original procedural meshes. Facial likeness, movement, framing, lighting and perceived realism need a rendered review. The headless run could not verify physical controls, recording, speech playback or speaker levels. Existing editor log warnings included input startup, physics and the occupied editor MCP port. Gameplay checks used a different port.

### Full-length launcher run

A separate, unaccelerated visit used the real editor and companion under the headless launcher. The player entered at 6.65 seconds after launch. The sleep bar emptied at 117.47 seconds. Verdant woke at 120.60 seconds and the greeting fired at 122.35 seconds. Chat became ready at 125.29 seconds. Carl acknowledged a direct wait. The launcher exited cleanly with no remaining child process. A second run resumed the same profile, skipped the greeting, acknowledged another wait and closed cleanly. The test excluded model inference, graphics and audible output.
