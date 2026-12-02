# SPDX-License-Identifier: GPL-3.0-only
"""snapshot.summarize / render_markdown on fixtures: no network."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import snapshot  # noqa: E402
import helpers  # noqa: E402
from helpers import NOW, block_body, cfg, t  # noqa: E402
import gh as ghmod  # noqa: E402

HEAD = "abcdef1" + "0" * 33
OLD = "1234567" + "0" * 33


def issue(n, labels, paths="engine/a/**", author="owner", **kw):
    return {"number": n, "title": f"task {n}", "body": block_body(paths=paths),
            "labels": labels, "author": author, "updated_at": t(60), "is_pr": False, "label_since": {}, **kw}


def pr(n=1, comments=(), verdict="success", author="owner", pushed=30, labels=(), **kw):
    return {"number": n, "title": f"pr {n}", "body": "Closes #10", "author": author, "head_sha": HEAD, "draft": False,
            "labels": list(labels), "comments": list(comments), "head_pushed_at": t(pushed), "verdict": {"state": verdict}, **kw}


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

    def one(self, key, **raw):
        return self.run_s(**raw)[key][0]

    def test_pending_verdict_waiting_then_stale(self):
        p = self.one("prs", prs=[pr(verdict="pending", pushed=30)])
        self.assertEqual((p["class"], p["role"]), ("waiting", None))
        p = self.one("prs", prs=[pr(verdict="pending", pushed=200)])
        self.assertEqual((p["class"], p["role"]), ("stale", "lead"))

    def test_live_fixer_is_waiting(self):
        runs = [{"workflow": "agent-build.yml", "display_title": "fix #10 pr 1", "status": "in_progress", "created_at": t(5)}]
        self.assertEqual(self.one("prs", prs=[pr(verdict="failure")], runs=runs)["class"], "waiting")
        self.assertEqual(self.one("prs", prs=[pr(verdict="failure")])["class"], "waiting")  # fix rounds left
        self.assertEqual(self.one("prs", prs=[pr(verdict="failure", labels=["fix-round/1", "fix-round/2"])])["class"], "actionable")

    def test_green_needs_architect_and_design_record_go_to_architect(self):
        s = self.run_s(prs=[pr(1, labels=["needs/architect"]), pr(2, files=["proposals/0034-x.md"]), pr(3, files=["engine/a.py"])])
        got = {p["number"]: (p["class"], p["role"]) for p in s["prs"]}
        self.assertEqual(got, {1: ("actionable", "architect"), 2: ("actionable", "architect"), 3: ("none", None)})
        self.assertEqual([(u["number"], u["role"]) for u in s["unlabelled"]], [(2, "architect")])

    def test_green_reviewed_merge_architect_goes_to_lead_and_is_unlabelled(self):
        body = block_body(merge="architect")
        s = self.run_s(issues=[{**issue(10, ["status/review"]), "body": body}], prs=[pr(comments=[cm("Reviewed abcdef1: ok")])])
        p = s["prs"][0]
        self.assertEqual((p["class"], p["role"]), ("actionable", "lead"))
        self.assertEqual([(u["number"], u["label"]) for u in s["unlabelled"]], [(1, "needs/lead")])
        s = self.run_s(issues=[{**issue(10, ["status/review"]), "body": body}],
                       prs=[pr(labels=["needs/lead"], comments=[cm("Reviewed abcdef1: ok")])])
        self.assertEqual(s["unlabelled"], [])
        s = self.run_s(issues=[{**issue(10, ["status/review"]), "body": body}],
                       prs=[pr(comments=[cm("Reviewed abcdef1: ok", 20), cm("Approved for merge abcdef1")])])
        self.assertEqual(s["prs"][0]["class"], "none")

    def test_expired_claim_and_failed_dispatch_are_stale(self):
        claim = lambda ago: cm(f"Claimed: builder/claude; {t(ago)}; expires {t(ago - 60)}", ago)  # noqa: E731
        live = issue(1, ["status/in-progress"], comments=[claim(30)])    # expires 30m in the future
        dead = issue(2, ["status/in-progress"], comments=[claim(200)])   # expired 140m ago
        fail = issue(3, ["status/ready"], comments=[cm("Released: dispatch failed; canceled claim x")])
        s = self.run_s(issues=[live, dead, fail])
        got = {x["number"]: (x["class"], x["role"]) for x in s["tasks"]}
        self.assertEqual(got, {1: ("none", None), 2: ("stale", "lead"), 3: ("stale", "lead")})

    def test_open_dependency_is_waiting(self):
        a = {**issue(1, ["status/ready"]), "body": block_body(depends="#2")}
        s = self.run_s(issues=[a, issue(2, ["status/ready"])])
        self.assertEqual({x["number"]: x["class"] for x in s["tasks"]}, {1: "waiting", 2: "none"})
        self.assertEqual(self.one("tasks", issues=[a])["class"], "none")  # #2 is not open

    def test_failed_section_shows_scan_failed_not_zero(self):
        s = self.run_s(scan={"issues": "failed: HTTP 502"})
        self.assertEqual(s["scan"], {"issues": "failed: HTTP 502"})
        md = snapshot.render_markdown(s)
        self.assertEqual(md.splitlines()[0], "Scan failed: issues")
        self.assertIn("unknown", md)
        self.assertNotIn("0 ready", md)
        self.assertNotIn("Scan failed", snapshot.render_markdown(self.run_s()))

    def test_fetch_records_failed_section(self):
        class G:
            def get(self, path, **kw):
                if "/issues/" in path:
                    return {"body": "codex: x"}
                raise ghmod.GitHubError(503, "down")

            def get_all(self, path, **kw):
                raise ghmod.GitHubError(500, "boom")
        raw = snapshot.fetch(G(), cfg())
        self.assertEqual(raw["issues"], [])
        self.assertEqual(raw["scan"], {"issues": "failed: HTTP 500", "prs": "failed: HTTP 500", "runs": "failed: HTTP 503"})

    def test_live_fixer_beats_stale_pending_verdict(self):
        runs = [{"workflow": "agent-build.yml", "display_title": "fix #10 pr 1", "status": "in_progress", "created_at": t(5)}]
        p = self.one("prs", prs=[pr(verdict="pending", pushed=200)], runs=runs)
        self.assertEqual((p["class"], p["role"]), ("waiting", None))

    def test_fetch_reads_ready_timeline_and_dispatch_failure_is_stale(self):
        class G:
            def get(self, path, **kw):
                return {"body": "codex: x"}

            def get_all(self, path, **kw):
                if path.endswith("/issues"):
                    return [{"number": 3, "title": "t", "body": block_body(), "labels": [{"name": "status/ready"}],
                             "user": {"login": "owner"}, "updated_at": t(60)}]
                if path.endswith("/issues/3/timeline"):
                    return [{"event": "commented", "user": {"login": "owner"}, "created_at": t(5),
                             "body": "Released: dispatch failed; canceled claim x"}]
                return []
        raw = snapshot.fetch(G(), cfg())
        self.assertEqual(raw["issues"][0]["comments"][0]["body"][:9], "Released:")
        self.assertEqual(snapshot.summarize(raw, cfg(), NOW)["tasks"][0]["class"], "stale")

    def test_failed_prs_and_runs_are_unknown_not_empty(self):
        s = self.run_s(issues=[issue(1, ["status/ready"])], scan={"prs": "failed: HTTP 502", "runs": "failed: HTTP 500"})
        md = snapshot.render_markdown(s)
        self.assertEqual(md.splitlines()[0], "Scan failed: prs, runs")
        self.assertIn("## Pull requests\n- unknown", md)
        self.assertIn("## Jobs in flight\n- unknown", md)
        self.assertIn("- Jobs in flight: unknown", md)

    def test_differences_skips_failed_sections(self):
        old = self.old([helpers.issue(1), helpers.issue(2)],
                       [helpers.pr(5, 10, head=OLD, labels=["needs/lead"], verdict={"state": "pending"}, author="owner")])
        s = self.run_s(issues=[issue(1, ["status/ready"])], scan={"prs": "failed: HTTP 502"})
        text = "\n".join(snapshot.differences(s, old))
        self.assertIn("issue #2: open only in old", text)
        self.assertNotIn("pr #5", text)
        self.assertNotIn("#5", text)
        s = self.run_s(prs=[pr(5, labels=["needs/lead"])], scan={"issues": "failed: HTTP 502"})
        text = "\n".join(snapshot.differences(s, old))
        self.assertNotIn("issue #", text)
        self.assertIn("pr #5: head", text)

    def old(self, issues=(), prs=()):
        return helpers.snapshot(issues=issues, prs=prs)

    def test_differences_none_when_equal(self):
        s = self.run_s(issues=[issue(1, ["status/ready"]), issue(2, ["needs/lead"], author="stranger")],
                       prs=[pr(5, labels=["needs/lead"])])
        old = self.old([helpers.issue(1), helpers.issue(2, labels=["needs/lead"], author="stranger")],
                       [helpers.pr(5, 10, head=HEAD, labels=["needs/lead"], verdict={"state": "success"}, author="owner")])
        self.assertEqual(snapshot.differences(s, old), [])

    def test_differences_lists_label_head_and_verdict_changes(self):
        s = self.run_s(issues=[issue(1, ["status/ready"]), issue(3, ["status/ready"])],
                       prs=[pr(5, labels=["needs/lead"])])
        old = self.old([helpers.issue(1, labels=["needs/architect"]), helpers.issue(4)],
                       [helpers.pr(5, 10, head=OLD, verdict={"state": "pending"}, author="owner")])
        d = snapshot.differences(s, old)
        self.assertEqual(d, sorted(d))
        text = "\n".join(d)
        for want in ("issue #3: open only in new", "issue #4: open only in old", "issue #1: labels", "pr #5: head new abcdef1 old 1234567",
                     "pr #5: verdict new success old pending", "needs needs/architect #1: only in old", "needs needs/lead #5: only in new"):
            self.assertIn(want, text)


if __name__ == "__main__":
    unittest.main()
