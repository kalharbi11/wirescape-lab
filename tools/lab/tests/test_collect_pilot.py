# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import collect  # noqa: E402


def run(t, role, seen, by_model=None, **kw):
    line = {"t": t, "kind": "architect", "role": role, "seen": seen}
    if by_model is not None:
        line["by_model"] = by_model
    line.update(kw)
    return line


def toks(n):
    return {"tokens": {"input": n, "output": 0, "cache_write": 0, "cache_read": 0}}


def bm(model, n):
    return {model: {"input": n, "output": 0, "cache_write": 0, "cache_read": 0}}


START, END = "2026-12-02T00:00:00Z", "2026-12-03T00:00:00Z"


class PilotTest(unittest.TestCase):
    def test_resolved_and_handed_over(self):
        lines = [run("2026-12-02T01:00:00Z", "lead", ["1:a:", "2:b:needs/lead"], escalation="none"),
                 run("2026-12-02T02:00:00Z", "architect", ["2:b:needs/lead", "9:z:"])]
        md = collect.pilot_report(lines, START, END)
        self.assertIn("## Resolved by the Lead (1)\n\n#1", md)
        self.assertIn("## Handed over to the Architect (1)\n\n#2", md)

    def test_earliest_lead_sighting_decides_handover(self):
        lines = [run("2026-12-02T01:00:00Z", "lead", ["2:b:"]),
                 run("2026-12-02T02:00:00Z", "architect", ["2:b:"]),
                 run("2026-12-02T03:00:00Z", "lead", ["2:b:"])]
        md = collect.pilot_report(lines, START, END)
        self.assertIn("## Resolved by the Lead (0)", md)
        self.assertIn("## Handed over to the Architect (1)\n\n#2", md)

    def test_bad_pilot_time_exits_with_one_line(self):
        for bad in ("nonsense", f"{START},nonsense", ""):
            with self.assertRaises(SystemExit) as cm:
                collect.main(["--out", "unused", "--pilot", bad or ","])
            self.assertIn("--pilot", str(cm.exception.code))
            self.assertNotIn("\n", str(cm.exception.code))

    def test_tokens_split_per_item_by_model(self):
        lines = [run("2026-12-02T01:00:00Z", "lead", ["1:a:", "2:b:"], bm("haiku", 100)),
                 run("2026-12-02T02:00:00Z", "architect", ["3:c:"], bm("opus", 300))]
        md = collect.pilot_report(lines, START, END)
        self.assertIn("| haiku | 2 | 100 | 50 |", md)
        self.assertIn("| opus | 1 | 300 | 300 |", md)

    def test_architect_baseline_before_start(self):
        lines = [run("2026-11-28T01:00:00Z", "architect", ["5:a:"], bm("opus", 80)),
                 run("2026-11-20T01:00:00Z", "architect", ["6:a:"], bm("old", 999))]
        md = collect.pilot_report(lines, START, END)
        base = md.split("### Architect, 7 days before the start")[1].split("##")[0]
        self.assertIn("| opus | 1 | 80 | 80 |", base)
        self.assertNotIn("old", md)

    def test_unreported_tokens_print_not_reported(self):
        lines = [run("2026-12-02T01:00:00Z", "lead", ["1:a:"], {"haiku": {"input": None, "output": None}})]
        md = collect.pilot_report(lines, START, END)
        self.assertIn("| haiku | 1 | not reported | not reported |", md)

    def test_window_bounds(self):
        lines = [run("2026-12-01T23:59:59Z", "lead", ["1:a:"]),
                 run(START, "lead", ["2:a:"]),
                 run(END, "lead", ["3:a:"])]
        md = collect.pilot_report(lines, START, END)
        self.assertIn("## Resolved by the Lead (1)\n\n#2", md)
        self.assertNotIn("#1,", md)
        self.assertNotIn("#3", md)
        # an open end keeps later runs
        self.assertIn("#3", collect.pilot_report(lines, START, None))

    def test_main_without_pilot_writes_todays_files_only(self):
        gh = mock.Mock(repo="o/r")
        for pilot, expected in ((None, ["README.md", "ledger.jsonl", "summary.md", "tasks.json"]),
                                (f"{START},{END}", ["README.md", "ledger.jsonl", "pilot.md", "summary.md",
                                                    "tasks.json"])):
            with tempfile.TemporaryDirectory() as out, \
                    mock.patch.object(collect.ghmod, "GitHub", return_value=gh), \
                    mock.patch.object(collect.ledger, "read", return_value=[]):
                argv = ["--out", out] + (["--pilot", pilot] if pilot else [])
                self.assertEqual(collect.main(argv), 0)
                self.assertEqual(sorted(os.listdir(out)), expected)


if __name__ == "__main__":
    unittest.main()
