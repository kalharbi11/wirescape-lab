# SPDX-License-Identifier: GPL-3.0-only
import json
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import make_ob_d as M  # noqa: E402

REPO = Path(__file__).resolve().parents[3]
PATCH = json.dumps({"format": "wirescape.native.patch", "version": 2, "modules": []})

STUB = '''#!{py}
import hashlib, sys
import numpy as np
TWEAK = {tweak!r}
a = dict(zip(sys.argv[1::2], sys.argv[2::2]))
raw = open(a["--patch"], "rb").read()
name = a["--patch"].replace("\\\\", "/").rsplit("/", 1)[-1]
freq = 200 + int(hashlib.sha256(raw).hexdigest()[:4], 16) % 800
if name[:-5] in TWEAK:
    freq += 37
n = 48000 * 10
t = np.arange(n) / 48000.0
x = (0.3 * np.sin(2 * np.pi * freq * t)).astype("<f4")
pcm = np.repeat(x, 2).tobytes()
import struct
hdr = (b"RIFF" + struct.pack("<I", 36 + len(pcm)) + b"WAVEfmt " +
       struct.pack("<IHHIIHH", 16, 3, 2, 48000, 48000 * 8, 8, 32) +
       b"data" + struct.pack("<I", len(pcm)))
open(a["--out"], "wb").write(hdr + pcm)
'''


def git(root, *args):
    subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args],
                   cwd=root, check=True, capture_output=True)


def make_root(path, tweak, coverage=False, renderer=True):
    path = Path(path)
    pdir = path / "apps/studio/patches"
    pdir.mkdir(parents=True)
    for n in ("a", "b", "c"):
        (pdir / f"{n}.json").write_text(PATCH)
    if coverage:
        shutil.copytree(REPO / "bench/patches/coverage", path / "bench/patches/coverage")
    if renderer:
        exe = path / "build/native/wirescape_render"
        exe.parent.mkdir(parents=True)
        exe.write_text(STUB.format(py=sys.executable, tweak=tweak))
        exe.chmod(exe.stat().st_mode | stat.S_IXUSR)
    git(path, "init", "-q")
    git(path, "add", "-A", "-f")
    git(path, "commit", "-q", "-m", "x")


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

    def run_cli(self, before, after, out):
        return subprocess.run(
            [sys.executable, str(REPO / "tools/listening/make_ob_d.py"), "--before-root", str(before),
             "--after-root", str(after), "--out", str(out), "--seed", "5",
             "--manifest", str(self.manifest)], capture_output=True, text=True)

    def test_package_and_differences(self):
        before, after, out = self.tmp / "before", self.tmp / "after", self.tmp / "out"
        make_root(before, [])
        make_root(after, ["b", "c"], coverage=True)
        snap = repo_snapshot()
        r = self.run_cli(before, after, out)
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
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
        self.assertIn("bundled/c.json", r.stdout)
        self.assertEqual(repo_snapshot(), snap)

    def test_missing_renderer_exits_nonzero_and_writes_nothing(self):
        before, after, out = self.tmp / "before", self.tmp / "after", self.tmp / "out"
        make_root(before, [], renderer=False)
        make_root(after, ["b"], coverage=True)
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
        make_root(before, [])
        make_root(after, ["b"], coverage=True)
        out = REPO / "tools/listening/_never_written"
        r = self.run_cli(before, after, out)
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(out.exists())

    def test_real_manifest_patches_exist(self):
        _, items = M.package.load_manifest(REPO / "tools/listening/manifest_ob_d.json")
        for it in items:
            self.assertTrue((REPO / it["patch"]).is_file(), it["patch"])


if __name__ == "__main__":
    unittest.main()
