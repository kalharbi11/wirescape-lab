# SPDX-License-Identifier: GPL-3.0-only
import os
import re
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import collect  # noqa: E402

ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-agent"}


def job(issue, role, cost, tokens, **kw):
    line = {"t": "2026-11-28T10:00:00Z", "kind": "job", "role": role, "issue": issue, "cost_usd": cost,
            "tokens": {"input": tokens, "output": 1, "cache_write": 0, "cache_read": 0}}
    line.update(kw)
    return line


LINES = [job(12, "builder", 1.0, 100, pr=40, peak_context=5000,
             by_model={"claude-sonnet": {"input": 100, "output": 1, "cost_usd": 1.0}}),
         job(12, "fixer", 0.5, 50, pr=40),
         job(13, "builder", 2.0, 10, limit={"hit": True, "kind": "weekly", "text": "hit | limit"}),
         {"t": "2026-11-28T11:00:00Z", "kind": "architect", "role": "architect", "reason": "batch",
          "num_turns": 30, "tokens": {"input": 7}, "cost_usd": 3.0},
         {"t": "2026-11-28T11:00:00Z", "kind": "tick", "ops": []}]


class FakeGitHub:
    repo = "o/r"

    def get(self, path, **params):
        return {"/repos/{repo}/pulls/40": {"created_at": "a", "merged_at": "2026-11-28T12:00:00Z",
                                           "head": {"sha": "f" * 40}}}[path]

    def get_all(self, path, **params):
        if path.endswith("/pulls/40/commits"):
            return [{"sha": "a" * 40, "parents": [{}]}, {"sha": "b" * 40, "parents": [{}, {}]}]
        if path.endswith("/comments"):
            return [{"user": {"login": "lab-agent[bot]"}, "body": "Approved for merge bbbbbbb", "created_at": "t1"},
                    {"user": {"login": "x"}, "body": "Approved for merge bbbbbbb", "created_at": "t2"}]
        if path.endswith("/statuses"):
            return [{"context": "lab/verdict", "state": "success", "created_at": "t3"}, {"context": "other"}]
        if path.endswith("/actions/runs"):
            return [{"name": "Lab CI", "conclusion": "success", "run_started_at": "2026-11-28T10:00:00Z",
                     "updated_at": "2026-11-28T10:05:00Z"}]
        raise AssertionError(path)


class CollectTest(unittest.TestCase):
    def test_totals_and_numbers(self):
        self.assertEqual(collect.task_numbers(LINES), [12, 13])
        tokens, cost = collect.task_totals(LINES, 12)
        self.assertEqual(tokens, {"input": 150, "output": 2, "cache_write": 0, "cache_read": 0})
        self.assertEqual(cost, {"builder": 1.0, "fixer": 0.5})

    @mock.patch.dict(os.environ, ENV)
    def test_collect_pr(self):
        pr = collect.collect_pr(FakeGitHub(), 40)
        self.assertEqual(pr["branch_updates"], 1)
        self.assertEqual(pr["approvals"], ["t1"])
        self.assertEqual(len(pr["verdicts"]), 2)
        self.assertEqual(pr["ci_runs"]["Lab CI"]["count"], 2)
        self.assertEqual(pr["ci_runs"]["Lab CI"]["seconds"], [300, 300])

    def test_summarise(self):
        tasks = {"12": {"title": "Do x", "tier": "light", "merge": "lead", "attempts": 1, "fix_rounds": 1,
                        "tokens": {"input": 150, "output": 2, "cache_write": 0, "cache_read": 0},
                        "cost_by_role": {"builder": 1.0, "fixer": 0.5},
                        "prs": {"40": {"merged": "2026-11-28T12:00:00Z"}}},
                 "13": {"title": None, "tier": None, "merge": None, "attempts": 1, "fix_rounds": 0,
                        "tokens": dict.fromkeys(collect.TOKEN_TYPES, 0), "cost_by_role": {}, "prs": {}}}
        md = collect.summarise(LINES, tasks)
        for text in ("## Per task", "| #12 | Do x | light | lead | 1 | 1 | 152 | 2 | 1.50 | 2026-11-28T12:00:00Z |",
                     "| builder | 2 | 112 | 3.00 |", "| claude-sonnet | 101 | 1.00 |",
                     "Averages per merged PR (1): 152 tokens (CLI cost estimate $1.50, not used", "Largest peak context: 5000",
                     "hit / limit", "| 2026-11-28T11:00:00Z | architect | batch | 30 | 7 | 3.00 |"):
            self.assertIn(text, md)
        self.assertIn("| 4 | 170 | 167 | 3 | 0 | 0 | 6.50 |", md)  # totals over job and architect lines



class LedgerPagingTest(unittest.TestCase):
    """The ledger outgrows the 1000-item default: its newest lines must still be read."""

    @mock.patch.dict(os.environ, ENV)
    def test_ledger_read_goes_past_1000_comments(self):
        import gh as ghmod
        import ledger
        pages = 15

        def request(self, method, url):
            m = re.search(r"[?&]page=(\d+)", url)
            k = int(m.group(1)) if m else 1
            body = [{"id": (k - 1) * 100 + i, "user": {"login": "lab-agent[bot]"}, "created_at": "t",
                     "body": '```json\n{"kind": "job"}\n```'} for i in range(100)]
            link = f'<https://api.github.com/x?page={k + 1}>; rel="next"' if k < pages else ""
            return body, {"Link": link}

        with mock.patch.object(ghmod.GitHub, "_request", request):
            g = ghmod.GitHub(token="", repo="o/r")
            with self.assertRaises(ghmod.TruncatedRead):
                g.get_all("/x")
            self.assertEqual(len(g.get_all("/x", truncate=True)), 1000)
            self.assertEqual(len(ledger.read(g)), pages * 100)

if __name__ == "__main__":
    unittest.main()
