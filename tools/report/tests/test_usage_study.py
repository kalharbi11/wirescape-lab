# SPDX-License-Identifier: GPL-3.0-only
"""US-1: usage_study on a hand-made ledger fixture (offline)."""
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, ROOT)
from tools.report import usage_study as us  # noqa: E402

FIXTURE = os.path.join(HERE, "fixtures", "usage_ledger.jsonl")
LINES = us.read_ledger(FIXTURE)


class UsageStudyTest(unittest.TestCase):
    def setUp(self):
        self.runs, self.summ, self.ivs = us.build(LINES)

    def run_of(self, issue, role):
        return next(r for r in self.runs if r["issue"] == issue and r["role"] == role)

    def test_skips_tick_and_archive(self):
        self.assertEqual(len(self.runs), 5)
        self.assertNotIn(None, [r["role"] for r in self.runs])

    def test_repriced_cost_of_known_line(self):
        # sonnet: 1M*2 + 100K*10 + 200K*2.5 + 2M*0.10 = 2 + 1 + 0.5 + 0.2 = 3.7
        r = self.run_of(1, "builder")
        self.assertEqual(r["repriced_usd"], 3.7)
        self.assertEqual(r["cost_usd"], 0.5)
        self.assertEqual(us.reprice({"input": 1_000_000, "output": 0, "cache_write": 0, "cache_read": 0},
                                    "claude-opus-5-5"), 4.0)

    def test_missing_figure_is_none_not_zero(self):
        r = self.run_of(1, "fixer")
        self.assertIsNone(r["cost_usd"])
        self.assertIsNone(r["tier"])
        self.assertIsNone(self.run_of(1, "fixer")["seven_day_first"])
        self.assertIsNone(us.reprice({"input": None, "output": 1, "cache_write": 1, "cache_read": 1}, "opus"))
        self.assertIsNone(us.reprice({"input": 1, "output": 1, "cache_write": 1, "cache_read": 1}, "mystery"))
        self.assertIn("| null |", us.render(self.runs, self.summ, self.ivs))
        self.assertNotIn("nan", json.dumps(self.runs).lower())

    def test_first_and_last_readings(self):
        r = self.run_of(1, "builder")
        self.assertEqual((r["five_hour_first"], r["five_hour_last"]), (0.10, 0.10))
        self.assertEqual((r["seven_day_first"], r["seven_day_last"]), (0.30, 0.30))
        f = self.run_of(1, "fixer")  # top-level rateLimitType form, then nested form
        self.assertEqual((f["five_hour_first"], f["five_hour_last"]), (0.15, 0.18))

    def test_interval_not_formed_across_reset(self):
        five = [i for i in self.ivs if i["window"] == "five_hour"]
        self.assertTrue(all(i["resetsAt"] == "R1" for i in five))
        self.assertFalse(any(i["start"] == "2026-12-03T14:00:00Z" for i in five))

    def test_outside_interval(self):
        self.assertFalse(any(i["outside"] for i in self.ivs))

        def mk(t, u, duration_ms=None):
            ln = {"kind": "job", "t": t, "role": "builder", "rate_limit_events": [
                {"rate_limit_info": {"unifiedWindows": {"five_hour": {"utilization": u, "resetsAt": "R"}}}}]}
            if duration_ms:
                ln["duration_ms"] = duration_ms
            return ln

        hour = 3_600_000
        # readings at 10:00 and 12:00 (+0.2); the 12:00 run began at 09:00, the 10:00 run at 09:00: none starts inside
        _, _, ivs = us.build([mk("2026-12-03T10:00:00Z", 0.1, hour), mk("2026-12-03T12:00:00Z", 0.3, 3 * hour)])
        self.assertEqual((ivs[0]["delta"], ivs[0]["runs"], ivs[0]["outside"]), (0.2, 0, True))
        # the same rise with a run that started at 11:00 inside: not outside
        _, _, ivs = us.build([mk("2026-12-03T10:00:00Z", 0.1, hour), mk("2026-12-03T12:00:00Z", 0.3, hour)])
        self.assertEqual((ivs[0]["runs"], ivs[0]["outside"]), (1, False))
        # no rise, no run inside: not flagged
        _, _, ivs = us.build([mk("2026-12-03T10:00:00Z", 0.1, hour), mk("2026-12-03T12:00:00Z", 0.1, 3 * hour)])
        self.assertEqual((ivs[0]["delta"], ivs[0]["outside"]), (0.0, False))

    def test_run_at_reading_belongs_to_interval_starting_there(self):
        by_start = {i["start"]: i for i in self.ivs if i["window"] == "five_hour"}
        first = by_start["2026-12-03T10:00:00Z"]  # 10:00 -> 11:00, delta .05, builder#1 starts at 10:00
        self.assertEqual(first["runs"], 1)
        self.assertEqual(first["by_family"]["sonnet"]["input"], 1_000_000)
        second = by_start["2026-12-03T11:00:00Z"]  # fixer starts exactly at 11:00 -> here, not in first
        self.assertEqual(second["runs"], 1)
        self.assertIn("opus", second["by_family"])
        self.assertNotIn("opus", first["by_family"])

    def test_summaries(self):
        roles = {r["key"]: r for r in self.summ["by_role"]}
        self.assertEqual(set(roles), {"builder", "fixer", "reviewer"})
        self.assertAlmostEqual(sum(r["token_share"] for r in roles.values()), 1, places=3)
        self.assertEqual([r["key"] for r in self.summ["by_token_type"]], list(us.TOKEN_TYPES))
        self.assertIsNone(roles["fixer"]["cost_usd"])

    def test_since_filter(self):
        runs, _, _ = us.build(LINES, since="2026-12-03T12:00:00Z")
        self.assertEqual([r["issue"] for r in runs], [2, 3, 4])

    def test_deterministic_and_cli(self):
        a = us.render(*us.build(LINES))
        self.assertEqual(a, us.render(*us.build(list(reversed(LINES)))))
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "o.md")
            outs = []
            for _ in range(2):
                self.assertEqual(us.main(["--ledger", FIXTURE, "--out", out]), 0)
                with open(out, encoding="utf-8") as f:
                    outs.append(f.read())
            self.assertEqual(outs[0], outs[1])
            self.assertEqual(outs[0], a)


if __name__ == "__main__":
    unittest.main()
