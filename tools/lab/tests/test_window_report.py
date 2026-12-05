# SPDX-License-Identifier: GPL-3.0-only
"""A281: the `monitor: workflow` window report counts the ledger and sets it against 0040 §4."""
import os
import sys
import unittest
from datetime import datetime, timezone

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import window_report as wr  # noqa: E402

START = datetime(2026, 12, 6, 0, 0, tzinfo=timezone.utc)
END = datetime(2026, 12, 6, 3, 0, tzinfo=timezone.utc)


def job(t, role, model="claude-sonnet-5-5", outcome="ok", kind="architect", cost=0.5, **kw):
    return {"t": f"2026-12-06T{t}Z", "kind": kind, "role": role, "model": model, "outcome": outcome,
            "cost_usd": cost, **kw}


LINES = [
    job("00:10:00", "lead", actions={"comment": 1}),
    job("00:40:00", "lead", model="claude-opus-5-5", cost=2.0, actions={"approve": 1}),
    job("01:00:00", "builder", kind="job", outcome="pr_opened", issue=1, pr=11),
    job("01:20:00", "fixer", kind="job", outcome="no_commit", model="claude-haiku-5-5", cost=0.1),
    job("01:30:00", "fixer", kind="job", outcome="fix_pushed", cost=0.3),
    {"t": "2026-12-06T01:40:00Z", "kind": "tick", "ops": [
        {"op": "dispatch", "workflow": "agent-architect.yml", "role": "lead", "reason": "item", "model": "opus",
         "model_reason": "heavy", "wake": "fresh"},
        {"op": "dispatch", "workflow": "agent-build.yml", "mode": "fix", "reason": "review"},
        {"op": "update_branch", "pr": 11}, {"op": "update_branch", "pr": 11}, {"op": "merge", "pr": 12},
        {"op": "add_labels", "number": 11, "labels": ["needs/lead"]}]},
    job("03:10:00", "lead"),  # outside the window
]


class SummaryTest(unittest.TestCase):
    def setUp(self):
        self.md = wr.summarize(LINES, START, END, prs={11: {"status": "done"}},
                               board={"health": {"label": "stable"},
                                      "lead": {"last_dispatch": {"wake": "fresh", "model": "opus",
                                                                 "model_reason": "heavy"}},
                                      "content_head": {"11": {"head": "a", "seen": "b"}}})

    def test_counts_jobs_in_the_window_only(self):
        self.assertIn("| lead | 2 | 0.67 | sonnet 1, opus 1 | 2.50 | ok 2 |", self.md)
        self.assertIn("| **all** | 5 | 1.67 | | 3.40 | |", self.md)

    def test_lead_model_reasons_and_quiet_runs(self):
        self.assertIn("Runs 2; on Opus 1 ($2.00); only commented or did nothing 1 ($0.50).", self.md)
        self.assertIn("opus/heavy/fresh ×1", self.md)

    def test_builders_fixers_and_tick(self):
        self.assertIn("handoff status: done 1.", self.md)
        self.assertIn("pushed 1, pushed nothing 1, other 0.", self.md)
        self.assertIn("Fixer dispatches by reason: review 1.", self.md)
        self.assertIn("Branch updates 2 on 1 PRs (#11×2).", self.md)
        self.assertIn("Merges 1: #12.", self.md)
        self.assertIn("`needs/lead` added 1: #11.", self.md)

    def test_targets_and_board(self):
        self.assertIn("| lead | 2.92 | 1.04–1.67 | 0.67 | below |", self.md)
        self.assertIn("Health: stable. Lead last start: fresh, opus (heavy).", self.md)
        self.assertIn("carried merge-of-main head (A279): 1.", self.md)

    def test_empty_window_does_not_raise(self):
        self.assertIn("Runs 0", wr.summarize([], START, END))


if __name__ == "__main__":
    unittest.main()
