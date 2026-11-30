# SPDX-License-Identifier: GPL-3.0-only
import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import package as P  # noqa: E402

RATE = 24000
ROOT = Path(__file__).resolve().parents[3]


def sine(amp, seconds=0.8, freq=440.0):
    n = int(RATE * seconds)
    return [[amp * math.sin(2 * math.pi * freq * i / RATE) for i in range(n)]] * 2


def manifest(tmp, items, extra=None):
    items = [dict(it) for it in items]
    path = Path(tmp) / "m.json"
    path.write_text(json.dumps({"items": items}))
    return path


class PackageTest(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.tmp = Path(self._t.name)
        self.addCleanup(self._t.cleanup)
        P.write_wav(self.tmp / "b1.wav", RATE, sine(0.2))
        P.write_wav(self.tmp / "a1.wav", RATE, sine(0.8))
        P.write_wav(self.tmp / "b2.wav", RATE, sine(0.5, freq=300))
        P.write_wav(self.tmp / "a2.wav", RATE, sine(0.1, freq=300))
        self.items = [
            {"patch": "p/one.json", "before": "b1.wav", "after": "a1.wav",
             "cue": "Which is fuller?", "edit_times": [1.5, 65.042]},
            {"patch": "p/two.json", "before": "b2.wav", "after": "a2.wav", "cue": "Which is calmer?"}]
        self.m = manifest(self.tmp, self.items)

    def build(self, name, seed):
        out = self.tmp / name
        key = P.build(self.m, out, seed)
        return out, key

    def test_loudness_matched_within_tenth_db(self):
        out, key = self.build("o", 1)
        for nn in key["items"]:
            ls = [P.integrated_loudness(*P.read_wav(out / f"{nn}-{x}.wav")) for x in "XY"]
            self.assertLess(abs(ls[0] - ls[1]), 0.1)

    def test_louder_scaled_down_and_gain_reported(self):
        _, key = self.build("o", 1)
        g = key["items"]["01"]["gain_db"]
        self.assertEqual(g["before"], 0.0)  # before is quieter
        self.assertLess(g["after"], -5.0)
        g2 = key["items"]["02"]["gain_db"]
        self.assertEqual(g2["after"], 0.0)
        self.assertLess(g2["before"], 0.0)

    def test_no_sample_above_full_scale(self):
        P.write_wav(self.tmp / "hot.wav", RATE, sine(1.0))
        P.write_wav(self.tmp / "hot2.wav", RATE, sine(1.0, freq=880))
        m = manifest(self.tmp, [{"patch": "p", "before": "hot.wav", "after": "hot2.wav", "cue": "c"}])
        P.build(m, self.tmp / "h", 3)
        out, _ = self.build("o", 1)
        for f in list((self.tmp / "h").glob("*.wav")) + list(out.glob("*.wav")):
            self.assertLessEqual(P.peak(P.read_wav(f)[1]), 1.0)

    def test_float_over_full_scale_is_attenuated_for_both(self):
        import struct
        n = RATE
        data = struct.pack(f"<{n}f", *[1.5 * math.sin(2 * math.pi * 440 * i / RATE) for i in range(n)])
        fmt = struct.pack("<HHIIHH", 3, 1, RATE, RATE * 4, 4, 32)
        wav = (b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<I", 16)
               + fmt + b"data" + struct.pack("<I", len(data)) + data)
        (self.tmp / "f.wav").write_bytes(wav)
        m = manifest(self.tmp, [{"patch": "p", "before": "f.wav", "after": "f.wav", "cue": "c"}])
        out = self.tmp / "f"
        P.build(m, out, 1)
        ls = [P.integrated_loudness(*P.read_wav(out / f"01-{x}.wav")) for x in "XY"]
        self.assertLess(abs(ls[0] - ls[1]), 0.1)
        self.assertLessEqual(P.peak(P.read_wav(out / "01-X.wav")[1]), 1.0)

    def test_order_reproducible_and_varies_with_seed(self):
        _, a = self.build("a", 7)
        _, b = self.build("b", 7)
        self.assertEqual(a, b)
        self.assertEqual(a["seed"], 7)
        orders = set()
        for s in range(8):
            _, k = self.build(f"s{s}", s)
            orders.add(tuple(k["items"][n]["X"] for n in ("01", "02")))
        self.assertGreater(len(orders), 1)
        _, c = self.build("c", 7)
        self.assertEqual(c["items"]["01"]["X"], a["items"]["01"]["X"])

    def test_clip_content_follows_key(self):
        out, key = self.build("o", 5)
        k = key["items"]["01"]
        x = P.read_wav(out / "01-X.wav")[1]
        y = P.read_wav(out / "01-Y.wav")[1]
        before = x if k["X"] == "before" else y
        self.assertAlmostEqual(P.peak(before), 0.2, places=3)

    def test_key_not_leaked(self):
        out, key = self.build("o", 2)
        names = sorted(p.name for p in out.iterdir())
        self.assertEqual(names, ["01-X.wav", "01-Y.wav", "02-X.wav", "02-Y.wav", "cues.md", "key.json"])
        cues = (out / "cues.md").read_text().lower()
        for word in ("before", "after", "seed", "gain"):
            self.assertNotIn(word, cues)
        self.assertNotIn("key.json", cues)
        self.assertEqual(set(json.loads((out / "key.json").read_text())["items"]["01"]["X"]),
                         set(key["items"]["01"]["X"]))

    def test_timestamps_formatted(self):
        self.assertEqual(P.fmt_time(0), "0:00.000")
        self.assertEqual(P.fmt_time(1.5), "0:01.500")
        self.assertEqual(P.fmt_time(65.042), "1:05.042")
        self.assertEqual(P.fmt_time(125.007), "2:05.007")
        self.assertEqual(P.fmt_time(59.9996), "1:00.000")
        out, _ = self.build("o", 1)
        cues = (out / "cues.md").read_text()
        self.assertIn("0:01.500, 1:05.042", cues)
        self.assertEqual(cues.count("Edit moments"), 1)  # only the M4 item

    def test_missing_file_refused_with_name(self):
        m = manifest(self.tmp, [dict(self.items[0], after="nope.wav")])
        out = self.tmp / "bad"
        with self.assertRaises(P.PackageError) as cm:
            P.build(m, out, 1)
        self.assertIn("nope.wav", str(cm.exception))
        self.assertFalse(out.exists())

    def test_cli_missing_file_exit_code(self):
        m = manifest(self.tmp, [dict(self.items[0], before="gone.wav")])
        self.assertEqual(P.main([str(m), "--out", str(self.tmp / "c")]), 2)

    def test_ob_d_manifest_lists_15_patches(self):
        doc = json.loads((ROOT / "tools/listening/manifest_ob_d.json").read_text())
        patches = [Path(i["patch"]).stem for i in doc["items"]]
        self.assertEqual(len(patches), 15)
        self.assertEqual(len(set(patches)), 15)
        for it in doc["items"]:
            self.assertTrue(it["cue"])
        facts = (ROOT / "facts/sound/ob_d_patches.md").read_text()
        for p in patches:
            self.assertIn(f"| {p} |", facts)
            self.assertTrue((ROOT / it["patch"]).parent.is_dir())
            self.assertTrue((ROOT / "apps/studio/patches" / f"{p}.json").is_file())


if __name__ == "__main__":
    unittest.main()
