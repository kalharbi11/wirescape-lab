# SPDX-License-Identifier: GPL-3.0-only
import contextlib
import hashlib
import io
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import make_ob_d as M  # noqa: E402

REPO = Path(__file__).resolve().parents[3]
PATCH = json.dumps({"format": "wirescape.native.patch", "version": 2, "modules": []})

def wav_bytes(freq):
    n = 48000 * 10
    t = np.arange(n) / 48000.0
    x = (0.3 * np.sin(2 * np.pi * freq * t)).astype("<f4")
    pcm = np.repeat(x, 2).tobytes()
    hdr = (b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " +
           struct.pack("<IHHIIHH", 16, 3, 2, 48000, 48000 * 8, 8, 32) +
           b"data" + struct.pack("<I", len(pcm)))
    return hdr + pcm, hashlib.sha256(pcm).hexdigest()


def fake_render_root(tweaks):
    """Stand-in for make_ob_d.render_root (the render.py/renderer boundary): writes the same
    <work>/<label>-wavs/bundled/<stem>.wav layout and returns render.py's per-patch hashes.
    Patches named in tweaks[label] render at a different pitch."""
    def render(root, renderer, coverage_root, work, label):
        wavs, patches = work / f"{label}-wavs", {}
        (wavs / "bundled").mkdir(parents=True)
        for p in sorted((Path(root) / "apps/studio/patches").glob("*.json")):
            freq = 200 + int(hashlib.sha256(p.read_bytes()).hexdigest()[:4], 16) % 800
            if p.stem in tweaks.get(label, ()):
                freq += 37
            data, digest = wav_bytes(freq)
            (wavs / "bundled" / f"{p.stem}.wav").write_bytes(data)
            patches[f"bundled/{p.name}"] = {"sha256_float32_pcm": digest}
        return wavs, patches
    return render


def make_root(path, renderer=True):
    path = Path(path)
    pdir = path / "apps/studio/patches"
    pdir.mkdir(parents=True)
    for n in ("a", "b", "c"):
        (pdir / f"{n}.json").write_text(PATCH)
    if renderer:
        exe = path / "build/native" / ("wirescape_render" + (".exe" if os.name == "nt" else ""))
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b"")  # never executed: the render boundary is mocked


def repo_snapshot():
    r = subprocess.run(["git", "status", "--porcelain", "--ignored"], cwd=REPO,
                       capture_output=True, text=True, check=True)
    return r.stdout


class MakeObDTest(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.tmp = Path(self._t.name)
        self.addCleanup(self._t.cleanup)
        self.manifest = self.tmp / "m.json"
        self.manifest.write_text(json.dumps({"items": [
            {"patch": "apps/studio/patches/a.json", "cue": "cue a"},
            {"patch": "apps/studio/patches/b.json", "cue": "cue b"}]}))

    def args(self, before, after, out):
        return ["--before-root", str(before), "--after-root", str(after), "--out", str(out),
                "--seed", "5", "--manifest", str(self.manifest)]

    def run_cli(self, before, after, out):
        return subprocess.run(
            [sys.executable, str(REPO / "tools/listening/make_ob_d.py"), *self.args(before, after, out)],
            capture_output=True, text=True)

    def run_mocked(self, before, after, out, tweaks):
        stdout, stderr = io.StringIO(), io.StringIO()
        with mock.patch.object(M, "render_root", fake_render_root(tweaks)), \
                contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = M.main(self.args(before, after, out))
        return code, stdout.getvalue(), stderr.getvalue()

    def test_package_and_differences(self):
        before, after, out = self.tmp / "before", self.tmp / "after", self.tmp / "out"
        make_root(before)
        make_root(after)
        snap = repo_snapshot()
        code, stdout, stderr = self.run_mocked(before, after, out, {"after": ["b", "c"]})
        self.assertEqual(code, 0, stderr + stdout)
        names = sorted(p.name for p in out.iterdir())
        self.assertEqual(names, ["01-X.wav", "01-Y.wav", "02-X.wav", "02-Y.wav",
                                 "cues.md", "differences.md", "key.json"])
        key = json.loads((out / "key.json").read_text())
        self.assertEqual([k["patch"] for k in key["items"].values()],
                         ["apps/studio/patches/a.json", "apps/studio/patches/b.json"])
        diff = (out / "differences.md").read_text()
        undeclared, same = diff.split("## Manifest item whose render does not differ")
        self.assertIn("bundled/c.json", undeclared)
        self.assertNotIn("bundled/b.json", undeclared)
        self.assertIn("apps/studio/patches/a.json", same)
        self.assertNotIn("apps/studio/patches/b.json", same)
        self.assertIn("bundled/c.json", stdout)
        self.assertEqual(repo_snapshot(), snap)

    def test_render_root_calls_golden_render(self):
        work = self.tmp / "work"
        (work / "before-wavs").mkdir(parents=True)
        (work / "before.json").write_text(json.dumps({"patches": {"bundled/a.json": {}}}))
        done = subprocess.CompletedProcess([], 0, "", "")
        with mock.patch.object(M.subprocess, "run", return_value=done) as run, \
                mock.patch.object(M, "machine", return_value="linux-x64"):
            wavs, patches = M.render_root(Path("B"), Path("B/r"), Path("A"), work, "before")
        cmd = run.call_args[0][0]
        self.assertEqual(cmd[:2], [sys.executable, str(REPO / "bench/golden/render.py")])
        opts = dict(zip(cmd[2::2], cmd[3::2]))
        self.assertEqual(opts, {"--root": "B", "--renderer": str(Path("B/r")),
                                "--keep-wavs": str(work / "before-wavs"), "--coverage-root": "A",
                                "--out": str(work / "before.json"), "--machine": "linux-x64"})
        self.assertEqual((wavs, patches), (work / "before-wavs", {"bundled/a.json": {}}))

    def test_render_failure_exits_nonzero(self):
        before, after, out = self.tmp / "before", self.tmp / "after", self.tmp / "out"
        make_root(before)
        make_root(after)
        fail = subprocess.CompletedProcess([], 3, "", "boom")
        with mock.patch.object(M.subprocess, "run", return_value=fail), \
                contextlib.redirect_stderr(io.StringIO()) as err, \
                contextlib.redirect_stdout(io.StringIO()):
            code = M.main(self.args(before, after, out))
        self.assertNotEqual(code, 0)
        self.assertIn("boom", err.getvalue())

    def test_missing_renderer_exits_nonzero_and_writes_nothing(self):
        before, after, out = self.tmp / "before", self.tmp / "after", self.tmp / "out"
        make_root(before, renderer=False)
        make_root(after)
        r = self.run_cli(before, after, out)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("wirescape_render", r.stderr)
        self.assertFalse(out.exists())

    def test_missing_root_exits_nonzero(self):
        out = self.tmp / "out"
        r = self.run_cli(self.tmp / "nope", self.tmp / "nope2", out)
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(out.exists())

    def test_out_inside_repo_refused(self):
        before, after = self.tmp / "before", self.tmp / "after"
        make_root(before)
        make_root(after)
        out = REPO / "tools/listening/_never_written"
        r = self.run_cli(before, after, out)
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(out.exists())

    def assert_out_in_root_refused(self, side):
        roots = {"before": self.tmp / "before", "after": self.tmp / "after"}
        for root in roots.values():
            make_root(root)
        for out in (roots[side], roots[side] / "listen"):
            with self.subTest(out=out):
                before_files = sorted(p for p in roots[side].rglob("*"))
                r = self.run_cli(roots["before"], roots["after"], out)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn(f"outside the {side} root", r.stderr)
                self.assertEqual(sorted(p for p in roots[side].rglob("*")), before_files)
                self.assertFalse((roots[side] / "listen").exists())

    def test_out_inside_before_root_refused(self):
        self.assert_out_in_root_refused("before")

    def test_out_inside_after_root_refused(self):
        self.assert_out_in_root_refused("after")

    def test_real_manifest_patches_exist(self):
        _, items = M.package.load_manifest(REPO / "tools/listening/manifest_ob_d.json")
        for it in items:
            self.assertTrue((REPO / it["patch"]).is_file(), it["patch"])


if __name__ == "__main__":
    unittest.main()
