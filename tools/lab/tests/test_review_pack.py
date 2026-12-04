# SPDX-License-Identifier: GPL-3.0-only
"""WH3 (#1384; 0037 §6): review_pack.py, the broad pack of the Architect's scheduled full review.

Each section is built from data the pack already has or reads once; a read that failed is said to be unknown,
never shown as an empty list, and nothing raises."""
import os
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import gh as ghmod  # noqa: E402
import review_pack as rp  # noqa: E402

NOW = datetime(2026, 12, 4, 17, 0, tzinfo=timezone.utc)  # 12:00 ET
ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}


def block(paths="engine/a/**", merge="lead", depends="none", release="auto", runner="any"):
    return (f"Do it.\n\n## Task block\n```\npaths: {paths}\neffort: standard\nmerge: {merge}\ndepends: {depends}\n"
            f"release: {release}\nrunner: {runner}\n```\n")


def raw(n, *labels, body="", pr=False, author="owner", created="2026-12-04T10:00:00Z", title=None):
    d = {"number": n, "title": title or f"T{n}", "body": body, "labels": [{"name": x} for x in labels],
         "user": {"login": author}, "created_at": created}
    if pr:
        d["pull_request"] = {}
    return d


def merged(n, ref, merged_at, created, body=""):
    return {"number": n, "head": {"ref": ref}, "merged_at": merged_at, "created_at": created, "body": body}


@mock.patch.dict(os.environ, ENV)
class PureTest(unittest.TestCase):
    def test_merges_per_day_by_class_and_open_to_merge_times(self):
        prs = [merged(1, "task/10-a", "2026-12-04T15:00:00Z", "2026-12-04T13:00:00Z", "Closes #10"),
               merged(2, "task/11-b", "2026-12-04T05:00:00Z", "2026-12-04T04:00:00Z", "Closes #11"),  # 00:00 ET
               merged(3, "architect/run-9", "2026-12-03T20:00:00Z", "2026-12-03T19:50:00Z"),
               merged(4, "cloud/x", "2026-12-03T03:00:00Z", "2026-12-02T03:00:00Z"),  # 2026-12-02 22:00 ET
               merged(5, "task/12-c", None, "2026-12-03T03:00:00Z", "Closes #12"),  # closed, not merged
               merged(6, "task/13-d", "2026-11-20T03:00:00Z", "2026-11-20T01:00:00Z", "Closes #13")]  # too old
        got = rp.merge_stats(prs, {10: "lead", 11: "architect"}, NOW)
        self.assertEqual(got["days"]["2026-12-04"], {"lead": 1, "architect": 1})
        self.assertEqual(got["days"]["2026-12-03"], {"run report": 1})
        self.assertEqual(got["days"]["2026-12-02"], {"other": 1})
        self.assertEqual(sorted(got["days"]),
                         [f"2026-11-{d}" for d in range(28, 31)] + [f"2026-12-0{d}" for d in range(1, 5)])
        self.assertEqual(got["minutes"]["lead"], [120.0])
        self.assertEqual(got["minutes"]["other"], [1440.0])
        text = "\n".join(rp.render_merges(got))
        self.assertIn("| 2026-12-04 | 1 | 1 | 0 | 0 |", text)
        self.assertIn("other: 1 merges, median 24 h 0 min", text)

    def test_unknown_class_when_the_task_was_not_read(self):
        got = rp.merge_stats([merged(1, "task/10-a", "2026-12-04T15:00:00Z", "2026-12-04T13:00:00Z", "Closes #10")],
                             {}, NOW)
        self.assertEqual(got["days"]["2026-12-04"], {"unknown": 1})

    def test_queue_says_why_each_item_cannot_start(self):
        issues = [raw(20, "status/queued", body=block(depends="#21")),
                  raw(21, "status/queued", body=block(paths="x/**", release="owner")),
                  raw(22, "status/queued", body=block(paths="y/**", release="architect")),
                  raw(23, "status/ready", body=block(paths="engine/a/b/**")),
                  raw(24, "status/in-progress", body=block(paths="engine/a/**")),
                  raw(25, "status/ready", body=block(paths="z/**", runner="local")),
                  raw(26, "status/ready", "needs/owner", body=block(paths="w/**")),
                  raw(27, "status/ready", body=block(paths="v/**")),
                  raw(28, "status/queued", body="no block"),
                  raw(29, "status/review", body=block(paths="u/**")),
                  raw(40, pr=True, body="Closes #29"),
                  raw(30, "status/ready", body=block(paths="t/**"), author="stranger")]
        rows = {r["number"]: r["why"] for r in rp.queue_rows(issues)}
        self.assertEqual(rows[20], "waits for #21")
        self.assertEqual(rows[21], "`release: owner`: the owner releases it")
        self.assertEqual(rows[22], "`release: architect`: the Architect releases it")
        self.assertEqual(rows[23], "its paths overlap #24 (SR16)")
        self.assertEqual(rows[24], "in progress")
        self.assertEqual(rows[25], "`runner: local`: not a hosted builder task")
        self.assertEqual(rows[26], "waits for the owner (`needs/owner`)")
        self.assertEqual(rows[27], "ready: waits for a free builder slot")
        self.assertEqual(rows[28], "invalid task block")
        self.assertEqual(rows[29], "in review: PR #40")
        self.assertNotIn(30, rows)  # untrusted author: not a task

    def test_runs_per_role_with_outcomes_in_24_h(self):
        lines = [{"kind": "job", "role": "builder", "outcome": "done", "t": "2026-12-04T16:00:00Z"},
                 {"kind": "job", "role": "builder", "outcome": "error", "t": "2026-12-04T10:00:00Z"},
                 {"kind": "job", "role": "fixer", "outcome": "done", "t": "2026-12-03T10:00:00Z"},  # too old
                 {"kind": "architect", "role": "lead", "outcome": "ok", "t": "2026-12-04T16:30:00Z"},
                 {"kind": "tick", "t": "2026-12-04T16:30:00Z"}]
        self.assertEqual(rp.role_counts(lines, NOW), {"builder": {"done": 1, "error": 1}, "lead": {"ok": 1}})
        self.assertIn("- builder: 2 (done 1, error 1)", rp.render_runs(rp.role_counts(lines, NOW)))

    def test_loop_items_from_health_and_bursts(self):
        h = {"state": "degraded", "incidents": [
            {"key": "loop:lead", "sign": "loop", "severity": "moderate", "items": [50, 51],
             "detail": "lead ran 9 times"},
            {"key": "idle", "sign": "idle", "severity": "weak", "items": [], "detail": "x"}]}
        lines = [{"kind": "architect", "role": "architect", "t": f"2026-12-04T16:{m:02d}:00Z"} for m in (0, 10, 20, 30)]
        text = "\n".join(rp.render_loops(h, lines, NOW))
        self.assertIn("#50, #51", text)
        self.assertIn("lead ran 9 times", text)
        self.assertIn("architect ran 4 times in the last 2 h", text)
        self.assertEqual(rp.render_loops({}, [], NOW), ["- none seen"])

    def test_red_signatures_group_the_cache(self):
        h = {"red_cache": {"1:1": {"job": "must-pass", "line": "OWNER_LOGIN not set"},
                           "2:1": {"job": "must-pass", "line": "OWNER_LOGIN not set"},
                           "3:1": {"job": "build", "line": "error: x"}},
             "incidents": [{"key": "shared-red:ab", "sign": "shared-red", "severity": "critical", "items": [1, 2],
                            "detail": "Lab CI / must-pass: OWNER_LOGIN not set"}]}
        text = "\n".join(rp.render_reds(h))
        self.assertIn("- 2 runs: must-pass: OWNER_LOGIN not set", text)
        self.assertLess(text.index("must-pass"), text.index("build"))
        self.assertIn("#1, #2", text)
        self.assertEqual(rp.render_reds({}), ["- none read"])

    def test_owner_waits_with_age(self):
        issues = [raw(60, "needs/owner"), raw(61, "needs/owner", pr=True), raw(62, "needs/lead")]
        text = "\n".join(rp.render_owner_waits(issues, {60: "2026-12-04T05:00:00Z", 61: None}, NOW))
        self.assertIn("#60", text)
        self.assertIn("12 h 0 min", text)
        self.assertIn("#61", text)
        self.assertIn("unknown", text)
        self.assertNotIn("#62", text)

    def test_last_ten_rulings_with_overturn_conditions(self):
        rows = ["| A | Date | Subject | Binds at | Status |", "|---|---|---|---|---|"]
        rows += [f"| A{n} | 2026-12-0{n % 9 + 1} | Ruling {n} text. Overturned by the owner asking for {n}. More. "
                 f"| x | live |" for n in range(230, 244)]
        rows.append("| A244 | 2026-12-04 | No condition here. | x | live |")
        got = rp.rulings("\n".join(rows))
        self.assertEqual([r["a"] for r in got], [f"A{n}" for n in range(235, 245)])
        self.assertEqual(got[0]["overturn"], "Overturned by the owner asking for 235.")
        self.assertEqual(got[-1]["overturn"], None)
        text = "\n".join(rp.render_rulings(got))
        self.assertIn("A244 (2026-12-04): No condition here.", text)
        self.assertIn("no overturn condition written", text)
        self.assertEqual(rp.render_rulings(None), ["- unknown (RULINGS.md not read)"])

    def test_not_filed_yet_section(self):
        text = ("# Tasks\n\n## Not filed yet (the Architect files these)\n| Item | Why it waits |\n|---|---|\n"
                "| W-7 | When the first real limit is hit |\n| X | `y` |\n\n## Tracks\n| a | b |\n")
        self.assertEqual(rp.not_filed(text), ["- W-7: When the first real limit is hit", "- X: `y`"])
        self.assertIsNone(rp.not_filed("# Tasks\n"))
        self.assertEqual(rp.render_not_filed(None), ["- unknown (no \"Not filed yet\" section read)"])

    def test_questions_are_the_seven_of_0037(self):
        self.assertEqual(len(rp.QUESTIONS), 7)
        self.assertTrue(rp.QUESTIONS[0].startswith("Is the project advancing toward the owner's priorities"))
        self.assertTrue(rp.QUESTIONS[-1].startswith("Is an owner decision really needed"))


class Fake:
    def __init__(self, fail=()):
        self.fail = set(fail)
        self.calls = []

    def _check(self, path):
        self.calls.append(path)
        for f in self.fail:
            if f in path:
                raise ghmod.GitHubError(502, "x")

    def get(self, path, **kw):
        self._check(path)
        if path.endswith("/pulls"):
            return [merged(1, "task/10-a", "2026-12-04T15:00:00Z", "2026-12-04T13:00:00Z", "Closes #10")]
        if path.endswith("/issues/10"):
            return raw(10, body=block(merge="architect"))
        raise AssertionError(path)

    def get_all(self, path, **kw):
        self._check(path)
        if path.endswith("/issues/1381/comments"):
            return [{"body": "Assessment: degraded.\nmore", "user": {"login": "lab-app[bot]"},
                     "created_at": "2026-12-04T16:00:00Z"},
                    {"body": "from a stranger", "user": {"login": "x"}, "created_at": "2026-12-04T16:10:00Z"}]
        if path.endswith("/timeline"):
            return [{"event": "labeled", "label": {"name": "needs/owner"}, "created_at": "2026-12-04T15:00:00Z"}]
        raise AssertionError(path)


@mock.patch.dict(os.environ, ENV)
class GatherTest(unittest.TestCase):
    def work(self, d):
        os.makedirs(os.path.join(d, "docs", "workflow"))
        with open(os.path.join(d, "docs", "workflow", "RULINGS.md"), "w") as f:
            f.write("| A243 | 2026-12-04 | Health. Overturned by the owner. | x | live |\n")
        with open(os.path.join(d, "docs", "workflow", "TASKS.md"), "w") as f:
            f.write("## Not filed yet\n| Item | Why |\n|---|---|\n| W-7 | later |\n")
        return d

    def build(self, gh, d, issues=None):
        state = {"health": {"state": "degraded", "since": "2026-12-04T15:00:00Z", "incidents": []}}
        cfg = {"health": {"issue": 1381}}
        issues = issues if issues is not None else [raw(1381, "health/degraded"), raw(60, "needs/owner"),
                                                    raw(20, "status/ready", body=block())]
        return rp.build(gh, cfg, state, issues, [], NOW, d)

    def test_every_section_is_written(self):
        with tempfile.TemporaryDirectory() as d:
            text = self.build(Fake(), self.work(d))
        for head in ("## Merges per day by class", "## Time from PR open to merge", "## Queue",
                     "## Runs per role in the last 24 h", "## LOOP items", "## CI red signatures",
                     "## Health history", "## Waiting for the owner", "## The last 10 rulings",
                     "## TASKS \"Not filed yet\""):
            self.assertIn(head, text)
        self.assertIn("| 2026-12-04 | 0 | 1 |", text)  # #10's block says merge: architect
        self.assertIn("Assessment: degraded.", text)
        self.assertNotIn("from a stranger", text)
        self.assertIn("#60", text)
        self.assertIn("- #60 T60: 2 h 0 min", text)  # needs/owner added at 15:00Z, two hours before NOW
        self.assertIn("A243 (2026-12-04)", text)
        self.assertIn("- W-7: later", text)
        self.assertIn("- #20 T20 (status/ready): ready: waits for a free builder slot", text)

    def test_failed_reads_are_unknown(self):
        with tempfile.TemporaryDirectory() as d:
            text = self.build(Fake(fail=("/pulls", "/comments", "/timeline")), d)  # no RULINGS.md or TASKS.md
        self.assertIn("unknown (the merged pull requests could not be read)", text)
        self.assertIn("unknown (the comments of #1381 could not be read)", text)
        self.assertIn("- #60 T60: age unknown", text)
        self.assertIn("unknown (RULINGS.md not read)", text)
        self.assertNotIn("- none\n", text.split("## Merges per day by class")[1].split("##")[0])

    def test_build_never_raises(self):
        with mock.patch.object(rp, "merge_stats", side_effect=KeyError("x")):
            with tempfile.TemporaryDirectory() as d:
                text = self.build(Fake(), d)
        self.assertIn("unknown (KeyError", text)


if __name__ == "__main__":
    unittest.main()
