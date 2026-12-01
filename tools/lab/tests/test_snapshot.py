# SPDX-License-Identifier: GPL-3.0-only
"""snapshot.summarize / render_markdown on fixtures: no network."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import snapshot  # noqa: E402
from helpers import NOW, block_body, cfg, t  # noqa: E402

HEAD = "abcdef1" + "0" * 33
OLD = "1234567" + "0" * 33


def issue(n, labels, paths="engine/a/**", author="owner", **kw):
    return {"number": n, "title": f"task {n}", "body": block_body(paths=paths),
            "labels": labels, "author": author, "updated_at": t(60), "is_pr": False, "label_since": {}, **kw}


def pr(n=1, comments=(), verdict="success", author="owner", pushed=30):
    return {"number": n, "title": f"pr {n}", "body": "Closes #10", "author": author, "head_sha": HEAD, "draft": False,
            "labels": [], "comments": list(comments), "head_pushed_at": t(pushed), "verdict": {"state": verdict}}


def cm(body, ago=10, author="owner"):
    return {"author": author, "body": body, "created_at": t(ago)}


class SnapshotTests(unittest.TestCase):
    def setUp(self):
        p = mock.patch.dict(os.environ, {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"})
        p.start()
        self.addCleanup(p.stop)

    def run_s(self, **raw):
        return snapshot.summarize({"issues": [], "prs": [], "runs": [], "codex_line": "", **raw}, cfg(), NOW)

    def review(self, *comments):
        return self.run_s(prs=[pr(comments=comments)])["prs"][0]["review"]

    def test_untrusted_authors_dropped(self):
        s = self.run_s(issues=[issue(1, ["status/ready"]), issue(2, ["status/ready"], author="stranger"),
                               issue(3, ["needs/lead"], author="stranger")],
                       prs=[pr(5), pr(6, author="stranger")])
        self.assertEqual([x["number"] for x in s["tasks"]], [1])
        self.assertEqual(s["needs"], [])
        self.assertEqual([x["number"] for x in s["prs"]], [5])

    def test_trusted_app_bot_is_kept(self):
        s = self.run_s(issues=[issue(1, ["status/ready"], author="lab-app[bot]")])
        self.assertEqual(len(s["tasks"]), 1)

    def test_review_states_at_head(self):
        self.assertEqual(self.review(), "none")
        self.assertEqual(self.review(cm("Reviewed abcdef1: ok")), "reviewed ok")
        self.assertEqual(self.review(cm("Changes requested: fix x")), "changes requested")
        self.assertEqual(self.review(cm("Reviewed abcdef1", 20), cm("Approved for merge abcdef1", 10)), "approved")

    def test_old_head_comments_ignored(self):
        self.assertEqual(self.review(cm("Reviewed 1234567"), cm("Approved for merge 1234567")), "none")
        self.assertEqual(self.review(cm("Changes requested: old", ago=60)), "none")  # before the head push (30m ago)

    def test_untrusted_comment_ignored(self):
        self.assertEqual(self.review(cm("Approved for merge abcdef1", author="stranger")), "none")

    def test_needs_age(self):
        i = issue(4, ["needs/architect"], label_since={"needs/architect": t(180)})
        j = issue(5, ["needs/lead"])  # no timeline: falls back to updated_at (60m)
        s = self.run_s(issues=[j, i])
        self.assertEqual([(n["number"], n["age_min"]) for n in s["needs"]], [(4, 180.0), (5, 60.0)])

    def test_overlap_vs_dispatchable(self):
        s = self.run_s(issues=[issue(10, ["status/in-progress"], "modules/m/**"),
                               issue(11, ["status/ready"], "modules/m/x.py"),
                               issue(12, ["status/ready"], "engine/b/**"),
                               issue(13, ["status/queued"], "modules/m/y.py")])
        self.assertEqual(s["queue"], {"ready_dispatchable": 1, "ready_blocked_by_overlap": 1})
        self.assertEqual(s["counts"]["status/queued"], 1)

    def test_open_pr_task_counts_as_busy(self):
        s = self.run_s(issues=[issue(10, ["status/review"], "modules/m/**"), issue(11, ["status/ready"], "modules/m/x.py")],
                       prs=[pr(1)])
        self.assertEqual(s["queue"]["ready_blocked_by_overlap"], 1)

    def test_jobs_in_flight(self):
        runs = [{"workflow": "agent-build.yml", "display_title": "build #1", "status": "in_progress", "created_at": t(5)},
                {"workflow": "agent-build.yml", "display_title": "build #2", "status": "completed", "created_at": t(50)}]
        self.assertEqual(len(self.run_s(runs=runs)["jobs_in_flight"]), 1)

    def test_codex_presence(self):
        self.assertEqual(self.run_s()["codex"]["presence"], "offline")
        self.assertEqual(self.run_s(codex_line="no markers here")["codex"]["presence"], "offline")
        self.assertEqual(self.run_s(codex_line=f"codex: state=online; last_seen={t(3)}")["codex"]["presence"], "online")
        self.assertEqual(self.run_s(codex_line=f"codex: state=online; last_seen={t(300)}")["codex"]["presence"], "offline")

    def test_markdown_short_and_overflow(self):
        small = snapshot.render_markdown(self.run_s(issues=[issue(1, ["status/ready"])]))
        self.assertLess(len(small.splitlines()), 120)
        many = [issue(100 + k, ["status/ready", "needs/lead"], f"engine/p{k}/**") for k in range(200)]
        md = snapshot.render_markdown(self.run_s(issues=many))
        self.assertLessEqual(len(md.splitlines()), 120)
        self.assertIn("omitted", md)
        self.assertIn("- … 175 omitted", md)  # 200 needs, 25 shown
        forced = snapshot.render_markdown(self.run_s(issues=many), max_lines=15)
        self.assertEqual(len(forced.splitlines()), 15)
        self.assertRegex(forced.splitlines()[-1], r"… \d+ lines omitted")


if __name__ == "__main__":
    unittest.main()
