#!/usr/bin/env python3
"""Build and inspect a relocatable Linux Verdant offline package.

No downloads, service changes, or Unreal cooking happen in this tool.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
GIB = 1024**3
NOTICES = ("ollama", "voxtype", "sherpa-onnx", "onnxruntime", "piper-voice", "whisper-model", "model", "espeak-ng", "unreal")


def need(condition, message):
    if not condition:
        raise ValueError(message)


def regular(path, label):
    path = Path(path)
    need(path.is_file() and not path.is_symlink(), f"{label} missing or a symlink: {path}")
    return path


def executable(path):
    path = regular(path, "executable")
    need(os.access(path, os.X_OK) and path.stat().st_size, f"not executable or empty: {path}")
    return path


def validate_voice(folder):
    models = list(folder.glob("*.onnx"))
    need(len(models) == 1, "expected one Piper ONNX model")
    for p in (models[0], folder / "tokens.txt", folder / "espeak-ng-data/phondata"):
        need(regular(p, "voice dependency").stat().st_size, f"empty voice dependency: {p}")


def validate_notices(folder):
    for name in NOTICES:
        path = regular(folder / (name + ".txt"), f"{name} redistribution notice")
        need(path.read_text().strip(), f"empty notice: {path}")


def validate_dependencies(whisper, sherpa, runner):
    executable(runner / "llama-server")
    for dependency in (whisper, sherpa / "libsherpa-onnx-c-api.so", sherpa / "libonnxruntime.so"):
        need(regular(dependency, "package file").stat().st_size, f"empty dependency: {dependency}")
    need(any(p.is_file() and p.stat().st_size for p in runner.glob("libggml-cpu*.so*")),
         "Ollama CPU backend missing")


def game_binary(game):
    folder = game / "Binaries/Linux"
    shipping = folder / "Verdant-Linux-Shipping"
    return executable(shipping if shipping.exists() else folder / "Verdant")


def check_size(total, max_gib):
    if max_gib is not None:
        need(0 < max_gib and total <= max_gib * GIB, f"package exceeds requested {max_gib} GiB limit")


def files_under(folder):
    folder = Path(folder)
    need(folder.is_dir() and not folder.is_symlink(), f"directory missing or a symlink: {folder}")
    for path in folder.rglob("*"):
        need(not path.is_symlink(), f"symlink cannot be staged: {path}")
        if path.is_file():
            yield path


def size_of(folder):
    return sum(p.stat().st_size for p in files_under(folder))


def model_parts(store, name):
    need(re.fullmatch(r"[\w-][\w.-]*:[\w-][\w.-]*", name), "model must be name:tag")
    model, tag = name.split(":", 1)
    need(bool(model and tag), "model must be name:tag")
    manifest = regular(store / "manifests/registry.ollama.ai/library" / model / tag, "Ollama manifest")
    data = json.loads(manifest.read_text())
    layers = data.get("layers", [])
    need(any(x.get("mediaType") == "application/vnd.ollama.image.model" for x in layers), "manifest has no model layer")
    need(any(x.get("mediaType") == "application/vnd.ollama.image.license" for x in layers), "model has no embedded redistribution license; review rights before staging")
    parts = [manifest]
    for layer in [data.get("config", {})] + layers:
        digest = layer.get("digest", "")
        need(re.fullmatch(r"sha256:[0-9a-f]{64}", digest), "invalid manifest digest")
        blob = regular(store / "blobs" / digest.replace(":", "-"), "model blob")
        need(0 < blob.stat().st_size == layer.get("size"), f"size mismatch: {blob}")
        parts.append(blob)
    return list(dict.fromkeys(parts))


def check_hashes(parts):
    for blob in parts[1:]:
        hash_value = hashlib.sha256()
        with blob.open("rb") as source:
            for chunk in iter(lambda: source.read(1024 * 1024), b""):
                hash_value.update(chunk)
        need(hash_value.hexdigest() == blob.name.removeprefix("sha256-"), f"model blob checksum failed: {blob}")


def copy_file(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def stage(args):
    cooked = Path(args.cooked).resolve()
    store = Path(args.models).resolve()
    voice = Path(args.voice).resolve()
    speech = executable(args.voxtype)
    whisper = regular(args.whisper, "Whisper model")
    ollama = executable(args.ollama)
    carl = executable(args.carl)
    lib = Path(args.sherpa_lib).resolve()
    ollama_lib = Path(args.ollama_lib).resolve()
    notices = Path(args.notices).resolve()
    validate_dependencies(whisper, lib, ollama_lib)
    validate_notices(notices)
    executable(cooked / "Verdant.sh")
    game_binary(cooked / "Verdant")
    world = regular(ROOT / "World/planet.json", "source world")
    need(json.loads(world.read_text()).get("resources"), "source world has no resources")
    validate_voice(voice)
    parts = model_parts(store, args.model)
    cpu_files = [p for p in ollama_lib.iterdir() if p.is_file() and (p.name.endswith(".so") or ".so." in p.name or p.name.endswith("_LICENSE") or p.name.endswith("_NOTICE") or p.name == "llama-server")]
    for p in cpu_files:
        need(p.resolve().is_relative_to(ollama_lib), f"external runner library link: {p}")
    for p in parts:
        need(p.resolve().is_relative_to(store), f"external model path: {p}")
    output = Path(args.output)
    need(not output.is_symlink(), "output is a symlink")
    dest = output.resolve()
    need(not dest.exists(), f"output already exists: {dest}")
    for src in (cooked, voice, lib, notices, store, ollama_lib, world.parent, Path(__file__).parent, speech, whisper, ollama, carl):
        src = src.resolve()
        need(not (src.is_relative_to(dest) or dest.is_relative_to(src)), f"output overlaps input: {src}")
    need(dest.parent.is_dir(), f"create output parent first: {dest.parent}")
    total = sum(size_of(p) for p in [voice, lib, notices]) + sum(p.stat().st_size for p in [speech, whisper, ollama, carl, world, Path(__file__)] + parts)
    total += sum(p.stat().st_size for p in files_under(cooked) if "Saved" not in p.relative_to(cooked).parts)
    total += sum(p.stat().st_size for p in cpu_files)
    check_size(total, args.max_gib)
    need(shutil.disk_usage(dest.parent).free >= total, f"insufficient free disk for {total} bytes")
    print(f"Stage estimate: {total / 1024**3:.2f} GiB; model {args.model}")
    if args.dry_run:
        check_hashes(parts)
        return
    # Claim exclusively before cleanup can run, including when another stage wins the race.
    dest.mkdir(mode=0o700)
    try:
        # A cook may have been run beside a player profile. Never package saves.
        shutil.copytree(cooked, dest, symlinks=False, dirs_exist_ok=True,
                        ignore=lambda _folder, names: {"Saved"} & set(names))
        game = dest / "Verdant"
        copy_file(world, game / "World/planet.json")
        for name in ("bosses.json", "hospital.json", "HospitalStayed.pcm"):
            copy_file(regular(ROOT / "World" / name, name), game / "World" / name)
        shutil.copytree(voice, game / "Voice")
        for p in files_under(lib):
            copy_file(p, game / "Offline/lib" / p.relative_to(lib))
        for p in cpu_files:
            copy_file(p, game / "Offline/lib/ollama" / p.name)
        shutil.copytree(notices, game / "Offline/notices")
        copy_file(carl, game / "Binaries/carl-player")
        copy_file(ollama, game / "Offline/bin/ollama")
        copy_file(speech, game / "Offline/bin/voxtype")
        copy_file(whisper, game / "Offline/speech/ggml-small.en.bin")
        for p in parts:
            copy_file(p, game / "Offline/models" / p.relative_to(store))
        copy_file(Path(__file__), game / "Offline/offline.py")
        (game / "Offline/offline.json").write_text(json.dumps({"model": args.model, "speech_model": "small.en"}, indent=2) + "\n")
        launcher = dest / "play-offline"
        launcher.write_text('#!/bin/sh\nset -eu\ncd "$(dirname "$0")"\nexec python3 Verdant/Offline/offline.py run --package "$PWD" -- "$@"\n')
        launcher.chmod(0o755)
        check_package(dest, max_gib=args.max_gib)
    except BaseException:
        # Never remove a pre-existing destination; this directory was created above.
        if dest.is_dir():
            shutil.rmtree(dest)
        raise


def check_package(package, deep=True, max_gib=None):
    package = Path(package).resolve()
    game = package / "Verdant"
    offline = game / "Offline"
    game_binary(game)
    for p in (package / "play-offline", package / "Verdant.sh", game / "Binaries/carl-player",
              offline / "bin/ollama", offline / "bin/voxtype"):
        executable(p)
    validate_dependencies(offline / "speech/ggml-small.en.bin", offline / "lib", offline / "lib/ollama")
    validate_notices(offline / "notices")
    validate_voice(game / "Voice")
    need(json.loads((game / "World/planet.json").read_text()).get("resources"), "world has no resources")
    meta = json.loads((offline / "offline.json").read_text())
    parts = model_parts(offline / "models", meta["model"])
    if deep:
        check_size(size_of(package), max_gib)
        check_hashes(parts)
    print(f"Checked package with {len(parts)-1} model blobs: {package}", flush=True)
    return meta


def cook_command(args):
    uat = Path(args.ue_root) / "Engine/Build/BatchFiles/RunUAT.sh"
    regular(uat, "RunUAT.sh")
    command = [str(uat), "BuildCookRun", f"-project={ROOT / 'Verdant.uproject'}", "-noP4", "-platform=Linux", "-clientconfig=Shipping", "-build", "-cook", "-stage", "-package", "-pak", "-archive", f"-archivedirectory={Path(args.output).resolve()}"]
    print(shlex.join(command))
    print("Run this only in the integration worktree after coordinating the UE build.")


def session_ports():
    # Hold both until the OS has picked distinct ports. Never attach to a desktop server.
    with socket.socket() as model, socket.socket() as game:
        for sock in (model, game):
            sock.bind(("127.0.0.1", 0))
        ports = (model.getsockname()[1], game.getsockname()[1])
        need(all(1 <= port <= 65535 for port in ports), "invalid local port")
        return ports


def environments(game, model_port, game_port):
    host = os.environ.copy()
    host.update(XMODIFIERS="@im=none", SDL_IM_MODULE="none", SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR="0")
    lib = game / "Offline/lib"
    model = dict(host, OLLAMA_HOST=f"127.0.0.1:{model_port}", OLLAMA_MODELS=str(game / "Offline/models"),
                 OLLAMA_NO_CLOUD="1", OLLAMA_LLM_LIBRARY="cpu", CUDA_VISIBLE_DEVICES="-1",
                 ROCR_VISIBLE_DEVICES="-1", GGML_VK_VISIBLE_DEVICES="-1", LD_LIBRARY_PATH=str(lib / "ollama"))
    carl = dict(host, VERDANT_PORT=str(game_port), VERDANT_MODEL_PORT=str(model_port),
                VERDANT_MEMORY=str(game / "Saved/carl-memory.json"), LD_LIBRARY_PATH=str(lib))
    return host, model, carl


def speech_command(env, game, temp):
    runtime = env.get("XDG_RUNTIME_DIR")
    if not runtime or not Path(runtime).is_dir():
        print("No desktop runtime. T opens text chat.", file=sys.stderr)
        return
    if (Path(runtime) / "voxtype/state").exists():
        print("Using desktop Voxtype with its existing settings. Verify offline operation separately.", flush=True)
        need(shutil.which("voxtype", path=env.get("PATH")), "desktop Voxtype state found but no command on PATH")
        return
    config = temp / "voxtype.toml"
    config.write_text('state_file = "auto"\n[hotkey]\nkey = "SCROLLLOCK"\n[whisper]\nbackend = "local"\nmodel = ' +
                      json.dumps(str(game / "Offline/speech/ggml-small.en.bin")) +
                      '\nlanguage = "en"\nthreads = 4\n[output]\nmode = "type"\n')
    wrapper = temp / "voxtype"
    wrapper.write_text('#!/bin/sh\nexec ' + shlex.join([str(game / "Offline/bin/voxtype"), "--config", str(config)]) + ' "$@"\n')
    wrapper.chmod(0o755)
    env["PATH"] = str(temp) + os.pathsep + env.get("PATH", "")
    return [str(wrapper), "--no-hotkey", "daemon"]


def local_json(port, route, payload=None, timeout=1):
    data = None if payload is None else json.dumps(payload).encode()
    request = urllib.request.Request(f"http://127.0.0.1:{port}/{route}", data=data,
                                     headers={"Content-Type": "application/json"})
    # Ignore proxy variables even if the host has no NO_PROXY rule for loopback.
    with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(request, timeout=timeout) as response:
        return json.load(response)


def warm(server, port, model):
    for _ in range(60):
        if server.poll() is not None:
            return
        try:
            if local_json(port, "api/version").get("version"):
                break
        except (OSError, ValueError):
            pass
        time.sleep(0.5)
    else:
        raise RuntimeError("Ollama did not open its private port")
    result = local_json(port, "api/generate", {"model": model, "prompt": "", "stream": False,
                        "keep_alive": -1, "options": {"num_ctx": 8192, "num_gpu": 0}}, timeout=180)
    need(result.get("done") and not result.get("error"), "model failed to load")
    need(any(item.get("name") == model for item in local_json(port, "api/ps").get("models", [])),
         "expected model is not resident")
    print("Carl's model is ready", flush=True)


def run(args):
    package = Path(args.package).resolve()
    meta = check_package(package, deep=False)
    game = package / "Verdant"
    saved = game / "Saved/Logs"
    saved.mkdir(parents=True, exist_ok=True)
    extra = args.game_args[1:] if args.game_args[:1] == ["--"] else args.game_args
    need(not any(arg.lower().startswith(("-carlport", "-savefile")) for arg in extra),
         "the launcher manages CarlPort and SaveFile")
    model_port, game_port = session_ports()
    host, model_env, carl_env = environments(game, model_port, game_port)
    children = {}

    def start(name, command, env):
        with (saved / f"offline-{name}.log").open("ab") as log:
            children[name] = subprocess.Popen(command, cwd=game, env=env, stdout=log, stderr=subprocess.STDOUT)
        return children[name]

    with tempfile.TemporaryDirectory(prefix="verdant-offline-") as temp:
        voice = speech_command(host, game, Path(temp))
        try:
            server = start("ollama", [str(game / "Offline/bin/ollama"), "serve"], model_env)
            if voice:
                start("voxtype", voice, host)
            command = [str(package / "Verdant.sh"), "-windowed", "-ResX=1718", "-ResY=696", "-NoSplash",
                       f"-CarlPort={game_port}", f"-SaveFile={game / 'Saved/progress.json'}", "-noraytracing",
                       "-dpcvars=r.RayTracing.Enable=0,r.Lumen.HardwareRayTracing=0,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=2,r.Shadow.Virtual.Enable=0,r.VolumetricFog=0,r.Streaming.PoolSize=200,r.ScreenPercentage=70"] + extra
            children["game"] = player = subprocess.Popen(command, cwd=package, env=host)
            errors = []

            def load():
                try:
                    warm(server, model_port, meta["model"])
                except Exception as exc:
                    errors.append(str(exc))

            import threading
            loading = threading.Thread(target=load, daemon=True)
            loading.start()
            print("Warming Carl's model while the game opens", flush=True)
            deadline = time.monotonic() + 240
            reported = set()
            def warn(message):
                if message not in reported:
                    print(message, file=sys.stderr, flush=True)
                    reported.add(message)

            while player.poll() is None:
                for name, proc in children.items():
                    if name != "game" and proc.poll() is not None:
                        warn(f"{name} exited ({proc.returncode}), see {saved}/offline-{name}.log")
                if errors:
                    warn(f"Carl warmup failed: {errors}. See {saved}/offline-ollama.log")
                if "carl" not in children and server.poll() is None:
                    if time.monotonic() >= deadline:
                        warn("Still waiting for Verdant /state or Carl's model")
                    if not loading.is_alive() and not errors:
                        try:
                            state = local_json(game_port, "state")
                        except (OSError, ValueError):
                            state = None
                        if isinstance(state, dict) and "pack" in state:
                            start("carl", [str(game / "Binaries/carl-player")], carl_env)
                time.sleep(0.5)
            return player.returncode or int(bool(reported))
        finally:
            for child in reversed(children.values()):
                if child.poll() is None:
                    child.terminate()
            for child in reversed(children.values()):
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    cook = sub.add_parser("cook-command", help="print the Unreal packaging command; do not execute it")
    cook.add_argument("--ue-root", default=str(Path.home() / ".local/opt/UE_5.9"))
    cook.add_argument("--output", required=True)
    cook.set_defaults(func=cook_command)
    s = sub.add_parser("stage", help="copy a cooked build and licensed local assets")
    for key in ("cooked", "models", "model", "voice", "voxtype", "whisper", "ollama", "ollama-lib", "carl", "sherpa-lib", "notices", "output"):
        s.add_argument("--" + key, required=True)
    s.add_argument("--dry-run", action="store_true")
    s.add_argument("--max-gib", type=float, help="optional package size budget in GiB")
    s.set_defaults(func=stage)
    check = sub.add_parser("check", help="verify a staged package")
    check.add_argument("--package", required=True)
    check.add_argument("--max-gib", type=float)
    check.set_defaults(func=lambda a: check_package(a.package, max_gib=a.max_gib))
    launch = sub.add_parser("run", help="launch the offline game")
    launch.add_argument("--package", required=True)
    launch.add_argument("game_args", nargs=argparse.REMAINDER)
    launch.set_defaults(func=run)
    args = parser.parse_args()
    try:
        result = args.func(args)
        if args.command == "run":
            sys.exit(result)
    except (OSError, ValueError, RuntimeError, TypeError, KeyError, AttributeError) as exc:
        parser.exit(1, f"offline: {exc}\n")


if __name__ == "__main__":
    main()
