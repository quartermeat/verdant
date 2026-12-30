"""Synthetic assets only. Run with python3 Tools/offline_test.py."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.dont_write_bytecode = True
import offline


class Staging(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.args = argparse.Namespace(**{k: self.root / k for k in
            "output cooked models voice voxtype whisper ollama ollama_lib carl sherpa_lib notices".split()},
            max_gib=None, model="tiny:test", dry_run=False)
        a = self.args
        for p in (a.cooked / "Verdant.sh", a.cooked / "Verdant/Binaries/Linux/Verdant-Linux-Shipping",
                  a.carl, a.ollama, a.voxtype, a.ollama_lib / "llama-server"):
            self.put(p)
            p.chmod(0o755)
        for p in (a.whisper, a.sherpa_lib / "libsherpa-onnx-c-api.so", a.sherpa_lib / "libonnxruntime.so",
                  a.voice / "joe.onnx", a.voice / "tokens.txt", a.voice / "espeak-ng-data/phondata",
                  a.ollama_lib / "libggml-cpu.so", a.cooked / "Verdant/Saved/progress.json"):
            self.put(p)
        for name in offline.NOTICES:
            self.put(a.notices / (name + ".txt"))
        layers = []
        for name in ("config", "model", "license"):
            digest = hashlib.sha256(name.encode()).hexdigest()
            self.blob = a.models / "blobs" / ("sha256-" + digest)
            self.put(self.blob, name)
            layers.append(dict(mediaType="application/vnd.ollama.image." + name,
                               digest="sha256:" + digest, size=len(name)))
        self.manifest = a.models / "manifests/registry.ollama.ai/library/tiny/test"
        self.put(self.manifest, json.dumps(dict(config=layers[0], layers=layers[1:])))

    def put(self, path, text="fixture"):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def test_package(self):
        a = self.args
        a.dry_run = True
        offline.stage(a)
        self.assertFalse(a.output.exists())
        a.dry_run = False
        offline.stage(a)
        game = a.output / "Verdant"
        self.assertFalse((game / "Saved").exists())
        self.assertEqual((game / "World/planet.json").read_bytes(), (offline.ROOT / "World/planet.json").read_bytes())
        for name in ("bosses.json", "hospital.json", "HospitalStayed.pcm"):
            self.assertEqual((game / "World" / name).read_bytes(), (offline.ROOT / "World" / name).read_bytes())
        offline.check_package(a.output)
        with self.assertRaisesRegex(ValueError, "already exists"):
            offline.stage(a)
        self.assertTrue((a.output / "play-offline").exists())
        (game / "Offline/models" / self.blob.relative_to(a.models)).write_text("damaged")
        with self.assertRaisesRegex(ValueError, "checksum"):
            offline.check_package(a.output)

    def test_overlap_and_symlink(self):
        a = self.args
        for parent in (a.models, a.cooked, a.voice, a.notices, a.ollama_lib, a.sherpa_lib):
            a.output = parent / "dest"
            with self.assertRaisesRegex(ValueError, "overlaps"):
                offline.stage(a)
        a.output = self.root / "link"
        a.output.symlink_to(self.root / "missing")
        with self.assertRaisesRegex(ValueError, "symlink"):
            offline.stage(a)
        self.assertTrue(a.output.is_symlink())

    def test_budget_and_disk(self):
        self.args.max_gib = 0.00000001
        with self.assertRaisesRegex(ValueError, "limit"):
            offline.stage(self.args)
        self.args.max_gib = None
        with patch.object(offline.shutil, "disk_usage", return_value=argparse.Namespace(free=1)):
            with self.assertRaisesRegex(ValueError, "disk"):
                offline.stage(self.args)
        self.assertFalse(self.args.output.exists())

    def test_bad_blob_cleaned(self):
        self.blob.write_text("damaged")
        with self.assertRaisesRegex(ValueError, "checksum"):
            offline.stage(self.args)
        self.assertFalse(self.args.output.exists())
        self.manifest.write_text(self.manifest.read_text().replace("sha256:", "sha256:/"))
        with self.assertRaisesRegex(ValueError, "digest"):
            offline.stage(self.args)

    def test_missing_dependencies(self):
        self.args.carl.chmod(0o644)
        with self.assertRaisesRegex(ValueError, "executable"):
            offline.stage(self.args)
        self.args.carl.chmod(0o755)
        (self.args.voice / "tokens.txt").unlink()
        with self.assertRaisesRegex(ValueError, "voice dependency"):
            offline.stage(self.args)

    def test_session(self):
        with patch.dict(os.environ, {"XDG_RUNTIME_DIR": str(self.root / "runtime")}, clear=True):
            (self.root / "runtime").mkdir()
            model_port, game_port = offline.session_ports()
            self.assertNotEqual(model_port, game_port)
            host, model, carl = offline.environments(self.root, model_port, game_port)
            self.assertNotIn("GGML_VK_VISIBLE_DEVICES", host)
            self.assertNotIn("LD_LIBRARY_PATH", host)
            self.assertEqual(host["SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR"], "0")
            self.assertEqual(str(game_port), carl["VERDANT_PORT"])
            self.assertEqual("127.0.0.1:" + carl["VERDANT_MODEL_PORT"], model["OLLAMA_HOST"])
            self.assertIn("VERDANT_MEMORY", carl)
            wrapper = self.root / "session"
            wrapper.mkdir()
            self.assertIn("daemon", offline.speech_command(host, self.root, wrapper))
            self.put(self.root / "runtime/voxtype/state", "idle")
            self.assertIsNone(offline.speech_command(host, self.root, wrapper))

    def test_readiness(self):
        server = Mock()
        server.poll.return_value = None
        answers = [ConnectionRefusedError(), {"version": "fixture"}, {"done": True},
                   {"models": [{"name": "tiny:test"}]}]
        with patch.object(offline, "local_json", side_effect=answers) as api, patch.object(offline.time, "sleep"):
            offline.warm(server, 40000, self.args.model)
            self.assertEqual(api.call_count, 4)
        with patch.object(offline, "local_json", side_effect=[{"version": "fixture"}, {"error": "failed"}]):
            with self.assertRaisesRegex(ValueError, "failed"):
                offline.warm(server, 40000, self.args.model)


if __name__ == "__main__":
    unittest.main()
