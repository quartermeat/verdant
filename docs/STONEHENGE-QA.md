# Stonehenge QA: acceptance and regression scenarios

Baseline: v0.15.2 (`57cba25`), reviewed by reading source and docs on 2026-12-28. Nothing was built, launched or played for this review. Everything under "Source risks" was read in the code and not run. Everything under "Scenarios" is a test to run, not a result.

This checklist covers the Stonehenge campaign, Bell Yard, restoration and offline Carl. The baseline had five gates. See [the current handoff](HANDOFF.md) for changes and test results since that review.

## Ground rules for every run

- **Never touch the owner's save.** Give each run its own `-SaveFile=PATH`. `FProgress::Load` (`Progress.cpp:46-50`) skips the real save only when `-SaveFile=` is present or the command line contains one of a fixed list of test flags (matched anywhere, ignoring case). Any new test flag must be added to that list in the same change (see R1).
- **One UE build or playtest at a time** (integration worker). No picture tests while the owner plays; use `-nullrhi -CarlPort=8778` beside a live game (`HANDOFF.md`, v0.11.3).
- **Back up first:** copy `Saved/progress.json` before any run that is not on a `-SaveFile=` copy.
- **Pass means observed.** Record the log line, `GET /state` field or save-file content that proves each step. "The stand-in never misses a jump", so a stand-in pass is not a human pass. Mark which kind of run each result is.
- **Voice-first.** Every step the player does must also work by speaking to Carl or by the mouse-only/gamepad bindings in the README table. No step may require typing (`AGENTS.md`).

## Save fixtures

Build these as hand-edited copies of `progress.json` (schema in `Progress.cpp:88-107`). Each must load with `bNew = false`.

| Fixture | Contents | Purpose |
|---|---|---|
| F0 clean | no file | New player. `bNew = true`, hints show for 45 s (`VerdantHUD.cpp:242`). |
| F1 owner-like | skills `pour set lift`; beaten `husk drift sluice`; open_gates for the five gates; pack with all nine resources; some placed blocks; music 2, voice 2 | The real upgrade route. Copy the owner's actual file when allowed. |
| F2 legacy | v0.7-era: `"pour": true`, no `skills`; separate `carl_pack` | Migration (`Progress.cpp:70, 85`). |
| F3 partial | only `pour`; Cistern gate open; nothing else | Mid-campaign player; a gate open does not mean the room was finished. |
| F4 poor | F1 skills, empty pack, 600 blocks | Dead-end and cap behaviour. |
| F5 hostile | valid JSON, wrong types or values: `"music": 99`, `"blocks": [["Rose Quartz",1,2]]`, unknown block kind, negative or huge pack amounts, unknown extra keys | Load robustness. |
| F6 corrupt | truncated JSON; `[]`; empty file | Aside-and-restart (`Progress.cpp:54-61`). |

## Source risks (read in code, not yet run)

Each has a check. Severity is the author's judgement.

**R1 (High). Test flags can overwrite the owner's save.** The skip list is hard-coded (`Progress.cpp:48`). A Bell Yard or Stonehenge test flag (e.g. `-BellTest`, `-RingTest`) that is not added there makes a test load and write `Saved/progress.json`. The handoff already records a near miss: `-Wind` also matched `-windowed`. *Check:* for every new `-Xxx` flag, launch with it and a nonexistent `-SaveFile`-less path, then confirm `Saved/progress.json` mtime and hash are unchanged after quit. Review that no flag is a substring of a real-play flag (`-WatchCarl`, `-windowed`).

**R2 (High). The Warden and Cistern leave no completion record.** `WardenHall.cpp:334` only adds `pour`. The Cistern only opens its gate (`Dungeon.cpp:151`). `Beaten` records `husk`, `sluice`, `drift` only (`Garden.cpp:332`, `Sluice.cpp:260`, `Windward.cpp:354`), and nothing reads `Beaten` to restore a boss state: bosses are replayable after relaunch. The roadmap already says not to require a new Warden flag. *Check:* F1 and F3 must both be able to reach the center restoration through demonstrated skill use alone (see S5.1). Any unlock rule that reads a new flag must have a fallback for F1.

**R3 (High). "Arch stays up after Lift expires" conflicts with how Lift works.** A raised block always sinks after `HangSeconds` (6 s) unless someone is below it (`Blocks.cpp:103-115`), and `Raised` is not saved (`Remember`, `Blocks.cpp:62-66`, saves kind and cell only). So a quit with a block raised returns it to its grid cell. The roadmap's Bell Yard beam and Stonehenge lintel need either a held or latched state, or fixtures that catch the stone. *Check:* S2.4, S4.4, S6.2.

**R4 (Medium). Player blocks near gates and inside rooms.** `SetIn` refuses blocks within 400 cm of any gate unless a room's `AllowsBlock` approves (`Blocks.cpp:176-177`), refuses blocks inside a room unless marked (`Blocks.cpp:172-173`), and `ClearIn` returns a room's blocks to the pack on entry (`Sluice.cpp:221`, `Windward.cpp:269`). A sixth gate or a center that is not in `AllGates()` gets none of this, and new geometry placed over saved blocks is not checked on load: `Restore` just shows them (`Blocks.cpp:37-41`). *Check:* S3.1, S3.2.

**R5 (Medium). Fixed deposit table.** Deposits are one array with hard-coded index ranges and `DungeonDeposits = 30` (`PlanetWorld.h:68`); the last named range starts at `WindBowls = 24`. Free slots were not counted. A sixth gate's basin and the center's channel need new indices and a larger count, or they read past the array. *Check:* a build with the Bell Yard must start with no assert or access violation in the log and every existing basin must still fill (S1.2).

**R6 (Medium). Carl cannot answer "Where have we been?" today.** `GET /state` exposes `can_pour`, `can_set`, `can_lift`, pack, music, voice and `blocks_standing` (`Companion.cpp:455-460`). It does not expose open gates, `Beaten` or `Learned`. A Carl who answers from state would have to guess. *Check:* S3.4 requires these in `/state` before the question is tested.

**R7 (Medium). Save writer drops unknown keys and has no version.** `Save` writes a fixed key set (`Progress.cpp:92-107`). A save with new Stonehenge keys opened by an older build, or any key not in the list, is silently lost on the next write. `music` and `voice` are read unclamped (`Progress.cpp:72-73`; the `/state` output clamps, other code may not). *Check:* S6.4, S6.5 with F5.

**R8 (Low). One unguarded loop in the Windward.** `Windward.cpp:356-357` iterates `{Player, Carl}` and dereferences `Who` without a null check; the sibling loops at `:299` and `:427` check. Carl is always spawned by the game mode (`VerdantGameMode.cpp:34`), so this needs a missing Carl to matter. It would matter if an offline build starts the game with Carl unavailable and the companion actor is made optional. *Check:* S7.3 (Carl absent).

**R9 (Low). Cost of many blocks is unmeasured.** The cap is 600 (`Blocks.h:24`); each block is a box plus a mesh component, and every raised block runs a character iterator each tick (`Blocks.cpp:106`). The handoff lists frame cost of many blocks as untested. *Check:* S7.1 with F4.

**R10 (Doc). Stale text.** `README.md` says Carl has "his own pack" (Carl section); it has been shared since v0.15.0. `HANDOFF.md` still says "Before any push" to remove an Android token; `Config/DefaultEngine.ini` no longer has the token line but still has the section header, and the handoff says it is in local history. *Check:* before any push, search history for the token (not done here).

## Scenarios

Each scenario lists setup, steps, pass criteria and what to record. IDs are stable so results can cite them.

### S1. Baseline regression (run before and after every Stonehenge change)

| ID | Setup | Steps | Pass |
|---|---|---|---|
| S1.1 | F1, copy of real profile | Start, walk, mine one solid, one liquid, one gas. Quit with Escape/window close. Relaunch. | Pack, skills, gates, blocks, music and voice match before quit (compare `progress.json` and `/state`). No `.broken-` file. |
| S1.2 | F1 | Visit each of the five gates. Fill each basin (or confirm it is already open). Enter, leave. | Each gate opens and exits to the same outside place as before. Basin fill levels and gate-open announcements unchanged. No log errors about deposit indices (R5). |
| S1.3 | F0 | Win the Warden with Carl (`-FightTest` is a stand-in; also do once by hand). | Pour granted exactly once; second win gives no duplicate grant. Green door works. Wave washes player back to ledge. |
| S1.4 | F1 | Sluice by hand: set block on marked square, fill basin, plug three drains, plug side hole, raft, door. | Beaten `sluice` recorded. Blocks left inside return to pack on re-entry. Washout at high water: see S4.2. |
| S1.5 | F2 | Load legacy save. | Skills include `pour`; `carl_pack` amounts added to `pack` (30 + 50 Water gives 80). After next save `carl_pack` is gone. No double count on second relaunch. |
| S1.6 | F6 (each variant) | Launch. | File moved to `.broken-<time>`, new game starts, error logged, original bytes preserved in the aside file. |
| S1.7 | any | Edit `World/planet.json` while running: valid change, then a syntax error. | Valid change applies in about a second; broken file is ignored and the world stays. |
| S1.8 | any | Open the chat: Enter, click send, Escape cancel, right click cancel; hold T and speak. | Same as `HANDOFF.md` chat checks. Escape frees the mouse; click recaptures it. |
| S1.9 | owner's keyboard | Run with `XMODIFIERS=@im=none SDL_IM_MODULE=none` as `make run` does; hold W, A, S, D in turns for a minute. | No phantom keys; `Held:` log lines match real presses. (IBus caused runaway walking; re-check any launcher change.) |
| S1.10 | F1 | Two launch modes: `make run` normal, and the lighter-graphics path below 8 GB free. | Both start; the chosen mode is logged. Full quality is not expected to work while Carl's model is loaded. |

### S2. Bell Yard (milestone 2)

Runs on F1 and F3. Entrance must be reachable on both.

| ID | Steps | Pass |
|---|---|---|
| S2.1 First lift | Stand near the marked stone. Raise it until it nudges the bell. | Bell sound is faint and plays once per nudge. Stone settles gently. A renewable gas source is within reach, so a player with an empty pack cannot be stranded (also run on F4). |
| S2.2 Ride | Stand on the block. Say "Carl, lift me." Step off at the low landing. Then fall off on purpose from the top. | Rider rises with the block and returns. A fall leaves the player on their feet with no damage, no pack loss and no permanent cost. |
| S2.3 Swap | Ask Carl to stand on the block. Say "lift him", then "wait", "come back", "let's switch". | Carl mounts, is lifted, dismounts and returns. Each phrase works by voice and with common mishearings. Recorded in `Saved/Logs/carl.log`. |
| S2.4 Beam and arch | Raise a beam, Set a support, Pour to lock the first miniature arch. Repeat with roles swapped. | Either partner can take either role. After Lift expires (6 s) the arch is still up (R3). Quit and relaunch: still up, no duplicate pieces. |
| S2.5 Failures | Do each: two riders on one block; gas runs out mid-lift; bad aim at nothing; interrupt Carl with a new order; leave and re-enter during a lift; ask Carl to stop. | No trapped character, no block inside a character, no block left raised after re-entry. Hints say what is wrong ("No gas to lift with. Mine Aether or Mistral first." at `Wanderer.cpp:255`). Carl stops when told. |
| S2.6 Discoverability | Give a person who has not seen it five minutes with no help. | Finds the lesson, finishes in about 5 to 10 minutes, can leave and repeat. Carl can describe the result from `/state`. |
| S2.7 Timing | Time a voice command ("lift me") from end of speech to the lift starting, on the real model with the game running. | Record latency. If it is long against the 6 s hang, the lesson needs latched fixtures. Never require a precise word inside a narrow timer. |

### S3. The circle and its rules (milestone 3)

| ID | Steps | Pass |
|---|---|---|
| S3.1 Existing creations | On F1 and F4, place blocks at every position within 1000 cm of where the sixth gate and center go, then load the new build. | No block is buried, destroyed or left inside new geometry unnoticed. Either the new geometry avoids them or blocks are returned to the pack with a message. Count before and after. |
| S3.2 Gate rules | In the new areas: Set near the sixth gate and at the center. | Block refusal and growth clearance match the other gates (400 cm and 750 cm; `Blocks.cpp:177`, `PlanetWorld.cpp:63`) or the difference is deliberate and documented. The new gate is in `AllGates()`. |
| S3.3 Existing gate positions | Compare each of the five gate positions before and after. | Unchanged unless the change says why. |
| S3.4 Carl's history | Ask "Where have we been?", "What can we try next?", "Why won't this open?" on F0, F1, F3. | Answers match state: skills owned, gates open, encounters completed, lessons practiced, listed separately (R6). F1 does not claim a Warden win it cannot know, and F3 does not claim the Cistern was completed. No invented history. Never says "I can see". |
| S3.5 Progress cues | Walk to the center on F0 and F1. | A new player can find a useful destination without a permanent marker. A returning pair can start restoration without replaying bosses. Screen stays quiet (`AGENTS.md`). |
| S3.6 Visual language | Compare screenshots at fixed camera positions before and after, for each gate pair. | Pairs read by silhouette and motion as well as colour (check in greyscale). |

### S4. Rooms (milestone 4)

For every new room: ordinary entry supplies (not the stand-in's 700 Mercuria and 500 crystal), one mistaken plan, one missed jump, a request for Carl to stop, quit and relaunch inside, and a re-entry.

| ID | Steps | Pass |
|---|---|---|
| S4.1 Dead ends | Enter with F4 (empty pack, skills only). | A renewable supply and a safe regroup point exist. No state needs the owner to delete the save. |
| S4.2 Sluice at high water | Stand in the pit while it fills. | Behaviour matches the doc or is fixed. This is listed as untested in `HANDOFF.md`. |
| S4.3 Retries | Fail on purpose three times. | Each retry resets cleanly in seconds and the hint changes or points to the cause. |
| S4.4 Boss replays | Re-enter each boss after beating it, from F1. | Replay works (bosses reset on relaunch today). Rewards (Pour, Set, Lift) are not granted twice and nothing breaks if the skill is already owned. |
| S4.5 Length | Human run, no commands looked up. | Main dungeon in 30 to 60 minutes; practice gates short. Note any step that needed outside help. |
| S4.6 Mixed liquids | Dry Garden: pour Mercuria and Nectar into the wrong basins. | The basin takes only what it wants; the hint explains. No lost liquid beyond what the doc says. |

### S5. Ending (milestone 5)

| ID | Steps | Pass |
|---|---|---|
| S5.1 Unlock paths | Reach the center from F0 (fresh playthrough), F1 and F3. | F1 starts restoration without replaying any boss (R2). F3 gets the short demonstration, not a lockout. |
| S5.2 Each arch | Complete the water, garden and wind arches. | Each is saved once. Reward, announcement and Carl line fire once. Pieces are in a consistent state in the save. |
| S5.3 Quit points | Quit before placement, while a beam is raised, right after each arch, and during the final reveal. Relaunch each time. | Unfinished pieces return to safe positions (R3). No duplicates, no stuck companion, no repeat reward. |
| S5.4 Role swap | Do each arch with the roles reversed. | Both orders work. |
| S5.5 Failure cost | Fail mid-arch. | Recovery costs seconds, not a resource dead end. |
| S5.6 After credits | Relaunch after finishing. | The repaired ring shows. Every gate is still available. Carl recalls one thing the pair actually did (see S6.2). |
| S5.7 Accessibility | Run the ending with sound off (music 0, voice 0). Skip, then revisit the reveal. Ask Carl what happened. | The ending reads without sound. Skip and revisit work. Carl answers by writing. |

### S6. Persistence and memory (milestones 5 and 6)

| ID | Steps | Pass |
|---|---|---|
| S6.1 Round trip | Play, quit, relaunch, diff `progress.json`. | Loads and rewrites with identical content when nothing changed (`Written` compare, `Progress.cpp:110`). |
| S6.2 Real memory | Drain a Warden pool by hand, with Carl draining another. Quit and relaunch. Ask Carl who drained which pool. | Answer matches the log. Ask a question about something that did not happen: Carl says he does not remember. |
| S6.3 Correct and forget | Correct a memory by voice; forget another. Relaunch. | Correction survives; forgotten memory is gone. |
| S6.4 Hostile save | Load F5. | No crash. Values are clamped or ignored, a bad block is skipped, a warning is logged. |
| S6.5 Forward and back | Save with new keys, open in v0.15.2, save, open in the new build. | Either the keys survive, or the loss is accepted and documented (R7). Keep a backup before any downgrade. |
| S6.6 Export and restore | Export the pair's history, restore it onto a clean profile. | Relationship and memories carry over; pack, blocks and gates do not. |
| S6.7 Block cap | Place blocks up to 600 on F4, then try one more; mine one and set one. | Refusal message at the cap; saved count never exceeds 600; no silent loss on load of a save with more than 600 (`Restore` drops the extras without a message; `Blocks.cpp:40`). |

### S7. Offline Carl, performance, release (milestones 6 and 7)

| ID | Steps | Pass |
|---|---|---|
| S7.1 Frame budget | Measure the quiet ring, the busiest fight and the finished ring, each with Carl thinking and speaking; also F4 with 600 blocks. | Report 95th-percentile frame time, worst stall, free GPU memory and Carl latency. Proposed target: 95% of frames under 33 ms, no GPU allocation failure in an hour, no lost stop command. |
| S7.2 Two GPUs | On a machine with two cards, compare the launcher's free-memory reading with the card the engine renders on. | Launcher picks the right preset. It currently reads the first GPU. |
| S7.3 Carl missing | Start with Carl's mind absent, then with the companion actor absent. | Game remains playable and says Carl is asleep. No crash in any room (R8). |
| S7.4 Clean install | On a machine or account with no Unreal Editor, no manual server, no account and no network. | One start command. Walk during startup. A readiness cue distinguishes warming up from unavailable, with a retry and a safe exit. |
| S7.5 Offline exchange | Disconnected: speak to Carl, solve a room, quit, relaunch, hear an accurate memory, correct it, verify it survived. | Passes, or the build is labelled a campaign preview (roadmap exit rule). |
| S7.6 Failure drills | Real dictation; cancel; interrupt Carl mid-speech; mouse escape and recapture; controller; muted audio; hot-reload failure; corrupt save; model startup failure. | Each degrades to a clear message and a working game. |
| S7.7 Licences | List the model, speech recogniser, voice data (the eSpeak NG data used by the voice library is GPL, per `HANDOFF.md`), and Go modules. | Each has a redistribution right recorded before they are bundled. |
| S7.8 Full route | Fresh start to the final reveal over several sittings, then the upgraded-save route. | Both finish. Recording of the final restoration exists. |

## What this review did not do

- Nothing was built or launched. All risks are from reading code and are unconfirmed at runtime.
- Not read in depth: `Companion.cpp` move handling, `Carl/main.go`, `Garden.cpp`, `Cistern.cpp`, `Music.cpp`, the dungeon design docs.
