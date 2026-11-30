# SPDX-License-Identifier: GPL-3.0-only
"""lead_scout.digest() is pure: a snapshot in, Markdown out (A177)."""
import json
import os
import sys
import unittest
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
import lead_scout  # noqa: E402

NOW = datetime(2026, 11, 30, 22, 0, tzinfo=timezone.utc)
CFG = {"queue_low": 18, "slots": 6}


def t(minutes_ago: float) -> str:
    return (NOW - timedelta(minutes=minutes_ago)).strftime("%Y-%m-%dT%H:%M:%SZ")


def issue(n, *labels, title="task", **kw):
    return dict({"number": n, "title": title, "labels": [{"name": x} for x in labels], "updated_at": t(10)}, **kw)


def board(last_tick_ago=1, prs=""):
    state = {"last_tick": t(last_tick_ago), "flags": {"queue_exhausted": False}, "day": {"architect_runs": 3}}
    return f"## Agents board\n### Pull requests\n{prs}\n### Ready: 0\n<!-- lab-state\n{json.dumps(state)}\n-->"


class DigestTest(unittest.TestCase):
    def run_digest(self, **snap):
        base = {"board_body": board(), "board_labels": [], "codex_body": "last_seen: never   state: offline",
                "issues": [], "pr_issues": [], "pulls": [], "main_runs": [], "handoff_asks": [], "side": {},
                "tasks_md": ""}
        base.update(snap)
        return lead_scout.digest(base, NOW, CFG)

    def test_low_queue_is_flagged_with_the_gap(self):
        out = self.run_digest(issues=[issue(1, "status/ready"), issue(2, "status/queued")])
        self.assertIn("1 ready, 1 queued", out)
        self.assertIn("LOW by 16", out)

    def test_full_queue_is_not_flagged(self):
        out = self.run_digest(issues=[issue(n, "status/queued") for n in range(18)])
        self.assertNotIn("LOW by", out)

    def test_stale_tick(self):
        self.assertIn("STALE", self.run_digest(board_body=board(last_tick_ago=45)))
        self.assertNotIn("STALE", self.run_digest(board_body=board(last_tick_ago=5)))

    def test_lead_items_come_first(self):
        out = self.run_digest(issues=[issue(5, "status/blocked"), issue(6, "needs/lead", "status/blocked")])
        do_now = out.split("## Do now (lead)")[1].split("##")[0]
        self.assertLess(do_now.index("#6"), do_now.index("#5"))
        self.assertIn("blocked with no needs/* #5", do_now)
        self.assertNotIn("blocked with no needs/* #6", do_now)

    def test_expired_claim(self):
        live = issue(7, "status/in-progress", _claim={"who": "builder/claude", "expires": t(-30)})
        dead = issue(8, "status/in-progress", _claim={"who": "builder/codex", "expires": t(20)})
        out = self.run_digest(issues=[live, dead])
        self.assertIn("expired claim #8", out)
        self.assertNotIn("expired claim #7", out)

    def test_stuck_board_prs_only(self):
        prs = ("- #10 A: failure; next: fixer done, no new head\n"
               "- #11 B: pending; next: wait for the verdict\n"
               "- #12 C: success; next: lead: fix rounds used up")
        out = self.run_digest(board_body=board(prs=prs))
        self.assertIn("PR #10", out)
        self.assertNotIn("PR #11", out)
        self.assertIn("PR #12", out)

    def test_red_main_and_handoff_asks(self):
        runs = [{"name": "Lab CI", "conclusion": "success"},
                {"name": "Cortex-M7", "conclusion": "failure", "head_sha": "65273e8aa", "created_at": t(40), "html_url": "u"}]
        asks = [{"number": 9, "line": "**Needs lead:** paths miss tools/x.py"}]
        out = self.run_digest(main_runs=runs, handoff_asks=asks)
        self.assertIn("main is red: Cortex-M7", out)
        self.assertNotIn("main is red: Lab CI", out)
        self.assertIn("builder asks the lead on #9", out)

    def test_architect_inbox_marks_triaged(self):
        out = self.run_digest(issues=[issue(20, "needs/architect", _triaged=True), issue(21, "needs/architect")])
        inbox = out.split("## Architect inbox")[1].split("##")[0]
        self.assertIn("#20", inbox)
        self.assertIn("[Codex triage posted]", inbox)
        self.assertIn("#21", inbox)

    def test_side_repos(self):
        side = {"kalharbi11/wirescape-test": {"items": [issue(3, "agent/blocked"), issue(4, "docs")],
                                               "pulls": [{"number": 40, "title": "old", "updated_at": t(3000)}],
                                               "main_runs": []}}
        out = self.run_digest(side=side)
        self.assertIn("wirescape-test #3", out)
        self.assertNotIn("wirescape-test #4", out)
        self.assertIn("PR #40 idle", out)

    def test_next_rows_from_tasks(self):
        md = "| row |\n**Next (after batch 3):** S-5; Q-4 split.\n"
        self.assertIn("S-5; Q-4 split", self.run_digest(tasks_md=md))

    def test_board_parsing_ignores_other_sections(self):
        body = "### Queued: 1\n- #1 x: y; next: lead: z\n### Pull requests\n- #2 t: failure; next: lead: q\n### Blocked\n"
        self.assertEqual([p["number"] for p in lead_scout.board_prs(body)], [2])


if __name__ == "__main__":
    unittest.main()
