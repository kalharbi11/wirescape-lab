# SPDX-License-Identifier: GPL-3.0-only
import io
import os
import unittest
from contextlib import redirect_stdout
from unittest import mock

import helpers
from helpers import NOW, t

import stuck

BOARD = 855
SHA = "b" * 40
BOARD_BODY = ("## Agents board\n### Pull requests\n- #50 PR 50: failure; next: both fix rounds used\n"
              "### Ready: 1\n- #7 Task 7 (standard): waits for a slot\n\n<!-- lab-state\n{\"last_tick\": \"x\"}\n-->\n")


class Fake:
    repo = "o/r"

    def __init__(self, prs=(), tasks=(), runs=(), checks=None, comments=None, board_comments=()):
        self.prs, self.tasks, self.runs = list(prs), list(tasks), list(runs)
        self.checks, self.comments = checks or {}, comments or {}
        self.board_comments = list(board_comments)
        self.writes = []

    def get(self, path, **kw):
        if path.endswith(f"/issues/{BOARD}"):
            return {"body": BOARD_BODY}
        if "/workflows/agent-tick.yml/runs" in path:
            return {"workflow_runs": [{"created_at": t(4)}]}
        if "/workflows/" in path:
            return {"workflow_runs": [{"status": s, "display_title": d} for s, d in self.runs]
                    if "agent-build" in path else []}
        if "/status" in path:
            return {"statuses": [{"context": "lab/verdict", "state": self.verdict, "updated_at": t(200)}]}
        if "/git/commits/" in path:
            return {"committer": {"date": self.pushed}}
        raise AssertionError(path)

    verdict, pushed = "failure", t(100)

    def get_all(self, path, max_items=1000, truncate=False, **kw):
        if path.endswith("/pulls"):
            return [{"number": n, "body": f"Closes #{n}", "labels": [{"name": x} for x in ls],
                     "head": {"ref": f"task/{n}-x", "sha": SHA, "repo": {"full_name": "o/r"}}} for n, ls in self.prs]
        if path.endswith("/issues"):
            return [{"number": n, "labels": [{"name": "status/ready"}], "created_at": t(300)} for n in self.tasks]
        if path.endswith("/check-runs"):
            return self.checks.get("runs", [])
        if path.endswith("/timeline"):
            n = int(path.split("/")[-2])
            return [{"event": "commented", "user": {"login": "x"}, "body": "b", "created_at": ts}
                    for ts in self.comments.get(n, [])]
        if path.endswith(f"/issues/{BOARD}/comments"):
            return self.board_comments
        raise AssertionError(path)

    def post(self, path, body=None):
        self.writes.append(("POST", path, body))
        if path.endswith(f"/issues/{BOARD}/comments"):
            self.board_comments = [{"id": 99, "body": body["body"], "user": {"login": "lab-app[bot]"}}]

    def patch(self, path, body=None):
        self.writes.append(("PATCH", path, body))
        self.board_comments = [{"id": 99, "body": body["body"], "user": {"login": "lab-app[bot]"}}]

    def labels_posted(self):
        return [w for w in self.writes if w[1].endswith("/labels")]


ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}


def go(fake, mode="run", now=NOW):
    out = io.StringIO()
    with mock.patch.dict(os.environ, ENV), redirect_stdout(out):
        rc = stuck.main(["--mode", mode], gh=fake, now=now)
    return rc, out.getvalue()


class StuckTest(unittest.TestCase):
    def test_1280_review_arrives_listed_and_labelled_once(self):
        f = Fake(prs=[(50, [])], comments={50: [t(60)]})  # a review comment 60 min ago on the same head
        go(f)
        self.assertEqual(len(f.labels_posted()), 1)
        self.assertIn("Stuck 60 min: both fix rounds used. Signed: tick",
                      [w[2]["body"] for w in f.writes if w[1].endswith("/50/comments")])
        go(f)
        self.assertEqual(len(f.labels_posted()), 1)  # not twice on the next run

    def test_1325_red_rounds_used_main_moves_listed(self):
        f = Fake(prs=[(50, [])])
        rc, out = go(f, "dry-run")
        self.assertEqual(rc, 0)
        self.assertIn("#50 PR, 100 min: both fix rounds used", out)
        self.assertIn("Stuck (no job, no change for 45 min)", out)
        self.assertEqual(f.writes, [])  # dry-run writes nothing

    def test_ci_in_progress_not_listed(self):
        f = Fake(prs=[(50, [])], checks={"runs": [{"status": "in_progress"}]})
        _, out = go(f)
        self.assertIn("0 items", out)
        self.assertEqual(f.labels_posted(), [])

    def test_job_in_flight_not_listed(self):
        f = Fake(prs=[(50, [])], runs=[("in_progress", "fix #50 pr 50")])
        self.assertIn("0 items", go(f)[1])

    def test_existing_needs_label_listed_not_labelled(self):
        f = Fake(prs=[(50, ["needs/architect"])])
        _, out = go(f)
        self.assertIn("#50 PR", out)
        self.assertEqual(f.labels_posted(), [])

    def test_owner_reviews_green_waits_for_owner(self):
        f = Fake(prs=[(50, ["owner-reviews"])])
        f.verdict = "success"
        _, out = go(f)
        self.assertIn("waits for the owner", out)
        self.assertEqual(f.labels_posted(), [])

    def test_ready_task_listed_with_board_note(self):
        f = Fake(tasks=[7])
        _, out = go(f, "dry-run")
        self.assertIn("#7 task, 300 min: waits for a slot", out)

    def test_recent_change_not_listed(self):
        self.assertIn("0 items", go(Fake(prs=[(50, [])], comments={50: [t(5)]}))[1])

    def test_comment_edited_not_reposted(self):
        f = Fake(prs=[(50, [])])
        go(f)
        go(f)
        posts = [w for w in f.writes if w[0] == "POST" and w[1].endswith(f"/issues/{BOARD}/comments")]
        self.assertEqual(len(posts), 1)
        self.assertEqual(len([w for w in f.writes if w[0] == "PATCH"]), 1)
        self.assertTrue(f.board_comments[0]["body"].startswith("<!-- lab-stuck -->"))

    def test_exception_exits_zero(self):
        class Boom(Fake):
            def get(self, *a, **k):
                raise RuntimeError("boom")
        rc, out = go(Boom())
        self.assertEqual(rc, 0)
        self.assertIn("boom", out)

    def test_doctor_does_nothing(self):
        f = Fake(prs=[(50, [])])
        self.assertEqual(go(f, "doctor")[0], 0)
        self.assertEqual(f.writes, [])


if __name__ == "__main__":
    unittest.main()
