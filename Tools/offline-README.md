# Linux offline package handoff

`Tools/offline.py` stages an already cooked Linux build. It does not download models,
run Unreal, touch the live save, or change the desktop's Ollama or Voxtype services.
Test each staged build before using it for offline play.
`make run` remains the editor workflow.

## Cook and stage

1. Run `python3 Tools/offline.py cook-command --output /tmp/verdant-cook` to
   print the UE Shipping BuildCookRun command. Run it from the project
   worktree, with no concurrent UE build. Find the resulting directory containing
   `Verdant.sh` and the game binary in `Verdant/Binaries/Linux`. Pass the
   directory containing the shell script as `--cooked`. Run the staging tool
   from the matching source revision. It copies the source `World/planet.json`
   directly into `Verdant/World/` because Verdant reads it via `ProjectDir`.
   Unreal's extra non-UFS directory setting is relative to `Content/`.
2. Prepare a local Ollama model store with a `name:tag` manifest and all cited
   blobs, including its license blob. Review its redistribution terms. The local
   Muse Glimmer model alone needs over 18 GiB including projector and draft
   layers. Budget for CPU inference and memory separately from disk usage.
3. Prepare a notices directory with `ollama.txt`, `voxtype.txt`,
   `sherpa-onnx.txt`, `onnxruntime.txt`, `piper-voice.txt`,
   `whisper-model.txt`, `model.txt`, `espeak-ng.txt`, and `unreal.txt`.
   These must be the correct upstream notices for the exact files being shipped.
   Review any source distribution obligations, especially the espeak-ng data.
   A notice file alone is not a grant of redistribution rights.
4. Stage with local dependencies. For example, on the development workstation:

   ```sh
   python3 Tools/offline.py stage \
     --cooked /tmp/verdant-cook/Linux \
     --models /path/to/licensed-ollama-models --model name:tag \
     --voice ./Voice \
     --voxtype /usr/lib/voxtype/voxtype-avx2 \
     --whisper $HOME/.local/share/voxtype/models/ggml-small.en.bin \
     --ollama $HOME/.local/bin/ollama \
     --ollama-lib $HOME/.local/lib/ollama \
     --carl ./Binaries/carl-player \
     --sherpa-lib $HOME/go/pkg/mod/github.com/k2-fsa/sherpa-onnx-go-linux@v1.13.8/lib/x86_64-unknown-linux-gnu \
     --notices /path/to/reviewed-notices \
     --output /tmp/verdant-offline
   ```

   Add `--dry-run` to check inputs, blob hashes and free disk without writing a
   package. Add `--max-gib 24` to set an optional budget for stage or check.
   Use a new output directory outside every input, with an existing parent.
   Staging excludes all cooked `Saved/` folders and copies the CPU
   Ollama runner, voice, speech model, Carl, and only the selected model's blobs.
   `python3 Tools/offline.py check --package /tmp/verdant-offline` rechecks
   structure and model blob hashes. It does not prove that the game runs.

## Playtest

Run `/tmp/verdant-offline/play-offline` from a writable package. The launcher
selects separate free loopback ports for the packaged CPU Ollama server and
the game. The packaged Carl must support `VERDANT_MODEL_PORT` and `VERDANT_PORT`.
CPU library and GPU visibility settings stay with the helper processes.
The game opens while the model warms. Carl starts once Ollama confirms the
selected model is resident and the game answers `/state`. The launcher reports
helper failures in the terminal and leaves the player in control. Exit the
game and relaunch to retry. The launcher stops its own helpers on game exit.
Find logs in `Verdant/Saved/Logs/offline-*.log`, progress in
`Verdant/Saved/progress.json`, and memories in `Verdant/Saved/carl-memory.json`.
Use separate package copies for concurrent sessions to keep saves separate.

When a Voxtype state file is present the launcher announces that it uses the
existing desktop command and settings. Ensure that daemon runs locally before
an offline trial. Otherwise it starts the bundled CPU daemon with global
hotkeys off. Without a desktop runtime T falls back to text chat.
Voxtype needs a working ALSA/PulseAudio microphone, a desktop text injection
driver, and `XDG_RUNTIME_DIR`. Python 3.9 or later is required on the target Linux
system. The T key controls recording. Carl's voice uses the bundled Piper model
and Sherpa shared libraries. Use a fresh package profile for first-run tests;
only copy an established save for a separate upgrade test.

Run `python3 Tools/offline_test.py` for synthetic staging and readiness checks.
The integration playtest still needs to verify a disconnected spoken exchange,
voice interruption, startup failure and retry, graphics memory, ordinary
supplies, save and relaunch, and redistribution compliance. Current game code
does not provide a dedicated model readiness indicator or in-game retry control.

## Building a portable Carl on Linux

Check `readelf -d Binaries/carl-player` before staging. Sherpa 1.13.8 can add
an absolute RUNPATH into the build user's Go module cache. For the personal
preview we made a temporary local copy of the Linux module outside the project,
removed its linker rpath flag in `build_linux_amd64.go`, and kept its library
search flag pointing at the original library directory for linking only.
No installed dependency was edited. Copy `Carl/go.mod` and `Carl/go.sum` to
a matching temporary pair, then add a replace directive for
`github.com/k2-fsa/sherpa-onnx-go-linux` pointing to that local copy in the
temporary mod file. From `Carl/` use

```sh
go build -mod=readonly -buildvcs=false -trimpath -modfile /path/to/preview.mod -ldflags='-s -w' -o /path/to/carl-player .
readelf -d /path/to/carl-player
```

Confirm no build-host RUNPATH or RPATH remains. Supply this binary as
`--carl`. Check that the packaged libraries resolve under the launcher's
LD_LIBRARY_PATH before testing on a different machine.
