# SPDX-License-Identifier: GPL-3.0-only
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import m7_after_summary as m  # noqa: E402


class DbChange(unittest.TestCase):
    def test_known_pair(self):
        self.assertAlmostEqual(m.db_change(1.0, 0.5), -6.0206, places=4)
        self.assertAlmostEqual(m.db_change(0.1, 1.0), 20.0, places=9)
        self.assertEqual(m.db_change(0.25, 0.25), 0.0)

    def test_missing_or_nonpositive_is_none(self):
        self.assertIsNone(m.db_change(None, 1.0))
        self.assertIsNone(m.db_change(1.0, None))
        self.assertIsNone(m.db_change(0.0, 1.0))
        self.assertEqual(m.fmt_db(None), "unmeasured")
        self.assertEqual(m.fmt(None), "unmeasured")


class ComparePatches(unittest.TestCase):
    def row(self, patch, rms, rate=None, status="measured"):
        r = {"patch": patch, "rms_fs": rms, "status": status, "seconds": 1}
        if rate is not None:
            r["sample_rate_hz"] = rate
        return r

    def test_missing_before_row_is_unmeasured(self):
        before = [self.row("a.json", 0.1)]
        after = [self.row("a.json", 0.1, 48000), self.row("a.json", 0.2, 44100)]
        changed, unchanged, no_before, no_after = m.compare_patches(before, after)
        self.assertEqual((changed, unchanged), ([], 1))
        self.assertEqual(len(no_before), 1)
        self.assertEqual(no_before[0]["rate"], 44100)
        self.assertIsNone(no_before[0]["before"])
        self.assertIsNone(no_before[0]["db"])
        self.assertEqual(m.fmt(no_before[0]["before"]), "unmeasured")
        self.assertEqual(no_after, [])

    def test_unsupported_after_row_is_not_compared(self):
        before = [self.row("a.json", 0.1)]
        after = [self.row("a.json", 0.0, 48000, status="unsupported_rate")]
        changed, unchanged, no_before, no_after = m.compare_patches(before, after)
        self.assertEqual((changed, unchanged, no_before), ([], 0, []))
        self.assertEqual(no_after, [("a.json", 48000)])

    def test_sorted_by_largest_absolute_change_and_equal_counted(self):
        before = [self.row("p1", 1.0), self.row("p2", 1.0), self.row("p3", 1.0), self.row("p4", 0.5)]
        after = [self.row("p1", 0.9, 48000),   # about -0.915 dB
                 self.row("p2", 2.0, 48000),   # about +6.02 dB
                 self.row("p3", 1.0, 48000),   # equal
                 self.row("p4", 0.25, 48000)]  # about -6.02 dB
        changed, unchanged, no_before, _ = m.compare_patches(before, after)
        self.assertEqual(unchanged, 1)
        self.assertEqual(no_before, [])
        self.assertEqual([c["patch"] for c in changed], ["p2", "p4", "p1"])
        self.assertTrue(math.isclose(changed[0]["db"], 20 * math.log10(2.0)))
        self.assertTrue(abs(changed[0]["db"]) >= abs(changed[1]["db"]) >= abs(changed[2]["db"]))


class Measured(unittest.TestCase):
    def test_measured_requires_status_and_key(self):
        self.assertEqual(m.measured({"status": "measured", "x": 2.0}, "x"), 2.0)
        self.assertIsNone(m.measured({"status": "not_run_quick_mode", "x": 2.0}, "x"))
        self.assertIsNone(m.measured({"status": "measured"}, "x"))
        self.assertIsNone(m.measured(None, "x"))


if __name__ == "__main__":
    unittest.main()
