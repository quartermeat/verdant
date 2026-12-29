#!/usr/bin/env python3
"""Run one Verdant acceptance scenario in an isolated test profile.

Examples:
  python3 Tools/stonehenge_check.py --mode state
  python3 Tools/stonehenge_check.py --mode bell
  python3 Tools/stonehenge_check.py --mode lift --carl

The result and process logs stay in a new temporary evidence directory. This
tool never starts a build, touches the default save, or stops existing games.
"""

import argparse
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import tempfile
import time
from urllib.error import URLError
from urllib.request import urlopen


ROOT = Path(__file__).resolve().parents[1]
FLAGS = {"bell": "BellTest", "ring": "RingTest", "approach": "ApproachTest=hall", "hall": "ApproachTest=hall", "garden": "ApproachTest=garden", "wind": "ApproachTest=wind", "lift": "LiftTest"}
DEFAULT_MARKERS = {
    "bell": [r"LogBellYard:.*TEST BELL PASS COMPLETE"],
    "ring": [r"LogRing:.*TEST RING RESTORED"],
    "approach": [r"LogWarden:.*APPROACH TEST hall PASS"],
    "hall": [r"LogWarden:.*APPROACH TEST hall PASS"],
    "garden": [r"LogGarden:.*APPROACH TEST garden PASS"],
    "wind": [r"LogWindward:.*APPROACH TEST wind PASS"],
    "lift": [r"LogInputs:.*TEST a lifted jump rose", r"LogInputs:.*TEST came down:"],
}


def arguments():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--mode", required=True, choices=["state", *FLAGS])
    parser.add_argument("--engine", type=Path, default=Path(os.environ.get("UE_ROOT", Path.home() / ".local/opt/UE_5.9")) / "Engine/Binaries/Linux/UnrealEditor")
    parser.add_argument("--project", type=Path, default=ROOT / "Verdant.uproject")
    parser.add_argument("--carl-bin", type=Path, default=ROOT / "Binaries/carl-player")
    parser.add_argument("--carl", action="store_true", help="Run the local Carl binary against this test game")
    parser.add_argument("--render", action="store_true", help="Use light offscreen rendering instead of NullRHI")
    parser.add_argument("--port", type=int, help="Private Carl HTTP port; auto selected if omitted")
    parser.add_argument("--timeout", type=float, default=120, help="Hard wall clock limit in seconds")
    parser.add_argument("--expect", action="append", help="Required log regex; replaces mode defaults and may repeat")
    parser.add_argument("--evidence-dir", type=Path, help="New directory for save, logs, and result (default: /tmp)")
    args = parser.parse_args()
    if args.timeout <= 0 or args.timeout > 3600:
        parser.error("--timeout must be in (0, 3600]")
    if args.port is not None and not 1024 <= args.port <= 65535:
        parser.error("--port must be between 1024 and 65535")
    if args.port == 8777:
        parser.error("port 8777 belongs to the normal game")
    if args.evidence_dir and args.evidence_dir.exists():
        parser.error("--evidence-dir must be a new directory")
    for name, path in (("engine", args.engine), ("project", args.project)):
        if not path.is_file():
            parser.error(f"{name} missing: {path}")
    if args.carl and not args.carl_bin.is_file():
        parser.error(f"Carl binary missing: {args.carl_bin}")
    try:
        patterns = args.expect if args.expect is not None else DEFAULT_MARKERS.get(args.mode, []).copy()
        if args.mode == "lift" and args.carl and args.expect is None:
            patterns.append(r"LogInputs:.*TEST Carl lifted the player")
        args.patterns = [re.compile(p) for p in patterns]
    except re.error as exc:
        parser.error(f"invalid --expect regex: {exc}")
    return args


def choose_port(port):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", port or 0))
        chosen = sock.getsockname()[1]
        if chosen == 8777:
            raise OSError("selected the normal game port; choose another")
        return chosen


def state_at(port):
    try:
        with urlopen(f"http://127.0.0.1:{port}/state", timeout=0.4) as reply:
            data = json.load(reply)
        if isinstance(data, dict) and isinstance(data.get("pack"), dict) and isinstance(data.get("deposits"), list) and isinstance(data.get("chat"), list) and isinstance(data.get("busy"), bool):
            return data
    except (OSError, URLError, ValueError, TypeError):
        pass
    return None


def stop_owned(process):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=5)


def main():
    args = arguments()
    try:
        port = choose_port(args.port)
    except OSError as exc:
        print(f"Cannot reserve test port: {exc}", file=sys.stderr)
        return 2
    evidence = args.evidence_dir.resolve() if args.evidence_dir else Path(tempfile.mkdtemp(prefix="verdant-check-"))
    if args.evidence_dir:
        evidence.mkdir(parents=True, exist_ok=False)
    save = evidence / "progress.json"
    memory = evidence / "memory.json"
    engine_log = evidence / "engine.log"
    engine_stdout = evidence / "engine-stdout.log"
    carl_log = evidence / "carl.log"
    result_file = evidence / "result.json"
    cmd = [str(args.engine.resolve()), str(args.project.resolve()), "-game", "-unattended", "-NoSplash", "-NoSound",
           f"-CarlPort={port}", f"-SaveFile={save}", f"-Abslog={engine_log}"]
    if args.render:
        cmd += ["-RenderOffscreen", "-noraytracing", "-dpcvars=r.RayTracing.Enable=0,r.Lumen.HardwareRayTracing=0,r.DynamicGlobalIlluminationMethod=0,r.Shadow.Virtual.Enable=0,r.Streaming.PoolSize=200,r.ScreenPercentage=70"]
    else:
        cmd += ["-NullRHI"]
    if args.mode in FLAGS:
        cmd.append("-" + FLAGS[args.mode])
    env = os.environ.copy()
    env["VERDANT_MEMORY"] = str(memory)
    env["XMODIFIERS"] = "@im=none"
    env["SDL_IM_MODULE"] = "none"
    started = time.monotonic()
    deadline = started + args.timeout
    game = carl = None
    seen_state = None
    reason = "timeout"
    matches = []
    carl_stream = None
    engine_stream = None
    try:
        engine_stream = engine_stdout.open("wb")
        game = subprocess.Popen(cmd, cwd=evidence, env=env, stdout=engine_stream, stderr=subprocess.STDOUT)
        while time.monotonic() < deadline:
            if seen_state is None:
                seen_state = state_at(port)
            if seen_state is not None and args.carl and carl is None:
                carl_env = env.copy()
                carl_env["VERDANT_PORT"] = str(port)
                carl_stream = carl_log.open("wb")
                carl = subprocess.Popen([str(args.carl_bin.resolve())], cwd=evidence, env=carl_env, stdout=carl_stream, stderr=subprocess.STDOUT)
            log = engine_log.read_text(errors="replace") if engine_log.exists() else ""
            matches = [bool(pattern.search(log)) for pattern in args.patterns]
            own_port_open = bool(re.search(rf"LogCarl:.*Port {port} is open for Carl", log))
            carl_joined = not args.carl or (carl_log.exists() and "Carl is in the game" in carl_log.read_text(errors="replace"))
            if seen_state is not None and own_port_open and all(matches) and carl_joined:
                reason = "passed"
                break
            if game.poll() is not None:
                reason = f"engine exited {game.returncode} before acceptance"
                break
            if carl is not None and carl.poll() is not None:
                reason = f"Carl exited {carl.returncode} before acceptance"
                break
            time.sleep(0.25)
    except OSError as exc:
        reason = f"launch or I/O error: {exc}"
    finally:
        stop_owned(carl)
        stop_owned(game)
        if carl_stream:
            carl_stream.close()
        if engine_stream:
            engine_stream.close()
    result = {
        "mode": args.mode, "passed": reason == "passed", "reason": reason,
        "elapsed_seconds": round(time.monotonic() - started, 2), "port": port,
        "command": cmd, "state_smoke": seen_state is not None,
        "own_port_open": bool(re.search(rf"LogCarl:.*Port {port} is open for Carl", engine_log.read_text(errors="replace"))) if engine_log.exists() else False,
        "expected_markers": [p.pattern for p in args.patterns], "matched_markers": matches,
        "carl_started": carl is not None,
        "artifacts": {"save": str(save), "memory": str(memory), "engine_log": str(engine_log), "engine_stdout": str(engine_stdout), "carl_log": str(carl_log)},
    }
    result_file.write_text(json.dumps(result, indent=2) + "\n")
    print(f"{reason}; evidence: {result_file}")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
