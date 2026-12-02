# SPDX-License-Identifier: GPL-3.0-only
import copy
import re
import unittest
import urllib.parse
from unittest import mock

from helpers import (APP, BOARD, HEAD, NOW, OWNER, apply_to_snapshot, block_body, cfg, comment, flight, green_status, issue,
                     labels_added, ops, pr, run, snapshot, t)
import tick

CODEX_ON = f"codex: state=online; last_seen={t(2)}"


def claim(n, attempt=1, engine="claude", minutes_ago=30, expires_in=90):
    return comment(f"Claimed: builder/{engine}; {t(minutes_ago)}; expires {t(-expires_in)}; "
                   f"branch: task/{n}-task-{n}; attempt: {attempt}", minutes_ago)


class Base(unittest.TestCase):
    def setUp(self):
        self.cfg = cfg()

    def decide(self, snap, **cfg_over):
        c = dict(self.cfg, **cfg_over)
        return tick.decide(snap, c, NOW)

    def dispatches(self, actions, workflow=tick.BUILD_WF):
        return [a["inputs"] for a in ops(actions, "dispatch") if a["workflow"] == workflow]


class PausedTest(Base):
    def test_paused_only_sets_statuses(self):
        snap = snapshot(issues=[issue(1), issue(2, "status/queued")], prs=[pr(10, 3)],
                        board_labels=["agents/paused"])
        snap["issues"].append(issue(3, "status/review"))
        actions, md, _ = self.decide(snap)
        self.assertEqual({a["op"] for a in actions}, {"set_status"})
        self.assertIn("PAUSED", md)


class DispatchableCountTest(Base):
    """WR-15b: ready `runner: local` tasks count only up to Codex's advertised slots."""

    def count(self, issues, line=CODEX_ON):
        d = tick._Decider(snapshot(issues=issues, codex_line=line), self.cfg, NOW)
        d.fold_ledger()
        return d.count_dispatchable()

    def local3(self):
        return [issue(n, paths=f"p{n}/**", runner="local") for n in (1, 2, 3)]

    def test_local_capped_at_advertised_slots(self):
        self.assertEqual(self.count(self.local3(), CODEX_ON + "   slots: 1"), 1)
        self.assertEqual(self.count(self.local3(), CODEX_ON + "   slots: 2"), 2)

    def test_local_in_progress_uses_slots(self):
        busy = issue(9, "status/in-progress", paths="z/**", runner="local", comments=[claim(9, minutes_ago=1)])
        # in-progress task counts 1; the ready local tasks add 0
        self.assertEqual(self.count(self.local3() + [busy], CODEX_ON + "   slots: 1"), 1)

    def test_missing_slots_field_is_one_slot(self):
        self.assertEqual(tick.codex_slots(CODEX_ON), 1)
        self.assertEqual(self.count(self.local3(), CODEX_ON), 1)

    def test_codex_offline_adds_no_local(self):
        off = f"codex: state=offline; last_seen={t(1)}   slots: 3"
        self.assertEqual(self.count(self.local3(), off), 0)

    def test_runner_any_unchanged(self):
        any_ = [issue(n, paths=f"q{n}/**") for n in (4, 5)]
        self.assertEqual(self.count(self.local3() + any_, CODEX_ON + "   slots: 1"), 3)
        self.assertEqual(self.count(any_, ""), 2)


class UnblockTest(Base):
    def test_auto_release(self):
        snap = snapshot(issues=[issue(5, "status/queued", depends="#4")], deps={"4": {"state": "closed",
                                                                                      "state_reason": "completed"}})
        actions, _, _ = self.decide(snap)
        self.assertIn({"op": "swap_status", "number": 5, "to": "status/ready"}, actions)
        self.assertIn({"op": "comment", "number": 5, "body": "Released: dependencies merged."}, actions)
        self.assertEqual(self.dispatches(actions), [])  # released tasks go next tick

    def test_open_dependency_waits(self):
        snap = snapshot(issues=[issue(4, "status/review"), issue(5, "status/queued", depends="#4")])
        actions, md, _ = self.decide(snap)
        self.assertNotIn(5, [a.get("number") for a in actions])
        self.assertIn("waits for #4", md)

    def test_architect_release(self):
        snap = snapshot(issues=[issue(5, "status/queued", release="architect")])
        actions, _, _ = self.decide(snap)
        self.assertEqual(labels_added(actions, 5), ["needs/architect"])
        self.assertFalse(ops(actions, "swap_status"))
        snap["issues"][0]["labels"].append("needs/architect")
        self.assertEqual(labels_added(self.decide(snap)[0], 5), [])  # once

    def test_owner_release(self):
        actions, _, _ = self.decide(snapshot(issues=[issue(5, "status/queued", release="owner")]))
        self.assertEqual(labels_added(actions, 5), ["needs/owner"])

    def test_not_planned_dependency(self):
        snap = snapshot(issues=[issue(5, "status/queued", depends="#4, #3")],
                        deps={"4": {"state": "closed", "state_reason": "not_planned"},
                              "3": {"state": "closed", "state_reason": "completed"}})
        actions, _, _ = self.decide(snap)
        self.assertEqual(labels_added(actions, 5), ["needs/lead"])
        self.assertIn("#4", [a for a in ops(actions, "comment") if a["number"] == 5][0]["body"])
        self.assertFalse(ops(actions, "swap_status"))

    def test_invalid_block(self):
        snap = snapshot(issues=[issue(5, "status/queued", body="no block")])
        actions, _, _ = self.decide(snap)
        self.assertEqual(labels_added(actions, 5), ["needs/lead"])
        self.assertIn("no task block", ops(actions, "comment")[0]["body"])

    def test_untrusted_ignored(self):
        snap = snapshot(issues=[issue(5, "status/queued", author="stranger"), issue(6, author="stranger")])
        actions, _, _ = self.decide(snap)
        self.assertFalse([a for a in actions if a.get("number") in (5, 6)])
        self.assertEqual(self.dispatches(actions), [])


class DispatchTest(Base):
    def test_order_and_slots(self):
        snap = snapshot(issues=[issue(1, paths="a/**"), issue(2, paths="b/**", order=100),
                                issue(3, paths="c/**", order=100), issue(4, paths="d/**")])
        actions, _, _ = self.decide(snap, slots=2)
        self.assertEqual([d["issue"] for d in self.dispatches(actions)], ["2", "3"])
        d = self.dispatches(actions)[0]
        self.assertEqual(d, {"issue": "2", "mode": "build", "tier": "standard", "attempt": "1", "pr": ""})
        claim_ = [a for a in ops(actions, "comment") if a["number"] == 2][0]["body"]
        self.assertTrue(claim_.startswith(f"Claimed: builder/claude; {tick.iso(NOW)}; expires "))
        self.assertIn("branch: task/2-task-2; attempt: 1", claim_)
        i = actions.index(ops(actions, "dispatch")[0])
        self.assertEqual([a["op"] for a in actions[i - 2:i + 1]], ["comment", "swap_status", "dispatch"])
        self.assertTrue(actions[i]["needs_prev"])

    def test_runs_in_flight_use_slots(self):
        snap = snapshot(issues=[issue(1, paths="a/**")], flight=[flight("build #7"), flight("fix #8 pr 9")])
        self.assertEqual(self.dispatches(self.decide(snap, slots=2)[0]), [])
        self.assertEqual(len(self.dispatches(self.decide(snap, slots=3)[0])), 1)

    def test_path_overlap_skip(self):
        snap = snapshot(issues=[issue(1, paths="engine/**", order=1), issue(2, paths="engine/a/x.cpp", order=2),
                                issue(3, "status/in-progress", paths="host/**", comments=[claim(3, minutes_ago=1)]),
                                issue(4, paths="host/a/**", order=3), issue(5, paths="apps/**", order=4)])
        actions, md, _ = self.decide(snap)
        self.assertEqual([d["issue"] for d in self.dispatches(actions)], ["1", "5"])
        self.assertIn("paths overlap", md)

    def test_runner_local_and_workflow_paths(self):
        snap = snapshot(issues=[issue(1, runner="local"),
                                issue(2, paths=".github/workflows/x.yml", merge="architect", effort="light")])
        actions, _, _ = self.decide(snap)
        self.assertEqual(self.dispatches(actions), [])
        self.assertEqual(labels_added(actions, 2), ["needs/architect"])

    def test_board_waiting_for_codex(self):
        snap = lambda line: snapshot(issues=[issue(1, runner="local"), issue(2, paths="a/**")],  # noqa: E731
                                     codex_line=line)
        _, md, _ = self.decide(snap(""), slots=0)
        self.assertIn("### Ready: 1", md)
        self.assertIn("### Waiting for Codex: 1", md)
        self.assertLess(md.index("### Waiting for Codex"), md.index("**Codex:**"))
        _, md, _ = self.decide(snap(CODEX_ON), slots=0)
        self.assertIn("### Ready: 2", md)
        self.assertNotIn("Waiting for Codex", md)

    def test_interrupted_first(self):
        st = {"cooldown": {"since": None, "interrupted": [9]}}
        snap = snapshot(issues=[issue(1, paths="a/**", order=1), issue(9, paths="b/**", order=900)], state=st)
        actions, _, new = self.decide(snap, slots=1)
        self.assertEqual([d["issue"] for d in self.dispatches(actions)], ["9"])
        self.assertEqual(new["cooldown"]["interrupted"], [])

    def test_attempt_two_tier_up_and_three_blocks(self):
        released = comment("Released: attempt 1 produced no PR.", 20)
        snap = snapshot(issues=[issue(1, comments=[claim(1, minutes_ago=60), released])])
        d = self.dispatches(self.decide(snap)[0])
        self.assertEqual((d[0]["attempt"], d[0]["tier"]), ("2", "heavy"))
        snap = snapshot(issues=[issue(1, comments=[claim(1, 1, minutes_ago=90), claim(1, 2, minutes_ago=60)])])
        actions, _, _ = self.decide(snap)
        self.assertEqual(self.dispatches(actions), [])
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/blocked"}, actions)
        self.assertIn("needs/lead", labels_added(actions, 1))
        reset = comment("Released: reset", 10, OWNER)
        snap = snapshot(issues=[issue(1, comments=[claim(1, minutes_ago=90), claim(1, 2, minutes_ago=60), reset])])
        self.assertEqual(self.dispatches(self.decide(snap)[0])[0]["attempt"], "1")

    def test_claim_released_by_a_claude_limit_is_not_an_attempt(self):
        limit = comment("Released: Claude limit (You've hit your limit · resets 3pm).", 20)
        snap = snapshot(issues=[issue(1, comments=[claim(1, minutes_ago=60), limit])])
        d = self.dispatches(self.decide(snap)[0])
        self.assertEqual((d[0]["attempt"], d[0]["tier"]), ("1", "standard"))
        # A failed attempt, then a limit on the second: still attempt 2, not blocked.
        released = comment("Released: attempt 1 produced no PR.", 50)
        snap = snapshot(issues=[issue(1, comments=[claim(1, minutes_ago=90), released, claim(1, 2, minutes_ago=40),
                                                   limit])])
        d = self.dispatches(self.decide(snap)[0])
        self.assertEqual((d[0]["attempt"], d[0]["tier"]), ("2", "heavy"))
        # The limit text from a Codex claim's release changes nothing for Claude.
        codex = comment("Claimed: builder/codex; x; expires y; branch: task/1-task-1", 30, OWNER)
        snap = snapshot(issues=[issue(1, comments=[claim(1, minutes_ago=90), codex, limit])])
        self.assertEqual(self.dispatches(self.decide(snap)[0])[0]["attempt"], "2")
        # Only max_attempts (2) limit releases are free: a third counts, a fourth blocks.
        many = [x for k in range(4) for x in (claim(1, 1, minutes_ago=100 - 20 * k),
                                               comment("Released: Claude limit (x).", 95 - 20 * k))]
        actions, _, _ = self.decide(snapshot(issues=[issue(1, comments=many)]))
        self.assertEqual(self.dispatches(actions), [])
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/blocked"}, actions)


class InProgressTest(Base):
    def test_claude_claim_without_pr_released_then_blocked(self):
        snap = snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, minutes_ago=30)])])
        actions, _, _ = self.decide(snap, slots=0)
        self.assertIn({"op": "comment", "number": 1, "body": "Released: attempt 1 produced no PR."}, actions)
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/ready"}, actions)
        snap = snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, minutes_ago=90),
                                                                         claim(1, 2, minutes_ago=30)])])
        actions, _, _ = self.decide(snap)
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/blocked"}, actions)
        self.assertIn("needs/lead", labels_added(actions, 1))

    def test_claude_claim_left_alone(self):
        for snap in (snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, minutes_ago=5)])]),
                     snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, minutes_ago=50)])],
                              flight=[flight("build #1 Task 1")])):
            self.assertFalse([a for a in self.decide(snap)[0] if a.get("number") == 1])

    def test_codex_claim_expiry(self):
        live = snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, engine="codex", expires_in=10)])])
        self.assertFalse([a for a in self.decide(live)[0] if a.get("number") == 1])
        dead = snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, engine="codex", expires_in=-1)])])
        actions, _, _ = self.decide(dead, slots=0)
        self.assertIn({"op": "comment", "number": 1, "body": "Released: Codex claim expired."}, actions)
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/ready"}, actions)


class VerdictForAnyBranchTest(Base):
    """lab/verdict becomes a required check, so every trusted PR needs one, but only task PRs are merged."""

    def test_owner_pr_gets_a_verdict_and_is_not_merged(self):
        mine = pr(20, None, ref="claude/some-branch", author=OWNER)
        actions, _, _ = self.decide(snapshot(prs=[mine]))
        self.assertEqual([a["state"] for a in ops(actions, "set_status")], ["success"])
        self.assertEqual(ops(actions, "merge"), [])
        self.assertEqual(ops(actions, "update_branch"), [])

    def test_failing_owner_pr_gets_a_red_verdict_and_no_fixer(self):
        mine = pr(20, None, ref="ccr-abc", author=OWNER, runs=[run(conclusion="failure")])
        actions, _, _ = self.decide(snapshot(prs=[mine]))
        self.assertEqual([a["state"] for a in ops(actions, "set_status")], ["failure"])
        self.assertEqual(self.dispatches(actions), [])
        self.assertEqual([a for a in ops(actions, "add_labels") if a["number"] == 20], [])

    def test_untrusted_pr_gets_nothing(self):
        theirs = pr(21, None, ref="patch-1", author="stranger")
        actions, _, _ = self.decide(snapshot(prs=[theirs]))
        self.assertEqual(ops(actions, "set_status"), [])

    def test_paused_still_posts_it(self):
        mine = pr(20, None, ref="claude/x", author=OWNER)
        actions, _, _ = self.decide(snapshot(prs=[mine], board_labels=["agents/paused"]))
        self.assertEqual(len(ops(actions, "set_status")), 1)


S7 = HEAD[:7]


def rcomment(body, minutes_ago, author=OWNER, cid=1):
    return {"id": cid, "author": author, "body": body, "created_at": t(minutes_ago)}


def review(state, minutes_ago, commit=HEAD, author=OWNER, body="", rid=1):
    return {"id": rid, "state": state, "author": author, "submitted_at": t(minutes_ago), "commit_id": commit,
            "body": body}


def other_pr(n=20, comments=(), reviews=(), since_minutes_ago=60, **kw):
    p = pr(n, None, ref="claude/x", author=OWNER, pushed_minutes_ago=since_minutes_ago, **kw)
    p["review_evidence"] = {"head_since": t(since_minutes_ago), "comments": list(comments), "reviews": list(reviews)}
    return p


class OtherPullRequestsTest(Base):
    def board(self, *prs, **kw):
        return self.decide(snapshot(prs=list(prs), **kw))[1]

    def line(self, md, n=20):
        return next(ln for ln in md.splitlines() if ln.startswith(f"- #{n} ") and "PR" in ln)

    def test_five_states(self):
        cases = [
            (other_pr(), "no review yet"),
            (other_pr(comments=[rcomment("looks fine so far", 10)]), "in review"),
            (other_pr(comments=[rcomment(f"Reviewed {S7}: changes requested", 10)]), "changes requested"),
            (other_pr(comments=[rcomment(f"Reviewed {S7}: ok", 10)]), "reviewed ok, waits for the owner"),
            (other_pr(comments=[rcomment(f"Reviewed {S7}: ok", 10)], runs=[run(conclusion="failure")]),
             "reviewed ok, verdict failure"),
        ]
        for p, want in cases:
            md = self.board(p)
            self.assertIn("### Other pull requests", md)
            self.assertTrue(self.line(md).endswith(want), (want, self.line(md)))
        self.assertIn("#20 PR 20: success; no review yet", self.board(cases[0][0]))

    def test_github_changes_requested_review(self):
        md = self.board(other_pr(reviews=[review("CHANGES_REQUESTED", 10)]))
        self.assertTrue(self.line(md).endswith("changes requested"))

    def test_changes_requested_comment_current_head_and_tracked_prompt(self):
        comment = rcomment("Changes requested: fix this", 10)
        self.assertTrue(self.line(self.board(other_pr(comments=[comment]))).endswith("changes requested"))
        tracked = pr(10, 1, verdict=green_status())
        tracked["review_evidence"] = {"head_since": t(60), "comments": [comment], "reviews": []}
        md = self.decide(snapshot(issues=[issue(1, status="status/review")], prs=[tracked]))[1]
        self.assertIn("next: changes requested, no merge", md)
        self.assertNotIn("next: merge", md)

    def test_changes_requested_comment_before_head_is_ignored(self):
        md = self.board(other_pr(comments=[rcomment("Changes requested: fix this", 90)]))
        self.assertTrue(self.line(md).endswith("no review yet"))

    def test_newer_reviewed_ok_overrides_changes_requested_comment(self):
        md = self.board(other_pr(comments=[rcomment("Changes requested: fix this", 30),
                                           rcomment(f"Reviewed {S7}: ok", 5, cid=2)]))
        self.assertTrue(self.line(md).endswith("reviewed ok, waits for the owner"))

    def test_review_on_old_head_is_ignored(self):
        md = self.board(other_pr(reviews=[review("CHANGES_REQUESTED", 10, commit="b" * 40)]))
        self.assertTrue(self.line(md).endswith("no review yet"))

    def test_old_head_disposition_and_old_comments_are_ignored(self):
        md = self.board(other_pr(comments=[rcomment("Reviewed bbbbbbb: changes requested", 10),
                                           rcomment("early remark", 90)]))
        self.assertTrue(self.line(md).endswith("no review yet"))

    def test_untrusted_activity_is_ignored(self):
        md = self.board(other_pr(comments=[rcomment(f"Reviewed {S7}: changes requested", 10, author="stranger"),
                                           rcomment("hello", 10, author="stranger")],
                                 reviews=[review("CHANGES_REQUESTED", 10, author="stranger")]))
        self.assertTrue(self.line(md).endswith("no review yet"))

    def test_newer_disposition_wins(self):
        md = self.board(other_pr(comments=[rcomment(f"Reviewed {S7}: changes requested", 30, cid=1),
                                           rcomment(f"Reviewed {S7}: ok", 5, cid=2)]))
        self.assertTrue(self.line(md).endswith("reviewed ok, waits for the owner"))
        md = self.board(other_pr(reviews=[review("CHANGES_REQUESTED", 5)],
                                 comments=[rcomment(f"Reviewed {S7}: ok", 30)]))
        self.assertTrue(self.line(md).endswith("changes requested"))

    def test_tie_prefers_changes_requested(self):
        md = self.board(other_pr(comments=[rcomment(f"Reviewed {S7}: ok", 5, cid=9),
                                           rcomment(f"Reviewed {S7}: changes requested", 5, cid=1)]))
        self.assertTrue(self.line(md).endswith("changes requested"))

    def test_untrusted_and_fork_prs_are_excluded(self):
        theirs = pr(21, None, ref="patch-1", author="stranger")
        fork = pr(22, None, ref="x", author=OWNER)
        fork["same_repo"] = False
        self.assertNotIn("Other pull requests", self.board(theirs, fork))

    def test_tracked_pr_is_not_listed_but_invalid_task_is(self):
        md = self.decide(snapshot(issues=[issue(1, status="status/review")], prs=[pr(10, 1)]))[1]
        self.assertNotIn("Other pull requests", md)
        lone = pr(11, 99)  # task/99-x with no such issue: untracked
        md = self.decide(snapshot(prs=[lone]))[1]
        self.assertIn("- #11 PR 11: success; no review yet", md)

    def test_cap_and_omitted_count(self):
        many = [other_pr(100 + i) for i in range(60)]
        md = self.board(*many)
        lines = md.splitlines()
        self.assertEqual(lines[-1], "Last tick: see `last_tick` in the state below.")
        self.assertLessEqual(len(lines), 59)
        self.assertIn("### Other pull requests", md)
        self.assertRegex(md, r"- \d+ more pull requests not shown")
        shown = len(re.findall(r"^- #1\d\d PR ", md, re.M))
        omitted = int(re.search(r"- (\d+) more pull requests", md).group(1))
        self.assertEqual(shown + omitted, 60)

    def test_changes_requested_hides_merge_prompt_on_tracked_line(self):
        tracked = pr(10, 1, verdict=green_status())
        snap = snapshot(issues=[issue(1, status="status/review")], prs=[tracked])
        md = self.decide(snap)[1]
        self.assertIn("next: merge", md)
        tracked["review_evidence"] = {"head_since": t(60), "reviews": [review("CHANGES_REQUESTED", 5)],
                                      "comments": []}
        md = self.decide(snap)[1]
        self.assertNotIn("next: merge", md)
        self.assertIn("changes requested", md)

    def test_snapshot_fetches_reviews_and_timeline_for_trusted_prs_only(self):
        asked = []
        events = [{"event": "commented", "id": 5, "user": {"login": OWNER}, "body": "hi", "created_at": t(10)},
                  {"event": "commented", "id": 6, "user": {"login": "stranger"}, "body": "yo", "created_at": t(9)},
                  {"event": "head_ref_force_pushed", "commit_id": HEAD, "created_at": t(20)}]
        reviews = [{"id": 7, "state": "CHANGES_REQUESTED", "user": {"login": OWNER}, "submitted_at": t(8),
                    "commit_id": HEAD, "body": "no"},
                   {"id": 8, "state": "APPROVED", "user": {"login": "stranger"}, "submitted_at": t(7),
                    "commit_id": HEAD, "body": ""}]

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                return {"body": "", "labels": [], "mergeable_state": "clean", "committer": {"date": t(60)},
                        "statuses": [], "workflow_runs": []}

            def get_all(self, path, **kw):
                asked.append(path)
                if path.endswith("/issues"):
                    return []
                if path.endswith("/pulls"):
                    return [{"number": n, "title": "P", "body": "", "labels": [], "user": {"login": u},
                             "head": {"ref": "claude/x", "sha": HEAD, "repo": {"full_name": r}}, "updated_at": t(5)}
                            for n, u, r in ((30, OWNER, "o/r"), (31, "stranger", "o/r"), (32, OWNER, "x/fork"))]
                if path.endswith("/issues/30/timeline"):
                    return events
                if path.endswith("/pulls/30/reviews"):
                    return reviews
                return []

        with mock.patch.object(tick.ledger, "read", return_value=[]), \
                mock.patch.object(tick.ghmod, "is_trusted", side_effect=lambda u: u == OWNER):
            snap = tick.load_snapshot(GH(), self.cfg, NOW)
        self.assertEqual([p for p in asked if "/reviews" in p], ["/repos/{repo}/pulls/30/reviews"])
        self.assertEqual(asked.count("/repos/{repo}/issues/30/timeline"), 1)
        ev = snap["prs"][0]["review_evidence"]
        self.assertEqual([c["id"] for c in ev["comments"]], [5])
        self.assertEqual([r["id"] for r in ev["reviews"]], [7])
        self.assertEqual(ev["head_since"], t(20))
        self.assertNotIn("review_evidence", snap["prs"][1])
        self.assertNotIn("review_evidence", snap["prs"][2])


class MergeTest(Base):
    def snap(self, *prs_, issues=None, **kw):
        return snapshot(issues=issues or [issue(p["task_issue"], "status/review", paths=f"p{p['task_issue']}/**")
                                          for p in prs_], prs=list(prs_), **kw)

    def test_merge_when_green_and_clean(self):
        actions, _, _ = self.decide(self.snap(pr(10, 1)))
        self.assertIn({"op": "set_status", "sha": HEAD, "state": "success",
                       "description": "Lab CI and 0 optional workflow(s) passed", "target_url": "https://x/runs/1"},
                      actions)
        self.assertIn({"op": "merge", "pr": 10, "sha": HEAD, "title": "PR 10 (#10)"}, actions)

    def test_one_merge_per_tick(self):
        actions, _, _ = self.decide(self.snap(pr(10, 1), pr(11, 2, head="b" * 40)))
        self.assertEqual([a["pr"] for a in ops(actions, "merge")], [10])

    def test_pending_no_merge(self):
        actions, _, _ = self.decide(self.snap(pr(10, 1, runs=[run(status="in_progress")])))
        self.assertFalse(ops(actions, "merge"))

    def test_update_when_behind_one_at_a_time(self):
        snap = self.snap(pr(10, 1, mergeable="behind"), pr(11, 2, head="b" * 40, mergeable="behind"))
        actions, _, new = self.decide(snap)
        self.assertEqual(ops(actions, "update_branch"), [{"op": "update_branch", "pr": 10, "expected_head_sha": HEAD}])
        self.assertEqual(new["updating"], {"pr": 10, "at": tick.iso(NOW), "head": HEAD})
        snap = self.snap(pr(10, 1, mergeable="behind"), pr(11, 2, head="b" * 40, mergeable="behind"),
                         state={"updating": {"pr": 10, "at": t(5), "head": HEAD}})
        self.assertFalse(ops(self.decide(snap)[0], "update_branch"))
        # PR 10's head changed and its verdict is no longer pending: the update is done.
        snap = self.snap(pr(10, 1, head="c" * 40), pr(11, 2, head="b" * 40, mergeable="behind"),
                         state={"updating": {"pr": 10, "at": t(5), "head": HEAD}})
        actions, _, _ = self.decide(snap)
        self.assertEqual([a["pr"] for a in ops(actions, "update_branch")], [11])

    def test_dirty_goes_to_fixer(self):
        actions, _, _ = self.decide(self.snap(pr(10, 1, mergeable="dirty")))
        self.assertEqual(self.dispatches(actions)[0]["reason"], "conflict")

    def test_issue_set_to_review(self):
        snap = self.snap(pr(10, 1, runs=[run(status="queued")]),
                         issues=[issue(1, "status/in-progress", comments=[claim(1)])])
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/review"}, self.decide(snap)[0])

    def test_merge_failures_hand_to_lead(self):
        actions, _, new = self.decide(self.snap(pr(10, 1), state={"merge_failures": {"10": 3}}))
        self.assertFalse(ops(actions, "merge"))
        self.assertEqual(labels_added(actions, 10), ["needs/lead"])
        self.assertEqual(new["merge_failures"]["10"], 0)

    def test_architect_class_waits_for_approval(self):
        snap = self.snap(pr(10, 1), issues=[issue(1, "status/review", merge="architect")])
        actions, _, _ = self.decide(snap)
        self.assertFalse(ops(actions, "merge"))
        self.assertIn("needs/architect", labels_added(actions, 10))

    def test_architect_approval_at_head(self):
        appr = comment(f"Approved for merge {HEAD[:7]}\nok\nSigned: claude-architect", 5)
        snap = self.snap(pr(10, 1, labels=["architect-approved"], comments=[appr]),
                         issues=[issue(1, "status/review", merge="architect")])
        self.assertEqual(len(ops(self.decide(snap)[0], "merge")), 1)
        stranger = dict(appr, author="stranger")
        snap = self.snap(pr(10, 1, labels=["architect-approved"], comments=[stranger]),
                         issues=[issue(1, "status/review", merge="architect")])
        self.assertFalse(ops(self.decide(snap)[0], "merge"))

    def test_approval_carried_over_merge_commits_only(self):
        appr = comment("Approved for merge bbbbbbb", 50)
        mk = lambda carry: self.snap(pr(10, 1, labels=["architect-approved"], comments=[appr],  # noqa: E731
                                        approval_carry=carry), issues=[issue(1, "status/review", merge="architect")])
        self.assertEqual(len(ops(self.decide(mk(True))[0], "merge")), 1)
        actions, _, _ = self.decide(mk(False))
        self.assertFalse(ops(actions, "merge"))
        self.assertIn({"op": "remove_label", "number": 10, "label": "architect-approved"}, actions)
        self.assertIn("needs/architect", labels_added(actions, 10))
        self.assertIn("Head changed after approval", ops(actions, "comment")[0]["body"])

    def test_approval_carries_function(self):
        merge = lambda sha, first, second, ok=True: {  # noqa: E731
            "sha": sha, "parents": [{"sha": first}, {"sha": second}],
            "commit": {"verification": {"verified": ok}}, "committer": {"login": "web-flow"}}
        base = "b" * 40
        main1 = {"sha": "m" * 40, "parents": [{"sha": "0" * 40}], "commit": {"verification": {"verified": True}},
                 "committer": {"login": "web-flow"}}
        cmp = {"status": "ahead", "commits": [main1, merge("h" * 40, base, "m" * 40)]}
        self.assertTrue(tick.approval_carries(cmp, "h" * 40, base[:7]))
        real = {"sha": "r" * 40, "parents": [{"sha": "h" * 40}], "commit": {"verification": {"verified": True}},
                "committer": {"login": "someone"}}
        cmp2 = {"status": "ahead", "commits": cmp["commits"] + [real]}
        self.assertFalse(tick.approval_carries(cmp2, "r" * 40, base[:7]))
        unverified = {"status": "ahead", "commits": [merge("h" * 40, base, "m" * 40, ok=False)]}
        self.assertFalse(tick.approval_carries(unverified, "h" * 40, base[:7]))
        self.assertFalse(tick.approval_carries({"status": "diverged", "commits": cmp["commits"]}, "h" * 40, base[:7]))


class FixerTest(Base):
    def snap(self, labels=(), comments=(), state=None, flight_=(), runs=None, **kw):
        return snapshot(issues=[issue(1, "status/review", effort="light", **kw)],
                        prs=[pr(10, 1, labels=labels, comments=comments,
                                runs=runs or [run(conclusion="failure", run_id=77)])],
                        state=state, flight=flight_)

    def test_round_one_then_two_then_lead(self):
        actions, _, new = self.decide(self.snap())
        self.assertEqual(self.dispatches(actions), [{"issue": "1", "mode": "fix", "tier": "light", "attempt": "1",
                                                     "pr": "10", "reason": "red"}])
        self.assertEqual(labels_added(actions, 10), ["fix-round/1"])
        self.assertEqual(new["fix_dispatched"], {"10": HEAD})
        snap = self.snap(labels=["fix-round/1"])
        snap["prs"][0]["head_sha"] = "c" * 40
        actions, _, _ = self.decide(snap)
        self.assertEqual((self.dispatches(actions)[0]["tier"], self.dispatches(actions)[0]["attempt"]),
                         ("standard", "2"))
        self.assertEqual(labels_added(actions, 10), ["fix-round/2"])
        actions, _, _ = self.decide(self.snap(labels=["fix-round/1", "fix-round/2"]))
        self.assertEqual(self.dispatches(actions), [])
        self.assertEqual(labels_added(actions, 10), ["needs/lead"])
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/blocked"}, actions)

    def test_no_second_fixer_for_same_head_or_in_flight(self):
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(3)}}
        actions, _, _ = self.decide(self.snap(labels=["fix-round/1"], state=st))
        self.assertEqual((self.dispatches(actions), labels_added(actions, 10)), ([], []))
        actions, _, _ = self.decide(self.snap(flight_=[flight("fix #1 pr 10")]))
        self.assertEqual(self.dispatches(actions), [])
        # The fixer finished long ago and the head did not move: the lead decides.
        st["fix_dispatched_at"]["10"] = t(60)
        self.assertEqual(labels_added(self.decide(self.snap(labels=["fix-round/1"], state=st))[0], 10), ["needs/lead"])

    def spent(self, reset, **kw):
        snap = self.snap(labels=["fix-round/1", "fix-round/2", "needs/lead"],
                         state={"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(600)}}, **kw)
        snap["issues"][0]["comments"] = [reset] if reset else []
        return snap

    def removed(self, actions):
        return sorted(a["label"] for a in ops(actions, "remove_label") if a["number"] == 10)

    def test_fresh_reset_gives_round_one_on_same_head_once(self):
        snap = self.spent(comment("Released: reset", 30))
        actions, md, new = self.decide(snap)
        self.assertEqual(self.dispatches(actions), [{"issue": "1", "mode": "fix", "tier": "light", "attempt": "1",
                                                     "pr": "10", "reason": "red"}])
        self.assertEqual(self.removed(actions), ["fix-round/1", "fix-round/2", "needs/lead"])
        self.assertEqual(labels_added(actions, 10), ["fix-round/1"])
        self.assertEqual(new["fix_dispatched"], {"10": HEAD})
        self.assertEqual(new["fix_dispatched_at"]["10"], tick.iso(NOW))
        # Replay with the result applied: the reset is spent, nothing repeats.
        after = apply_to_snapshot(copy.deepcopy(snap), actions, new, md)
        after["runs_in_flight"] = []
        actions2, _, _ = self.decide(after)
        self.assertEqual((self.dispatches(actions2), labels_added(actions2, 10), self.removed(actions2)), ([], [], []))

    def test_old_equal_or_untrusted_reset_changes_nothing(self):
        for reset in (comment("Released: reset", 700), comment("Released: reset", 600),
                      comment("Released: reset", 30, author="stranger")):
            actions, _, _ = self.decide(self.spent(reset))
            self.assertEqual((self.dispatches(actions), self.removed(actions)), ([], []), reset)
            self.assertEqual(labels_added(actions, 10), [])

    def test_fresh_reset_waits_for_a_slot_and_stays_one_shot(self):
        snap = self.spent(comment("Released: reset", 30))
        actions, md, new = self.decide(snap, slots=0)
        self.assertEqual(self.dispatches(actions), [])
        self.assertEqual(self.removed(actions), ["fix-round/1", "fix-round/2", "needs/lead"])
        self.assertEqual(new["fix_dispatched_at"]["10"], t(600))  # ordering mark kept
        after = apply_to_snapshot(copy.deepcopy(snap), actions, new, md)
        actions2, _, new2 = self.decide(after, slots=1)
        self.assertEqual([d["attempt"] for d in self.dispatches(actions2)], ["1"])
        self.assertEqual(labels_added(actions2, 10), ["fix-round/1"])

    def test_reset_waits_for_a_fixer_in_flight(self):
        actions, _, _ = self.decide(self.spent(comment("Released: reset", 30), flight_=[flight("fix #1 pr 10")]))
        self.assertEqual((self.dispatches(actions), self.removed(actions)), ([], []))

    def test_review_issue_without_needs_label_supplies_the_reset(self):
        events = [{"event": "commented", "user": {"login": APP}, "body": "Released: reset",
                   "created_at": t(30)}]

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                return {"body": "", "labels": [], "workflow_runs": [], "mergeable_state": "clean",
                        "committer": {"date": t(60)}, "statuses": []} if "/git/commits" not in path else \
                    {"committer": {"date": t(60)}}

            def get_all(self, path, **kw):
                if path.endswith("/issues"):
                    return [{"number": 1, "title": "T", "body": "", "labels": [{"name": "status/review"}],
                             "user": {"login": OWNER}, "updated_at": t(5)}]
                if path.endswith("/pulls"):
                    return [{"number": 10, "title": "P", "body": "Closes #1", "labels": [], "user": {"login": APP},
                             "head": {"ref": "task/1-x", "sha": HEAD, "repo": {"full_name": "o/r"}},
                             "updated_at": t(5)}]
                if path.endswith("/issues/1/timeline"):
                    return events
                return []

        with mock.patch.object(tick.ledger, "read", return_value=[]), \
                mock.patch.object(tick.ghmod, "is_trusted", return_value=True):
            snap = tick.load_snapshot(GH(), self.cfg, NOW)
        iss = snap["issues"][0]
        self.assertTrue(iss["comments_loaded"])
        self.assertEqual([c["body"] for c in iss["comments"]], ["Released: reset"])

    def test_infra_rerun_once(self):
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(30)}}
        infra = comment("INFRA: runner lost", 5)
        actions, _, new = self.decide(self.snap(labels=["fix-round/1"], comments=[infra], state=st))
        self.assertEqual(ops(actions, "rerun_failed"), [{"op": "rerun_failed", "run_id": 77}])
        self.assertEqual(new["rerun_done"], [HEAD])
        actions, _, _ = self.decide(self.snap(labels=["fix-round/1"], comments=[infra], state=new))
        self.assertFalse(ops(actions, "rerun_failed"))
        self.assertEqual(labels_added(actions, 10), ["needs/lead"])

    def test_merge_main_updates_branch_without_fixer(self):
        mm = comment("Merge main: no conflicts expected.\n\nSigned: claude-architect, 2026-11-30", 2)
        actions, _, new = self.decide(self.snap(comments=[mm]))
        self.assertEqual(ops(actions, "update_branch"),
                         [{"op": "update_branch", "pr": 10, "expected_head_sha": HEAD}])
        self.assertEqual((self.dispatches(actions), labels_added(actions, 10)), ([], ["fix-round/1"]))
        self.assertEqual(new["merge_main"]["10"]["head"], HEAD)
        # Next tick, head not moved yet: wait, no second update and no fixer.
        actions, _, _ = self.decide(self.snap(labels=["fix-round/1"], comments=[mm], state=new))
        self.assertEqual((ops(actions, "update_branch"), self.dispatches(actions), labels_added(actions, 10)),
                         ([], [], []))

    def test_second_red_head_after_merge_main_spends_next_round(self):
        mm = comment("Merge main: go", 2)
        _, _, new = self.decide(self.snap(comments=[mm]))
        snap = self.snap(labels=["fix-round/1"], comments=[mm], state=new)
        snap["prs"][0]["head_sha"] = "c" * 40
        actions, _, _ = self.decide(snap)
        self.assertEqual(ops(actions, "update_branch"), [])
        self.assertEqual((self.dispatches(actions)[0]["attempt"], labels_added(actions, 10)), ("2", ["fix-round/2"]))

    def test_merge_main_conflict_falls_back_to_fixer(self):
        mm = comment("Merge main: go", 2)
        st = {"fix_dispatched": {"10": HEAD}}
        snap = self.snap(comments=[mm], state=st)
        actions, md, new = self.decide(snap)
        new_state = copy.deepcopy(new)

        class GH:
            def get(self, path):
                return {"body": snap["board"]["body"]}

            def patch(self, *a, **k):
                pass
        cfg = self.cfg
        tick.write_board(GH(), {**cfg, "board_issue": BOARD}, snap, md, new_state,
                         [(ops(actions, "update_branch")[0], "HTTP 422 conflict")])
        self.assertNotIn("10", new_state["merge_main"])
        self.assertNotIn("10", new_state["fix_dispatched"])
        actions, _, _ = self.decide(self.snap(labels=["fix-round/1"], comments=[mm], state=new_state))
        self.assertEqual(ops(actions, "update_branch"), [])
        self.assertEqual(self.dispatches(actions)[0]["attempt"], "2")

    def test_merge_main_from_untrusted_author_ignored(self):
        mm = comment("Merge main: go", 2, author="stranger")
        actions, _, _ = self.decide(self.snap(comments=[mm]))
        self.assertEqual(ops(actions, "update_branch"), [])
        self.assertEqual(len(self.dispatches(actions)), 1)

    def test_merge_main_with_rounds_used_up_goes_to_lead(self):
        mm = comment("Merge main: go", 2)
        actions, _, _ = self.decide(self.snap(labels=["fix-round/1", "fix-round/2"], comments=[mm]))
        self.assertEqual((ops(actions, "update_branch"), labels_added(actions, 10)), ([], ["needs/lead"]))

    def test_unrelated_goes_to_lead(self):
        actions, _, _ = self.decide(self.snap(comments=[comment("UNRELATED: flaky host test", 5)]))
        self.assertEqual(self.dispatches(actions), [])
        self.assertEqual(labels_added(actions, 10), ["needs/lead"])

    def test_unrelated_adds_needs_lead_once_per_comment(self):
        c1 = comment("UNRELATED: flaky host test", 5)
        actions, _, new = self.decide(self.snap(comments=[c1]))
        self.assertEqual(labels_added(actions, 10), ["needs/lead"])
        self.assertEqual(new["unrelated_seen"], {"10": c1["created_at"]})
        # The lead removed the label and posted nothing newer: no label, no comment, no fixer, no merge.
        actions, _, new = self.decide(self.snap(comments=[c1], state=new))
        self.assertEqual((labels_added(actions, 10), ops(actions, "comment"), self.dispatches(actions),
                          ops(actions, "merge")), ([], [], [], []))
        self.assertEqual(new["unrelated_seen"], {"10": c1["created_at"]})
        # A newer UNRELATED: comment adds it again.
        c2 = comment("UNRELATED: another test", 2)
        actions, _, new = self.decide(self.snap(comments=[c1, c2], state=new))
        self.assertEqual(labels_added(actions, 10), ["needs/lead"])
        self.assertEqual(new["unrelated_seen"], {"10": c2["created_at"]})

    def test_changes_requested(self):
        actions, _, _ = self.decide(self.snap(labels=["changes-requested"], runs=[run()]))
        self.assertEqual(self.dispatches(actions)[0]["reason"], "review")
        self.assertIn({"op": "remove_label", "number": 10, "label": "changes-requested"}, actions)
        self.assertFalse(ops(actions, "merge"))


class CooldownTest(Base):
    def limit_line(self, resets_at=None, cid=5):
        return {"_comment_id": cid, "t": t(30), "kind": "job", "role": "builder", "issue": 3, "cost_usd": 1.0,
                "tokens": {"input": 10, "output": 5}, "limit": {"hit": True, "resets_at": resets_at, "text": "5h"}}

    def test_set_from_ledger_and_blocks_dispatch(self):
        snap = snapshot(issues=[issue(1)], ledger=[self.limit_line(resets_at=t(-60))])
        actions, md, new = self.decide(snap)
        self.assertEqual(new["cooldown"]["until"], t(-60))
        self.assertEqual(new["cooldown"]["interrupted"], [3])
        self.assertEqual(self.dispatches(actions), [])
        self.assertIn("agents/cooldown", labels_added(actions, BOARD))
        self.assertIn("COOLDOWN", md)
        self.assertEqual((new["week"]["jobs"], new["week"]["tokens"], new["ledger_cursor"]), (1, 15, 5))

    def test_since_baseline_backfills_and_shows_on_board(self):
        old = {"_comment_id": 3, "t": t(600), "kind": "job", "role": "builder", "issue": 3, "tokens": {"input": 100}}
        new_line = {"_comment_id": 5, "t": t(30), "kind": "job", "role": "builder", "issue": 3,
                    "tokens": {"input": 10, "output": 5, "cache_read": 20}}
        st = {"ledger_cursor": 5}
        snap = snapshot(issues=[issue(1)], state=st, ledger=[old, new_line])
        _, md, new = self.decide(snap, usage_baseline=t(60))
        self.assertEqual(new["since"], {"start": t(60), "jobs": 1, "tokens": 35, "output": 5, "cache_read": 20})
        self.assertIn("**Since", md)

    def ck_lines(self):
        def line(cid, mins, tok, util=None):
            ln = {"_comment_id": cid, "t": t(mins), "kind": "job", "role": "builder", "issue": 3,
                  "tokens": {"input": tok, "output": 1, "cache_read": 2}}
            if util is not None:
                ln["rate_limit_events"] = [
                    {"type": "rate_limit_event", "rate_limit_info": {"rateLimitType": "five_hour", "utilization": 0.9}},
                    {"type": "rate_limit_event", "rate_limit_info": {"rateLimitType": "seven_day", "utilization": util}}]
            return ln
        # checkpoints at t(100) "a" and t(50) "b"; jobs before, between and after
        return [line(1, 200, 10), line(2, 80, 20, 0.3), line(3, 60, 30, 0.4), line(4, 20, 40, 0.5)]

    CKS = lambda self: [{"name": "a", "t": t(100)}, {"name": "b", "t": t(50)}]

    def test_two_checkpoints_backfill_and_meter(self):
        snap = snapshot(issues=[issue(1)], ledger=self.ck_lines())
        _, md, new = self.decide(snap, usage_baseline=None, usage_checkpoints=self.CKS())
        a, b = new["checkpoints"]["a"], new["checkpoints"]["b"]
        self.assertEqual((a["jobs"], a["tokens"], a["output"], a["cache_read"]), (3, 99, 3, 6))
        self.assertEqual((b["jobs"], b["tokens"]), (1, 43))
        # the meter is the first seven_day event at or after t (not the five_hour one)
        self.assertEqual((a["meter"], b["meter"]), (0.3, 0.5))
        self.assertIn("**Since a (", md)
        self.assertIn("meter at start: 0.30 (±0.01)", md)
        self.assertIn("meter at start: 0.50 (±0.01)", md)
        self.assertNotIn("since", new)

    def test_null_meter_recovered_without_recounting(self):
        # saved state: both checkpoints folded, cursor past every line, meter null (the board #855 incident)
        lines = self.ck_lines()
        lines.append(dict(lines[3], _comment_id=5, t=t(10), tokens={"input": 999},
                          rate_limit_events=[{"rateLimitType": "seven_day", "utilization": 0.9}]))
        cks = self.CKS()
        saved = {"ledger_cursor": 5, "checkpoints": {
            "a": {"start": t(100), "jobs": 3, "tokens": 99, "output": 3, "cache_read": 6, "meter": None},
            "b": {"start": t(50), "jobs": 1, "tokens": 43, "output": 1, "cache_read": 2, "meter": None}}}
        snap = snapshot(issues=[issue(1)], state=saved, ledger=lines)
        _, md, new = self.decide(snap, usage_baseline=None, usage_checkpoints=cks)
        a, b = new["checkpoints"]["a"], new["checkpoints"]["b"]
        self.assertEqual((a["meter"], b["meter"]), (0.3, 0.5))  # first at/after each start, independently
        self.assertEqual((a["jobs"], a["tokens"], b["jobs"], b["tokens"]), (3, 99, 1, 43))
        self.assertEqual(new["week"]["jobs"], 0)
        self.assertIn("meter at start: 0.30 (±0.01)", md)
        self.assertIn("meter at start: 0.50 (±0.01)", md)
        # a second pass with no reading anywhere does not ask for the whole ledger again
        none = {"ledger_cursor": 5, "last_tick": t(5), "checkpoints": {
            "a": {"start": t(100), "jobs": 0, "meter": None, "meter_scanned": True}}}
        self.assertFalse(tick.meter_scan_due(none["checkpoints"]["a"]))
        self.assertTrue(tick.meter_scan_due({"start": t(100), "meter": None}))

    def test_flat_event_shape_and_tie_break(self):
        flat = {"_comment_id": 9, "t": t(60), "kind": "job", "tokens": {"input": 1},
                "rate_limit_events": [{"rateLimitType": "seven_day", "utilization": 0.77}]}
        same = dict(flat, _comment_id=8, rate_limit_events=[{"rateLimitType": "seven_day", "utilization": 0.66}])
        saved = {"ledger_cursor": 9, "checkpoints": {"a": {"start": t(100), "jobs": 2, "meter": None}}}
        _, _, new = self.decide(snapshot(issues=[issue(1)], state=saved, ledger=[flat, same]),
                                usage_baseline=None, usage_checkpoints=[{"name": "a", "t": t(100)}])
        self.assertEqual(new["checkpoints"]["a"]["meter"], 0.66)
        self.assertEqual(new["checkpoints"]["a"]["jobs"], 2)

    def test_checkpoint_meter_not_seen(self):
        snap = snapshot(issues=[issue(1)], ledger=[self.ck_lines()[0]])
        _, md, _ = self.decide(snap, usage_baseline=None, usage_checkpoints=[{"name": "a", "t": t(100)}])
        self.assertIn("**Since a (", md)
        self.assertIn("meter at start: not seen", md)

    def test_week_reset_leaves_checkpoints(self):
        snap = snapshot(issues=[issue(1)], ledger=self.ck_lines())
        _, _, first = self.decide(snap, usage_baseline=None, usage_checkpoints=self.CKS())
        later = tick.decide(dict(snap, board=snapshot(state=first)["board"], ledger=[]),
                            dict(self.cfg, usage_baseline=None, usage_checkpoints=self.CKS()),
                            NOW + tick.timedelta(days=7))[2]
        self.assertNotEqual(later["week"]["start"], first["week"]["start"])
        self.assertEqual(later["checkpoints"], first["checkpoints"])

    def test_baseline_alone_unchanged(self):
        snap = snapshot(issues=[issue(1)], ledger=self.ck_lines())
        _, md, new = self.decide(snap, usage_baseline=t(100), usage_checkpoints=[])
        self.assertEqual(new["since"]["jobs"], 3)
        self.assertNotIn("checkpoints", new)
        self.assertEqual(md.count("**Since"), 1)
        self.assertNotIn("meter at start", md)

    def test_cleared_after_reset(self):
        st = {"cooldown": {"since": t(120), "until": t(1), "reason": "x", "interrupted": [1]}, "ledger_cursor": 5}
        snap = snapshot(issues=[issue(1)], state=st, board_labels=["agents/cooldown"], ledger=[self.limit_line()])
        actions, _, new = self.decide(snap)
        self.assertIsNone(new["cooldown"]["since"])
        self.assertIn({"op": "remove_label", "number": BOARD, "label": "agents/cooldown"}, actions)
        self.assertEqual(self.dispatches(actions)[0]["issue"], "1")

    def test_probe_schedule(self):
        def probes(since, last_probe, flight_=()):
            st = {"cooldown": {"since": t(since), "until": None, "last_probe": last_probe and t(last_probe)}}
            actions, _, _ = self.decide(snapshot(state=st, board_labels=["agents/cooldown"], flight=flight_))
            return [d for d in self.dispatches(actions) if d["mode"] == "probe"]
        self.assertEqual(probes(30, None), [])
        self.assertEqual(len(probes(61, None)), 1)
        self.assertEqual(probes(200, 30), [])
        self.assertEqual(len(probes(200, 61)), 1)
        self.assertEqual(probes(400, 61), [])
        self.assertEqual(len(probes(800, 361)), 1)
        self.assertEqual(probes(61, None, [flight("probe")]), [])

    def test_far_reset_is_unknown_and_hand_posted_lines_do_not_crash(self):
        far = self.limit_line(resets_at="2099-01-01T00:00:00Z")
        _, _, new = self.decide(snapshot(ledger=[far]))
        self.assertIsNone(new["cooldown"]["until"])
        self.assertTrue(new["cooldown"]["since"])
        odd = {"_comment_id": 7, "t": t(5), "kind": "architect", "role": "architect", "cost_usd": "unknown",
               "tokens": {"input": "n/a", "output": 3}, "limit": "none", "seen": 5}
        _, _, new = self.decide(snapshot(ledger=[odd]))
        self.assertEqual((new["week"]["cost_usd"], new["week"]["tokens"], new["architect"]["seen"]), (0.0, 3, []))

    def test_probe_ok_clears(self):
        st = {"cooldown": {"since": t(200), "until": None, "last_probe": t(10)}}
        ok = {"_comment_id": 9, "t": t(5), "kind": "job", "role": "probe", "outcome": "ok", "cost_usd": 0.01}
        _, _, new = self.decide(snapshot(state=st, ledger=[ok]))
        self.assertIsNone(new["cooldown"]["since"])

    def test_merges_continue_in_cooldown(self):
        st = {"cooldown": {"since": t(30), "until": t(-60)}}
        snap = snapshot(issues=[issue(1, "status/review")], prs=[pr(10, 1)], state=st)
        self.assertEqual(len(ops(self.decide(snap)[0], "merge")), 1)


class BudgetTest(Base):
    def test_hold(self):
        st = {"week": {"start": tick.week_start(NOW), "cost_usd": 1.0, "jobs": 3, "tokens": 401_000_000}}
        actions, md, _ = self.decide(snapshot(issues=[issue(1)], state=st), weekly_token_cap=400_000_000)
        self.assertEqual(self.dispatches(actions), [])
        self.assertEqual(set(labels_added(actions, BOARD)) >= {"agents/budget-hold", "needs/owner"}, True)
        self.assertIn("BUDGET HOLD", md)
        st = {"day": {"date": tick.et_date(NOW), "jobs": 60}}
        actions, _, _ = self.decide(snapshot(issues=[issue(1)], state=st), max_jobs_per_day=60)
        self.assertIn("agents/budget-hold", labels_added(actions, BOARD))
        actions, _, _ = self.decide(snapshot(issues=[issue(1)], board_labels=["agents/budget-hold"]),
                                    weekly_token_cap=400_000_000, max_jobs_per_day=60)
        self.assertIn({"op": "remove_label", "number": BOARD, "label": "agents/budget-hold"}, actions)

    def test_cap_zero_is_off(self):
        st = {"week": {"start": tick.week_start(NOW), "cost_usd": 9999.0, "jobs": 900, "tokens": 10**12},
              "day": {"date": tick.et_date(NOW), "jobs": 900}}
        snap = snapshot(issues=[issue(1)], state=st, board_labels=["agents/budget-hold"])
        actions, md, _ = self.decide(snap, weekly_token_cap=0, max_jobs_per_day=0)
        self.assertEqual(len(self.dispatches(actions)), 1)
        self.assertIn({"op": "remove_label", "number": BOARD, "label": "agents/budget-hold"}, actions)
        self.assertNotIn("BUDGET HOLD", md)
        cfg_ = dict(self.cfg)
        del cfg_["weekly_token_cap"], cfg_["max_jobs_per_day"]
        self.assertEqual(len(self.dispatches(tick.decide(copy.deepcopy(snap), cfg_, NOW)[0])), 1)


class WakeTest(Base):
    """Starved is ruled out unless a test wants it: a build in flight."""
    busy = [flight("build #99 x")]

    def wake(self, actions):
        # The Architect wake only: the independent review role (WR-14) has its own rules in test_review_role.
        return [d for d in self.dispatches(actions, tick.ARCH_WF) if d.get("role") != "review"]

    def test_batch_and_wait(self):
        snap = snapshot(issues=[issue(1, None, labels=["needs/architect"], label_since={"needs/architect": t(5)}),
                                issue(2, None, labels=["needs/architect"], label_since={"needs/architect": t(5)})],
                        flight=self.busy, state={"architect": {"last_run_at": t(120)}})
        actions, _, new = self.decide(snap)
        self.assertEqual(self.wake(actions), [{"role": "architect", "reason": "batch"}])
        self.assertIn("architect-ready", labels_added(actions, BOARD))
        self.assertEqual((new["architect"]["dispatched_at"], new["day"]["architect_runs"]), (tick.iso(NOW), 1))
        snap["issues"].pop()
        self.assertEqual(self.wake(self.decide(snap)[0]), [])
        snap["issues"][0]["label_since"] = {"needs/architect": t(44)}  # architect_wait_minutes is 45
        self.assertEqual(self.wake(self.decide(snap)[0]), [])
        snap["issues"][0]["label_since"] = {"needs/architect": t(46)}
        self.assertEqual(self.wake(self.decide(snap)[0]), [{"role": "architect", "reason": "waited"}])

    def test_two_waiting_start_a_run_after_30_minutes(self):
        """Owner, 2026-11-30 (A162): two items waiting and more than 30 minutes since the last run start a run."""
        keys = ("architect_min_gap_minutes", "architect_wait_minutes", "architect_max_runs_per_day", "queue_low",
                "lead_wait_minutes", "max_fix_rounds", "slots")
        self.assertEqual([self.cfg[k] for k in keys], [30, 45, 30, 18, 45, 2, 8])
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        snap = snapshot(issues=items, flight=self.busy, state={"architect": {"last_run_at": t(31)}})
        self.assertEqual(self.wake(self.decide(snap)[0]), [{"role": "architect", "reason": "batch"}])

    def test_unchanged_keys_do_not_rewake(self):
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        keys = [tick.item_key({"number": i["number"], "head_sha": None, "body": i["body"], "labels": i["labels"]})
                for i in items]
        st = {"architect": {"last_run_at": t(120), "seen": keys}}
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0]), [])
        items[1]["body"] += "\nedited"
        self.assertEqual(len(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0])), 1)

    def test_lock_and_stale_lock(self):
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        st = {"architect": {"last_run_at": t(300), "dispatched_at": t(30)}}
        snap = snapshot(issues=items, flight=self.busy, state=st, board_labels=["architect-ready"])
        self.assertEqual(self.wake(self.decide(snap)[0]), [])
        st["architect"]["dispatched_at"] = t(130)
        actions, _, _ = self.decide(snapshot(issues=items, flight=self.busy, state=st, board_labels=["architect-ready"]))
        self.assertIn({"op": "remove_label", "number": BOARD, "label": "architect-ready"}, actions)
        self.assertIn({"op": "note", "text": "stale architect lock"}, actions)
        self.assertEqual(len(self.wake(actions)), 1)

    def test_run_in_flight_gap_and_day_cap(self):
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        snap = snapshot(issues=items, flight=self.busy + [flight("architect batch", tick.ARCH_WF)])
        self.assertEqual(self.wake(self.decide(snap)[0]), [])
        snap = snapshot(issues=items, flight=self.busy, state={"architect": {"last_run_at": t(29)}})
        self.assertEqual(self.wake(self.decide(snap)[0]), [])  # architect_min_gap_minutes is 30
        st = {"architect": {"last_run_at": t(300)}, "day": {"date": tick.et_date(NOW), "architect_runs": 29}}
        self.assertEqual(len(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0])), 1)
        st["day"]["architect_runs"] = 30  # architect_max_runs_per_day is 30 (owner, 2026-12-02, until v3 Stage 3)
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0]), [])

    def test_codex_online_gets_the_first_look(self):
        """A162: while Codex is online, needs/architect items younger than codex_first_look_minutes wait."""
        self.assertEqual(self.cfg["codex_first_look_minutes"], 30)
        items = [issue(n, None, labels=["needs/architect"], label_since={"needs/architect": t(5)}) for n in (1, 2)]
        st = {"architect": {"last_run_at": t(300)}}
        actions, _, _ = self.decide(snapshot(issues=items, flight=self.busy, state=st, codex_line=CODEX_ON))
        self.assertEqual(self.wake(actions), [])
        self.assertIn("lead-ready", labels_added(actions, BOARD))  # Codex is offered the triage
        # Offline: no delay, the batch fires at once.
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0]),
                         [{"role": "architect", "reason": "batch"}])
        for i in items:
            i["label_since"] = {"needs/architect": t(31)}
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st,
                                                        codex_line=CODEX_ON))[0]),
                         [{"role": "architect", "reason": "batch"}])

    def test_lead_ready_offered_then_falls_back(self):
        lead = issue(1, None, labels=["needs/lead"], label_since={"needs/lead": t(5)})
        st = {"architect": {"last_run_at": t(300)}}
        actions, _, new = self.decide(snapshot(issues=[lead], flight=self.busy, state=st, codex_line=CODEX_ON))
        self.assertIn("lead-ready", labels_added(actions, BOARD))
        self.assertEqual(new["lead_ready_since"], tick.iso(NOW))
        self.assertEqual(self.wake(actions), [])
        st2 = dict(st, lead_ready_since=t(46))
        actions, _, _ = self.decide(snapshot(issues=[lead], flight=self.busy, state=st2, codex_line=CODEX_ON,
                                             board_labels=["lead-ready"]))
        self.assertIn({"op": "remove_label", "number": BOARD, "label": "lead-ready"}, actions)
        self.assertEqual(self.wake(actions), [{"role": "architect", "reason": "lead"}])
        # Codex claimed it (label gone, a live Lead claim): the Architect is not woken.
        claim_ = comment(f"Lead claim: codex; {t(10)}; expires {t(-50)}", 10, OWNER)
        actions, _, _ = self.decide(snapshot(issues=[lead], flight=self.busy, state=st2, codex_line=CODEX_ON,
                                             board_comments=[claim_]))
        self.assertEqual(self.wake(actions), [])
        # Nothing left for the lead: the label and the timer clear.
        actions, _, new = self.decide(snapshot(flight=self.busy, state=st2, board_labels=["lead-ready"]))
        self.assertIn({"op": "remove_label", "number": BOARD, "label": "lead-ready"}, actions)
        self.assertIsNone(new["lead_ready_since"])

    def test_codex_offline_lead_items_wake_after_wait(self):
        st = {"architect": {"last_run_at": t(300)}}
        stale = f"codex: state=online; last_seen={t(20)}"
        for since, expected in ((30, []), (46, [{"role": "architect", "reason": "lead"}])):
            lead = issue(1, None, labels=["needs/lead"], label_since={"needs/lead": t(since)})
            actions, _, _ = self.decide(snapshot(issues=[lead], flight=self.busy, state=st, codex_line=stale))
            self.assertEqual(self.wake(actions), expected)
            self.assertNotIn("lead-ready", labels_added(actions, BOARD))

    def test_codex_online_parse(self):
        c = self.cfg
        self.assertTrue(tick.codex_online(CODEX_ON, NOW, c))
        self.assertFalse(tick.codex_online(f"codex: state=offline; last_seen={t(1)}", NOW, c))
        self.assertFalse(tick.codex_online(f"codex: state=cooldown-5h; last_seen={t(1)}", NOW, c))
        self.assertFalse(tick.codex_online("garbage", NOW, c))

    def test_starved_wake(self):
        lead = issue(1, None, labels=["needs/lead"], label_since={"needs/lead": t(5)})
        st = {"architect": {"last_run_at": t(30)}}
        actions, _, _ = self.decide(snapshot(issues=[lead], state=st))
        self.assertEqual(self.wake(actions), [{"role": "architect", "reason": "starved"}])
        st = {"architect": {"last_run_at": t(10)}}
        self.assertEqual(self.wake(self.decide(snapshot(issues=[lead], state=st))[0]), [])
        self.assertEqual(self.wake(self.decide(snapshot(issues=[lead], flight=self.busy,
                                                        state={"architect": {"last_run_at": t(30)}}))[0]), [])

    def test_daily(self):
        st = {"architect": {"last_run_at": t(24 * 60 + 1)}}
        self.assertEqual(self.wake(self.decide(snapshot(flight=self.busy, state=st))[0]),
                         [{"role": "architect", "reason": "daily"}])
        st["flags"] = {"queue_exhausted": True}
        self.assertEqual(self.wake(self.decide(snapshot(flight=self.busy, state=st))[0]), [])

    def test_queue_wake_when_slots_cannot_fill(self):
        """WR-15: 18 ready tasks on one path run one builder: the Architect wakes with reason `queue`."""
        same = [issue(n, paths="engine/core/**", order=n) for n in range(1, 19)]
        actions, md, _ = self.decide(snapshot(issues=same, flight=self.busy))
        self.assertEqual(self.wake(actions), [{"role": "architect", "reason": "queue"}])
        self.assertIn("**Queue low:** 1 of 8 slots can start; 18 tasks ready, queued or in progress", md)
        st = {"flags": {"queue_exhausted": True}}
        actions, _, _ = self.decide(snapshot(issues=same, flight=self.busy, state=st))
        self.assertEqual(self.wake(actions), [])

    def test_no_queue_wake_when_slots_can_fill(self):
        many = [issue(n, paths=f"p{n}/**", order=n) for n in range(1, 19)]
        actions, md, _ = self.decide(snapshot(issues=many, flight=self.busy))
        self.assertEqual(self.wake(actions), [])
        self.assertNotIn("Queue low", md)

    def test_runner_local_counts_only_with_codex(self):
        local = [issue(n, paths=f"p{n}/**", runner="local") for n in range(1, 19)]
        for line, expected in (("", [{"role": "architect", "reason": "queue"}]), (CODEX_ON + "   slots: 8", [])):
            actions, _, _ = self.decide(snapshot(issues=local, flight=self.busy, codex_line=line))
            self.assertEqual(self.wake(actions), expected)
        # WR-15b: with one advertised slot (or none stated) the local rows no longer hide idle hosted slots.
        actions, _, _ = self.decide(snapshot(issues=local, flight=self.busy, codex_line=CODEX_ON))
        self.assertEqual(self.wake(actions), [{"role": "architect", "reason": "queue"}])

    def test_cooldown_sets_missed(self):
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        st = {"architect": {"last_run_at": t(300)}, "cooldown": {"since": t(10), "until": t(-60)}}
        actions, _, new = self.decide(snapshot(issues=items, state=st))
        self.assertEqual(self.wake(actions), [])
        self.assertTrue(new["architect"]["missed"])
        st = {"architect": {"last_run_at": t(300), "missed": True, "seen": []}}
        self.assertEqual(self.wake(self.decide(snapshot(flight=self.busy, state=st))[0]),
                         [{"role": "architect", "reason": "missed"}])

    def test_architect_ledger_line_folds(self):
        line = {"_comment_id": 3, "t": t(5), "kind": "architect", "role": "architect", "seen": ["1:x:"],
                "cost_usd": 2.5}
        _, _, new = self.decide(snapshot(flight=self.busy, state={"architect": {"dispatched_at": t(60), "missed": True}},
                                         ledger=[line]))
        self.assertEqual(new["architect"], {"last_run_at": t(5), "seen": ["1:x:"], "dispatched_at": None,
                                            "missed": False})
        self.assertEqual(new["day"]["jobs"], 1)


    # --- WR-3: an unchanged waiting key wakes the Architect once more, then goes to the owner ---
    def two(self, labels=("needs/architect",)):
        return [issue(n, None, labels=list(labels)) for n in (1, 2)]

    @staticmethod
    def key(i):
        return tick.item_key({"number": i["number"], "head_sha": None, "body": i["body"], "labels": i["labels"]})

    def hist_state(self, items, first_ago, second_ago=None, **arch):
        h = {self.key(i): {"first": t(first_ago), "last": t(second_ago or first_ago), "run": None,
                           **({"second": t(second_ago)} if second_ago else {})} for i in items}
        return {"architect": {"last_run_at": t(120), "seen": list(h), **arch}, "architect_hist": h}

    def test_reseen_config_default(self):
        self.assertEqual(self.cfg["architect_reseen_hours"], 6)

    def test_legacy_seen_list_migrates_once_as_seen_now(self):
        items = self.two()
        st = {"architect": {"last_run_at": t(120), "seen": [self.key(i) for i in items]}}
        actions, _, new = self.decide(snapshot(issues=items, flight=self.busy, state=st))
        self.assertEqual(self.wake(actions), [])
        self.assertEqual({k: (e["first"], e["last"]) for k, e in new["architect_hist"].items()},
                         {self.key(i): (tick.iso(NOW), tick.iso(NOW)) for i in items})
        again = self.decide(snapshot(issues=items, flight=self.busy, state=new))[2]
        self.assertEqual(again["architect_hist"], new["architect_hist"])

    def test_legacy_seen_migrates_when_ledger_folds_first(self):
        items = self.two()
        k, other = self.key(items[0]), self.key(items[1])
        st = {"architect": {"last_run_at": t(120), "seen": [k]}}
        line = {"_comment_id": 3, "t": t(5), "kind": "architect", "role": "architect", "seen": [other],
                "run": "77"}
        actions, _, new = self.decide(snapshot(issues=items, flight=self.busy, state=st, ledger=[line]))
        self.assertEqual(self.wake(actions), [])
        self.assertEqual((new["architect_hist"][k]["first"], new["architect_hist"][k].get("second")),
                         (tick.iso(NOW), None))
        self.assertIn(other, new["architect_hist"])

    def test_no_wake_before_expiry_then_wake_under_normal_gates(self):
        items = self.two()
        snap = lambda ago, **kw: snapshot(issues=items, flight=self.busy,  # noqa: E731
                                          state=self.hist_state(items, ago, **kw))
        self.assertEqual(self.wake(self.decide(snap(359))[0]), [])
        self.assertEqual(self.wake(self.decide(snap(361))[0]), [{"role": "architect", "reason": "batch"}])
        # the normal gates still apply: gap, lock, day cap
        st = self.hist_state(items, 361)
        st["architect"]["last_run_at"] = t(10)
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0]), [])
        st = self.hist_state(items, 361, dispatched_at=t(30))
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st,
                                                        board_labels=["architect-ready"]))[0]), [])
        st["day"] = {"date": tick.et_date(NOW), "architect_runs": self.cfg["architect_max_runs_per_day"]}
        self.assertEqual(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=st))[0]), [])

    def test_expired_item_stays_eligible_until_a_run_sees_it(self):
        items = self.two()
        st = self.hist_state(items, 400)
        actions, _, new = self.decide(snapshot(issues=items, flight=self.busy, state=st))
        self.assertEqual(len(self.wake(actions)), 1)
        # a failed dispatch (no sighting recorded) leaves the history alone, so the next tick wakes again
        self.assertEqual(new["architect_hist"], st["architect_hist"])
        new["architect"]["dispatched_at"] = None
        new["day"]["architect_runs"] = 0
        self.assertEqual(len(self.wake(self.decide(snapshot(issues=items, flight=self.busy, state=new))[0])), 1)

    def test_second_sighting_from_ledger_counts_once(self):
        items = self.two()
        keys = [self.key(i) for i in items]
        line = {"_comment_id": 3, "t": t(5), "kind": "architect", "role": "architect", "seen": keys, "run": "77"}
        st = self.hist_state(items, 400)
        snap = snapshot(issues=items, flight=self.busy, state=st, ledger=[line])
        _, _, new = self.decide(snap)
        for k in keys:
            self.assertEqual((new["architect_hist"][k]["first"], new["architect_hist"][k]["second"]), (t(400), t(5)))
        # the same run again (a replayed ledger line) changes nothing
        line2 = dict(line, _comment_id=4, t=t(4))
        _, _, again = self.decide(snapshot(issues=items, flight=self.busy, state=new, ledger=[line, line2]))
        self.assertEqual(again["architect_hist"], new["architect_hist"])
        # nor does a third sighting move the second one
        line3 = dict(line, _comment_id=5, t=t(2), run="78")
        _, _, third = self.decide(snapshot(issues=items, flight=self.busy, state=new, ledger=[line, line2, line3]))
        self.assertEqual(third["architect_hist"][keys[0]]["second"], t(5))
        self.assertEqual(third["architect_hist"][keys[0]]["last"], t(2))

    def test_second_sighting_board_write_and_ledger_fold_count_once(self):
        import architect_apply
        items = self.two()
        keys = [self.key(i) for i in items]

        class GH:
            def __init__(self, body):
                self.body = body

            def get(self, path):
                return {"body": self.body}

            def patch(self, path, data):
                self.body = data["body"]
        base = snapshot(issues=items, flight=self.busy, state=self.hist_state(items, 400))
        gh = GH(base["board"]["body"])
        with mock.patch.object(architect_apply, "now_iso", return_value=t(5)), \
                mock.patch.dict("os.environ", {"GITHUB_RUN_ID": "77"}):
            architect_apply.update_board(gh, {"board_issue": BOARD}, "architect", keys, {}, False)
        line = {"_comment_id": 3, "t": t(6), "kind": "architect", "role": "architect", "seen": keys, "run": "77"}
        board = dict(base["board"], body=gh.body)
        _, _, new = self.decide(dict(base, board=board, ledger=[line]))
        for k in keys:
            self.assertEqual((new["architect_hist"][k]["second"], new["architect_hist"][k]["last"]), (t(5), t(5)))
        # and the other order: the ledger fold first, then the board write
        _, _, folded = self.decide(dict(base, ledger=[line]))
        gh = GH(tick.render_body("board", folded))
        with mock.patch.object(architect_apply, "now_iso", return_value=t(5)), \
                mock.patch.dict("os.environ", {"GITHUB_RUN_ID": "77"}):
            architect_apply.update_board(gh, {"board_issue": BOARD}, "architect", keys, {}, False)
        after = tick.read_state(gh.body)["architect_hist"]
        self.assertEqual(after, folded["architect_hist"])

    def test_concurrent_board_write_keeps_both_histories(self):
        a, b = self.two()
        ka, kb = self.key(a), self.key(b)
        old = {"architect_hist": {ka: {"first": t(400), "last": t(400)}, kb: {"first": t(400), "last": t(400)}}}
        fresh = {"architect_hist": {ka: {"first": t(400), "last": t(5), "second": t(5), "run": "9"},
                                    kb: old["architect_hist"][kb]}}
        mine = {"architect_hist": {ka: dict(old["architect_hist"][ka]), kb: {"first": t(400), "last": t(1),
                                                                             "second": t(1), "run": "8"}}}
        merged = tick.merge_external(old, fresh, mine)
        self.assertEqual(merged["architect_hist"][ka]["second"], t(5))
        self.assertEqual(merged["architect_hist"][kb]["second"], t(1))
        # fake board I/O through write_board
        snap = snapshot(state=old)

        class GH:
            def __init__(self):
                self.body = tick.render_body("board", {**old, **fresh})

            def get(self, path):
                return {"body": self.body}

            def patch(self, path, data):
                self.body = data["body"]
        gh = GH()
        tick.write_board(gh, {**self.cfg, "board_issue": BOARD}, snap, "md", {**old, **mine}, [])
        hist = tick.read_state(gh.body)["architect_hist"]
        self.assertEqual((hist[ka]["second"], hist[kb]["second"]), (t(5), t(1)))

    def test_second_expiry_escalates_once_to_the_owner(self):
        items = self.two()
        st = self.hist_state(items, 800, 370)
        snap = snapshot(issues=items, flight=self.busy, state=st)
        actions, _, new = self.decide(snap)
        self.assertEqual(self.wake(actions), [])
        self.assertEqual([(a["number"], a["labels"]) for a in ops(actions, "add_labels") if "needs/owner" in a["labels"]],
                         [(1, ["needs/owner"]), (2, ["needs/owner"])])
        bodies = [a["body"] for a in ops(actions, "comment") if a["body"].startswith("Seen twice")]
        self.assertEqual(bodies, ["Seen twice by the Architect and still waiting: needs/architect on #1.",
                                  "Seen twice by the Architect and still waiting: needs/architect on #2."])
        # applied: the item now carries needs/owner; ticks repeat nothing and never wake it
        for i in items:
            i["labels"].append("needs/owner")
        for _ in range(2):
            actions, _, new = self.decide(snapshot(issues=items, flight=self.busy, state=new))
            self.assertEqual((ops(actions, "add_labels"), self.wake(actions)), ([], []))

    def test_escalation_waits_for_the_second_expiry_and_issues_one_for_two_labels(self):
        items = [issue(1, None, labels=["needs/lead", "needs/architect"])]
        early = self.hist_state(items, 800, 350)
        self.assertEqual(labels_added(self.decide(snapshot(issues=items, flight=self.busy, state=early))[0], 1), [])
        st = self.hist_state(items, 800, 361)
        actions, _, _ = self.decide(snapshot(issues=items, flight=self.busy, state=st))
        self.assertEqual([a["body"] for a in ops(actions, "comment") if a["body"].startswith("Seen twice")],
                         ["Seen twice by the Architect and still waiting: needs/architect on #1."])
        self.assertEqual(labels_added(actions, 1).count("needs/owner"), 1)

    def test_new_head_or_removed_label_starts_a_new_history(self):
        items = self.two()
        st = self.hist_state(items, 800, 370)
        items[0]["body"] += "\nedited"
        actions, _, new = self.decide(snapshot(issues=items, flight=self.busy, state=st))
        self.assertNotIn(self.key(items[0]) , st["architect_hist"])
        self.assertEqual(self.wake(actions), [{"role": "architect", "reason": "batch"}])
        self.assertEqual(new["architect_hist"].keys(), {self.key(items[1])})  # old key dropped, no entry for the new
        self.assertEqual([a["number"] for a in ops(actions, "add_labels") if "needs/owner" in a["labels"]], [2])
        items[1]["labels"].remove("needs/architect")
        _, _, new = self.decide(snapshot(issues=items, flight=self.busy, state=new))
        self.assertEqual(new["architect_hist"], {})

    def test_board_line_shows_the_last_sighting(self):
        items = self.two()
        st = self.hist_state(items, 800, 190)
        _, md, _ = self.decide(snapshot(issues=items, flight=self.busy, state=st))
        self.assertIn(", seen 3 h ago, still waiting", md)


class DesignReviewTest(Base):
    def dispatches(self, actions, workflow=tick.BUILD_WF):
        found = super().dispatches(actions, workflow)
        return [d for d in found if d.get("role") != "architect"] if workflow == tick.ARCH_WF else found

    def snap(self, review, labels=(), state=None, **kw):
        return snapshot(issues=[issue(1, "status/review", review=review)], prs=[pr(10, 1, labels=labels)],
                        state=state, **kw)

    def test_label_added_on_green_and_gate(self):
        actions, _, _ = self.decide(self.snap("design"))
        self.assertIn("needs/design-review", labels_added(actions, 10))
        self.assertEqual(len(ops(actions, "merge")), 1)  # design never delays a merge
        actions, _, _ = self.decide(self.snap("design-gate"))
        self.assertIn("needs/design-review", labels_added(actions, 10))
        self.assertFalse(ops(actions, "merge"))
        actions, _, _ = self.decide(self.snap("design-gate", labels=["design-reviewed"]))
        self.assertEqual(labels_added(actions, 10), [])
        self.assertEqual(len(ops(actions, "merge")), 1)

    def test_reviewer_wakes(self):
        busy = [flight("build #99")]
        gate = self.snap("design-gate", labels=["needs/design-review"], flight=busy)
        actions, _, new = self.decide(gate)
        self.assertEqual(self.dispatches(actions, tick.ARCH_WF), [{"role": "reviewer", "reason": "gate"}])
        self.assertEqual(new["day"]["reviewer_runs"], 1)
        # Gate gap is 20 minutes; the normal gap is 60.
        st = {"reviewer": {"last_run_at": t(25)}}
        self.assertEqual(len(self.dispatches(self.decide(self.snap("design-gate", ["needs/design-review"], st,
                                                                   flight=busy))[0], tick.ARCH_WF)), 1)
        one = self.snap("design", ["needs/design-review"], {"reviewer": {"last_run_at": t(300)}}, flight=busy)
        self.assertEqual(self.dispatches(self.decide(one)[0], tick.ARCH_WF), [])
        one["prs"][0]["label_since"] = {"needs/design-review": t(31)}
        self.assertEqual(self.dispatches(self.decide(one)[0], tick.ARCH_WF), [{"role": "reviewer", "reason": "waited"}])
        st = {"reviewer": {"last_run_at": t(40)}}
        one["board"]["body"] = tick.render_body("b", st)
        self.assertEqual(self.dispatches(self.decide(one)[0], tick.ARCH_WF), [])
        capped = {"reviewer": {"last_run_at": t(300)}, "day": {"date": tick.et_date(NOW), "reviewer_runs": 6}}
        self.assertEqual(self.dispatches(self.decide(self.snap("design-gate", ["needs/design-review"], capped,
                                                               flight=busy))[0], tick.ARCH_WF), [])
        item = gate["prs"][0]
        key = tick.item_key({"number": 10, "head_sha": item["head_sha"], "body": item["body"],
                             "labels": item["labels"]})
        seen = {"reviewer": {"last_run_at": t(300), "seen": [key]}}
        self.assertEqual(self.dispatches(self.decide(self.snap("design-gate", ["needs/design-review"], seen,
                                                               flight=busy))[0], tick.ARCH_WF), [])
        running = self.snap("design-gate", ["needs/design-review"], flight=busy + [flight("reviewer gate", tick.ARCH_WF)])
        self.assertEqual(self.dispatches(self.decide(running)[0], tick.ARCH_WF), [])

    def test_architect_not_woken_by_design_items(self):
        snap = snapshot(issues=[issue(1, None, labels=["needs/design-review"]), issue(2, None, labels=["needs/design-review"])],
                        state={"architect": {"last_run_at": t(300)}})
        actions = self.decide(snap)[0]
        self.assertFalse([a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"])
        self.assertNotIn("architect-ready", labels_added(actions, BOARD))


class OwnerTest(Base):
    def test_ping_only_on_change(self):
        snap = snapshot(issues=[issue(1, None, labels=["needs/owner"], title="Pick @someone <b>")])
        actions, _, new = self.decide(snap)
        pings = [a for a in ops(actions, "comment") if a["number"] == BOARD]
        self.assertEqual(len(pings), 1)
        self.assertTrue(pings[0]["body"].startswith(f"@{OWNER} needs you: #1 (Pick (at)someone &lt;b&gt;)"))
        snap["board"]["body"] = tick.render_body("b", new)
        self.assertFalse([a for a in ops(self.decide(snap)[0], "comment") if a["number"] == BOARD])

    def test_owner_answer_goes_to_architect(self):
        item = issue(1, None, labels=["needs/owner"], label_since={"needs/owner": t(60)},
                     last_comment={"author": OWNER, "created_at": t(5)})
        actions, _, _ = self.decide(snapshot(issues=[item], flight=[flight("build #9")]))
        self.assertIn("needs/architect", labels_added(actions, 1))
        self.assertIn({"op": "remove_label", "number": 1, "label": "needs/owner"}, actions)
        self.assertIn({"op": "comment", "number": 1, "body": "Owner answered; Architect to act."}, actions)
        item["last_comment"] = {"author": OWNER, "created_at": t(90)}
        self.assertFalse(labels_added(self.decide(snapshot(issues=[item]))[0], 1))


class BoardReasonsTest(Base):
    """WR-5: owner holds say why, and tracked PR lines name their state."""

    def owner_line(self, item, n=1):
        md = self.decide(snapshot(issues=[item]))[1]
        return next(ln for ln in md.splitlines() if ln.startswith(f"- #{n} "))

    def test_newest_trusted_question_wins(self):
        item = issue(1, None, labels=["needs/owner"], comments=[
            comment("Owner question: old one", 50, OWNER), comment("Owner question: pick A or B?\nmore", 20, OWNER),
            comment("Owner question: from a stranger", 5, "stranger"), comment("Some other note", 2, OWNER)])
        self.assertEqual(self.owner_line(item), "- #1 Task 1: Owner question: pick A or B?")

    def test_question_is_cut_and_made_safe(self):
        item = issue(1, None, labels=["needs/owner"],
                     comments=[comment("Owner question: @bob <b>" + "x" * 200, 20, OWNER)])
        line = self.owner_line(item)
        reason = line[len("- #1 Task 1: "):]
        self.assertEqual(len(reason.replace("(at)", "@").replace("&lt;", "<").replace("&gt;", ">")), 100)
        self.assertTrue(reason.startswith("Owner question: (at)bob &lt;b&gt;x"))

    def test_untrusted_question_is_ignored(self):
        item = issue(1, None, labels=["needs/owner"], comments=[comment("Owner question: sneaky", 5, "stranger")])
        self.assertTrue(self.owner_line(item).endswith(": (no reason recorded)"))

    def test_tick_reason_same_pass(self):
        item = issue(1, "status/queued", depends="none", release="owner")
        md = self.decide(snapshot(issues=[item]))[1]
        self.assertIn("- #1 Task 1: (no reason recorded)", md)  # label without a comment
        # A label and comment planned in the same pass (as add() does) give the reason.
        snap = snapshot(issues=[issue(1, None, labels=["needs/owner"])])
        d = tick._Decider(snap, self.cfg, NOW)
        d.act("add_labels", number=1, labels=["needs/owner"])
        d.act("comment", number=1, body="Seen twice by the Architect and still waiting: x.\nline two")
        self.assertEqual(d.owner_reason(1), "Seen twice by the Architect and still waiting: x.")

    def test_tick_reason_persisted_needs_the_label_correlation(self):
        tick_c = comment("Seen twice by the Architect and still waiting.", 59.5, APP)
        unrelated = comment("Released: dependencies merged.", 300, APP)
        item = issue(1, None, labels=["needs/owner"], label_since={"needs/owner": t(60)},
                     comments=[unrelated, tick_c])
        self.assertEqual(self.owner_line(item), "- #1 Task 1: Seen twice by the Architect and still waiting.")
        item = issue(1, None, labels=["needs/owner"], label_since={"needs/owner": t(60)}, comments=[unrelated])
        self.assertTrue(self.owner_line(item).endswith(": (no reason recorded)"))
        item = issue(1, None, labels=["needs/owner"], comments=[tick_c])  # no label time recorded
        self.assertTrue(self.owner_line(item).endswith(": (no reason recorded)"))

    # --- tracked PR prefixes ---
    def next_of(self, md, n=10):
        return next(ln for ln in md.splitlines() if ln.startswith(f"- #{n} ") and "; next: " in ln).split("; next: ", 1)[1]

    def pr_board(self, *, merge="lead", labels=(), comments=(), state=None, flight_=(), slots=None, **kw):
        snap = snapshot(issues=[issue(1, "status/review", merge=merge)],
                        prs=[pr(10, 1, labels=labels, comments=comments, **kw)], state=state, flight=flight_)
        actions, md, _ = self.decide(snap, **({} if slots is None else {"slots": slots}))
        return actions, md

    def test_in_review(self):
        _, md = self.pr_board(merge="architect")
        self.assertEqual(self.next_of(md), "in review: Architect approval")
        snap = snapshot(issues=[issue(1, "status/review", review="design-gate")], prs=[pr(10, 1)])
        self.assertEqual(self.next_of(self.decide(snap)[1]), "in review: design review (gate)")

    def test_changes_requested_label_and_newer_comment(self):
        _, md = self.pr_board(labels=["changes-requested"], slots=0)  # no slot: the request is still outstanding
        self.assertEqual(self.next_of(md), "changes requested: fixer (review) waits for a slot")
        _, md = self.pr_board(labels=["changes-requested"])  # dispatched in this pass: taken up
        self.assertEqual(self.next_of(md), "correction underway: fixer round 1 (review, standard)")
        # A newer comment than the last dispatch on this head, with an older dispatch outside grace.
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(40)}}
        _, md = self.pr_board(comments=[comment("Changes requested: fix x", 5)], state=st, merge="architect")
        self.assertEqual(self.next_of(md), "changes requested: Architect approval")
        # Once the dispatch is newer than the request it counts as taken up.
        st["fix_dispatched_at"] = {"10": t(2)}
        _, md = self.pr_board(comments=[comment("Changes requested: fix x", 5)], state=st, merge="architect")
        self.assertEqual(self.next_of(md), "correction underway: Architect approval")

    def test_correction_underway(self):
        _, md = self.pr_board(runs=[run(conclusion="failure", run_id=7)], flight_=[flight("fix #1 pr 10")])
        self.assertEqual(self.next_of(md), "correction underway: fixer running")
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(3)}}
        _, md = self.pr_board(runs=[run(conclusion="failure", run_id=7)], state=st)
        self.assertEqual(self.next_of(md), "correction underway: fixer done, no new head")
        st["fix_dispatched_at"] = {"10": t(600)}  # older than claim_grace_minutes
        _, md = self.pr_board(runs=[run(conclusion="failure", run_id=7)], state=st)
        self.assertEqual(self.next_of(md), "fixer done, no new head")

    def test_ready_for_the_owner(self):
        actions, md = self.pr_board(labels=["needs/owner"])
        self.assertEqual(self.next_of(md), "ready for the owner: held (draft or needs label)")
        self.assertFalse(ops(actions, "merge"))
        _, md = self.pr_board(labels=["needs/owner", "needs/lead"])
        self.assertEqual(self.next_of(md), "held (draft or needs label)")

    def test_unchanged_wording_and_decisions(self):
        actions, md = self.pr_board()
        self.assertEqual(self.next_of(md), "merge")
        self.assertEqual(len(ops(actions, "merge")), 1)
        _, md = self.pr_board(runs=[run(status="in_progress")])
        self.assertEqual(self.next_of(md), "wait for the verdict")


class IdempotenceTest(Base):
    def test_second_tick_is_quiet(self):
        snap = snapshot(
            issues=[issue(1, paths="a/**"), issue(2, "status/queued", paths="b/**", depends="#7"),
                    issue(3, "status/review", paths="c/**", merge="architect"),
                    issue(4, None, labels=["needs/owner"]),
                    issue(5, None, labels=["needs/architect"], label_since={"needs/architect": t(50)})],
            prs=[pr(10, 3)],
            deps={"7": {"state": "closed", "state_reason": "completed"}},
            state={"architect": {"last_run_at": t(300)}})
        actions, md, new = self.decide(snap, slots=1)
        self.assertTrue({"dispatch", "set_status", "swap_status", "add_labels", "comment"} <= {a["op"] for a in actions})
        after = apply_to_snapshot(copy.deepcopy(snap), actions, new, md)
        actions2, md2, new2 = self.decide(after, slots=1)
        self.assertEqual(actions2, [])
        after["board"]["body"] = tick.render_body(md2, new2)
        self.assertEqual(self.decide(after, slots=1)[2], new2)  # state settles


    def test_records_of_closed_prs_are_dropped(self):
        st = {"fix_dispatched": {"10": HEAD, "99": HEAD}, "fix_dispatched_at": {"10": t(5), "99": t(500)},
              "merge_failures": {"99": 2}, "unrelated_seen": {"10": t(5), "99": t(9)}}
        snap = snapshot(issues=[issue(3, "status/review")], prs=[pr(10, 3)], state=st)
        _, _, new = self.decide(snap)
        self.assertEqual((new["fix_dispatched"], list(new["fix_dispatched_at"]), new["merge_failures"],
                          list(new["unrelated_seen"])), ({"10": HEAD}, ["10"], {}, ["10"]))

class FakeGH:
    """An in-memory GitHub over a snapshot: apply and write_board change the snapshot's labels, comments, runs
    and board body, so a second pass reads back what the first one really did. `fail(method, path, payload)`
    returns True to make a call raise HTTP 500."""

    def __init__(self, snap, fail=None):
        self.snap, self.fail, self.log = snap, fail or (lambda *a: False), []
        self.items = {i["number"]: i for i in snap["issues"] + snap["prs"]}
        self.items[BOARD] = snap["board"]

    def _item(self, path):
        m = re.search(r"/issues/(\d+)", path)
        return self.items.get(int(m.group(1))) if m else None

    def _check(self, method, path, payload=None):
        self.log.append((method, path, payload))
        if self.fail(method, path, payload):
            raise tick.ghmod.GitHubError(500, "boom", method, path)

    def get(self, path, **kw):
        self._check("GET", path)
        item = self._item(path)
        return [{"name": lb} for lb in item["labels"]] if path.endswith("/labels") else item

    def post(self, path, payload=None):
        self._check("POST", path, payload)
        item = self._item(path)
        if "/dispatches" in path:
            i = payload["inputs"]
            title = (f"{i['mode']} #{i['issue']}" + (f" pr {i['pr']}" if i.get("pr") else "")
                     if "mode" in i else f"{i['role']} {i['reason']}")
            self.snap["runs_in_flight"].append(flight(title, path.rsplit("/", 2)[-2], "queued"))
        elif path.endswith("/labels"):
            item["labels"] = sorted(set(item["labels"]) | set(payload["labels"]))
        elif path.endswith("/comments") and item is not None:
            c = comment(payload["body"], 0)
            item.setdefault("comments", []).append(c)
            item["last_comment"] = {"author": APP, "created_at": c["created_at"]}

    def delete(self, path):
        self._check("DELETE", path)
        item = self._item(path)
        item["labels"] = [lb for lb in item["labels"] if lb != urllib.parse.unquote(path.rsplit("/", 1)[1])]

    def patch(self, path, payload):
        self._check("PATCH", path, payload)
        self.snap["board"]["body"] = payload["body"]

    def dispatched(self, role=None):
        """Inputs of the dispatches made: build-workflow jobs, or the `role` (architect or reviewer) runs."""
        wf = tick.ARCH_WF if role else tick.BUILD_WF
        return [p["inputs"] for m, path, p in self.log
                if f"/{wf}/dispatches" in path and (role is None or p["inputs"]["role"] == role)]


def dispatch_fails(method, path, payload):
    return "/dispatches" in path


class FailedDispatchTest(Base):
    """A failed dispatch leaves nothing that assumed it ran: the next pass retries at the same attempt or round."""

    def pass_(self, snap, fail=None, **cfg_over):
        c = dict(self.cfg, **cfg_over)
        gh = FakeGH(snap, fail)
        actions, md, new = tick.decide(snap, c, NOW)
        results = tick.apply(gh, actions, c)
        tick.write_board(gh, c, snap, md, new, results)
        return gh, tick.read_state(snap["board"]["body"]), snap["board"]["body"]

    def comments_of(self, snap, n):
        return [c["body"] for c in next(i for i in snap["issues"] if i["number"] == n).get("comments", [])]

    def test_build_releases_its_claim_and_retries_same_attempt(self):
        snap = snapshot(issues=[issue(1)])
        gh, _, body = self.pass_(snap, dispatch_fails)
        self.assertEqual(gh.dispatched(), [{"issue": "1", "mode": "build", "tier": "standard", "attempt": "1",
                                            "pr": ""}])
        self.assertEqual(snap["issues"][0]["labels"], ["status/ready"])
        bodies = self.comments_of(snap, 1)
        self.assertTrue(bodies[0].startswith("Claimed: builder/claude;"))
        self.assertEqual(bodies[1], f"Released: dispatch failed; canceled claim {tick.iso(NOW)}")
        self.assertIn("Dispatch failed, retry next tick", body)
        self.assertIn("build #1 attempt 1", body)
        gh2, _, _ = self.pass_(snap)
        self.assertEqual(gh2.dispatched(), [{"issue": "1", "mode": "build", "tier": "standard", "attempt": "1",
                                             "pr": ""}])
        self.assertEqual(snap["issues"][0]["labels"], ["status/in-progress"])
        self.assertIn("branch: task/1-task-1; attempt: 1", self.comments_of(snap, 1)[2])

    def test_build_retry_keeps_attempt_two_and_earlier_branch(self):
        old = [comment(f"Claimed: builder/claude; {t(200)}; expires {t(100)}; branch: task/1-earlier; attempt: 1", 200),
               comment("Released: attempt 1 produced no PR.", 150)]
        snap = snapshot(issues=[issue(1, comments=old)])
        self.pass_(snap, dispatch_fails)
        self.assertEqual(snap["issues"][0]["labels"], ["status/ready"])
        gh, _, _ = self.pass_(snap)
        self.assertEqual([(d["attempt"], d["tier"]) for d in gh.dispatched()], [("2", "heavy")])
        self.assertIn("branch: task/1-earlier; attempt: 2", self.comments_of(snap, 1)[-1])

    def test_build_status_swap_failure_still_releases(self):
        snap = snapshot(issues=[issue(1)])
        gh, _, _ = self.pass_(snap, lambda m, p, pl: m == "POST" and p.endswith("/labels")
                              and pl["labels"] == ["status/in-progress"])
        self.assertEqual(gh.dispatched(), [])
        self.assertIn("Released: dispatch failed", self.comments_of(snap, 1)[-1])
        self.assertEqual(snap["issues"][0]["labels"], ["status/ready"])
        gh, _, _ = self.pass_(snap)
        self.assertEqual([d["attempt"] for d in gh.dispatched()], ["1"])

    def test_claim_post_failure_is_scoped_and_leaves_earlier_claim(self):
        old = [comment(f"Claimed: builder/claude; {t(200)}; expires {t(100)}; branch: task/1-earlier; attempt: 1", 200),
               comment("Released: attempt 1 produced no PR.", 150)]
        snap = snapshot(issues=[issue(1, paths="a/**", order=1, comments=old), issue(2, paths="b/**", order=2)])
        gh, _, body = self.pass_(snap, lambda m, p, pl: m == "POST" and p.endswith("/issues/1/comments"))
        self.assertEqual([d["issue"] for d in gh.dispatched()], ["2"])  # the unrelated build went through
        self.assertEqual(self.comments_of(snap, 1), [c["body"] for c in old])  # no release for a claim never posted
        self.assertEqual(snap["issues"][0]["labels"], ["status/ready"])
        self.assertEqual(snap["issues"][1]["labels"], ["status/in-progress"])
        self.assertIn("build #1 attempt 2", body)
        self.assertNotIn("build #2", body)
        gh, _, _ = self.pass_(snap)
        self.assertEqual([(d["issue"], d["attempt"]) for d in gh.dispatched()], [("1", "2")])

    def test_build_restores_interrupted_priority(self):
        st = {"cooldown": {"since": None, "until": None, "last_probe": None, "interrupted": [2]}}
        snap = snapshot(issues=[issue(1, paths="a/**", order=1), issue(2, paths="b/**", order=9)], state=st)
        _, state, _ = self.pass_(snap, dispatch_fails, slots=1)
        self.assertEqual(state["cooldown"]["interrupted"], [2])
        gh, state, _ = self.pass_(snap, slots=1)
        self.assertEqual([d["issue"] for d in gh.dispatched()], ["2"])
        self.assertEqual(state["cooldown"]["interrupted"], [])

    def fix_snap(self, **kw):
        return FixerTest.snap(self, **kw)

    def test_fix_round_and_records_restored(self):
        snap = self.fix_snap()
        gh, state, body = self.pass_(snap, dispatch_fails)
        self.assertEqual(len(gh.dispatched()), 1)
        self.assertEqual(snap["prs"][0]["labels"], [])
        self.assertNotIn("10", state.get("fix_dispatched", {}))
        self.assertNotIn("10", state.get("fix_dispatched_at", {}))
        self.assertIn("fixer round 1 on PR #10", body)
        gh, state, _ = self.pass_(snap)
        self.assertEqual([(d["attempt"], d["pr"]) for d in gh.dispatched()], [("1", "10")])
        self.assertEqual((snap["prs"][0]["labels"], state["fix_dispatched"]), (["fix-round/1"], {"10": HEAD}))

    def test_fix_review_restores_previous_records_and_changes_requested(self):
        prev = {"fix_dispatched": {"10": "c" * 40}, "fix_dispatched_at": {"10": t(90)}}
        snap = self.fix_snap(labels=["changes-requested", "fix-round/1"], runs=[run()], state=prev,
                             comments=[comment("Changes requested: rename it", 5)])
        gh, state, _ = self.pass_(snap, dispatch_fails)
        self.assertEqual(sorted(snap["prs"][0]["labels"]), ["changes-requested", "fix-round/1"])
        self.assertEqual((state["fix_dispatched"], state["fix_dispatched_at"]),
                         ({"10": "c" * 40}, {"10": t(90)}))
        gh, state, _ = self.pass_(snap)
        self.assertEqual([(d["attempt"], d["reason"]) for d in gh.dispatched()], [("2", "review")])
        self.assertEqual(sorted(snap["prs"][0]["labels"]), ["fix-round/1", "fix-round/2"])

    def test_architect_lock_label_and_count_restored(self):
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        snap = snapshot(issues=items, flight=[flight("build #99 x")], state={"architect": {"last_run_at": t(120)}})
        gh, state, body = self.pass_(snap, dispatch_fails)
        self.assertEqual(gh.dispatched("architect"), [{"role": "architect", "reason": "batch"}])
        self.assertEqual(snap["board"]["labels"], [])
        self.assertEqual(state["architect"].get("dispatched_at"), None)
        self.assertEqual(state["day"]["architect_runs"], 0)
        self.assertIn("Architect run", body)
        gh, state, _ = self.pass_(snap)  # no 120 minute lock, no spent daily run
        self.assertEqual(gh.dispatched("architect"), [{"role": "architect", "reason": "batch"}])
        self.assertEqual((snap["board"]["labels"], state["day"]["architect_runs"]), (["architect-ready"], 1))

    def test_architect_label_failure_skips_dispatch_and_restores(self):
        items = [issue(1, None, labels=["needs/architect"]), issue(2, None, labels=["needs/architect"])]
        snap = snapshot(issues=items, flight=[flight("build #99 x")], state={"architect": {"last_run_at": t(120)}})
        gh, state, _ = self.pass_(snap, lambda m, p, pl: m == "POST" and f"/issues/{BOARD}/labels" in p
                                  and pl["labels"] == ["architect-ready"])
        self.assertEqual(gh.dispatched("architect"), [])
        self.assertEqual((state["architect"].get("dispatched_at"), state["day"]["architect_runs"]), (None, 0))
        gh, _, _ = self.pass_(snap)
        self.assertEqual(len(gh.dispatched("architect")), 1)

    def test_reviewer_timer_and_count_restored(self):
        snap = snapshot(issues=[issue(1, "status/review", review="design-gate")],
                        prs=[pr(10, 1, labels=["needs/design-review"])], flight=[flight("build #99")])
        gh, state, _ = self.pass_(snap, dispatch_fails)
        self.assertEqual(gh.dispatched("reviewer"), [{"role": "reviewer", "reason": "gate"}])
        self.assertEqual((state["reviewer"].get("dispatched_at"), state["day"]["reviewer_runs"]), (None, 0))
        gh, state, _ = self.pass_(snap)
        self.assertEqual(gh.dispatched("reviewer"), [{"role": "reviewer", "reason": "gate"}])
        self.assertEqual(state["day"]["reviewer_runs"], 1)

    def test_probe_timer_restored(self):
        st = {"cooldown": {"since": t(200), "until": None, "last_probe": t(70)}}
        snap = snapshot(state=st, board_labels=["agents/cooldown"])
        gh, state, _ = self.pass_(snap, dispatch_fails)
        self.assertEqual([d["mode"] for d in gh.dispatched()], ["probe"])
        self.assertEqual(state["cooldown"]["last_probe"], t(70))
        gh, state, _ = self.pass_(snap)
        self.assertEqual([d["mode"] for d in gh.dispatched()], ["probe"])
        self.assertEqual(state["cooldown"]["last_probe"], tick.iso(NOW))


class LedgerGh:
    """Board and codex issues only: load_snapshot reads nothing else that these tests need."""

    def __init__(self, board_state):
        self.board = {"number": BOARD, "body": tick.render_body("board", board_state), "labels": []}

    def get(self, path, **kw):
        return self.board if path.endswith(f"/issues/{BOARD}") else {"body": "", "labels": [], "workflow_runs": []}

    def get_all(self, path, **kw):
        return []


class LedgerWindowTest(unittest.TestCase):
    """W-15: the whole ledger is read only while a usage period has not been backfilled yet."""
    PRE, POST = t(900), t(300)  # checkpoints "pre-879" and "post-879"

    def ledger_since(self, state, **cfg_over):
        c = dict(cfg(), **cfg_over)
        with mock.patch.object(tick.ledger, "read", return_value=[]) as read:
            tick.load_snapshot(LedgerGh(state), c, NOW)
        return read.call_args[0][1]

    def test_baseline_equal_to_checkpoint_without_since_uses_window(self):
        # fold_ledger does not add the baseline when it equals a checkpoint's time, so it never writes `since`.
        # load_snapshot must not ask for the whole ledger for it, every tick.
        state = {"last_tick": t(5), "checkpoints": {
            "pre-879": {"start": self.PRE, "jobs": 0}, "post-879": {"start": self.POST, "jobs": 0}}}
        since = self.ledger_since(state, usage_baseline=self.POST,
                                  usage_checkpoints=[{"name": "pre-879", "t": self.PRE},
                                                     {"name": "post-879", "t": self.POST}])
        self.assertEqual(since, tick.iso(NOW - tick.timedelta(hours=6, minutes=5)))

    def test_baseline_matching_no_checkpoint_reads_whole_ledger_once(self):
        state = {"last_tick": t(5), "checkpoints": {"post-879": {"start": self.POST, "jobs": 0}}}
        since = self.ledger_since(state, usage_baseline=self.PRE,
                                  usage_checkpoints=[{"name": "post-879", "t": self.POST}])
        self.assertIsNone(since)


class MeterWindowTest(unittest.TestCase):
    PRE, POST = LedgerWindowTest.PRE, LedgerWindowTest.POST
    ledger_since = LedgerWindowTest.ledger_since

    def test_null_unscanned_meter_reads_whole_ledger_scanned_does_not(self):
        cks = [{"name": "post-879", "t": self.POST}]
        for scanned, expect_whole in ((False, True), (True, False)):
            rec = {"start": self.POST, "jobs": 0, "meter": None, **({"meter_scanned": True} if scanned else {})}
            since = self.ledger_since({"last_tick": t(5), "checkpoints": {"post-879": rec}},
                                      usage_baseline=None, usage_checkpoints=cks)
            self.assertEqual(since is None, expect_whole)


class UpdateConflictExitTest(Base):
    """main() recovers from an expected update_branch conflict and still fails for everything else."""

    MM = "Merge main: no conflicts expected.\n\nSigned: claude-architect, 2026-11-30"

    def run_main(self, update_error=None, other_fails=False, board_fails=False):
        snap = snapshot(issues=[issue(1, "status/review", effort="light")],
                        prs=[pr(10, 1, comments=[comment(self.MM, 2)], runs=[run(conclusion="failure", run_id=77)])])
        if other_fails:
            snap["issues"].append(issue(2, "status/ready"))
        seen = {"states": []}

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                return {"body": snap["board"]["body"]}

            def put(self, path, payload=None):
                if "/update-branch" in path and update_error:
                    raise tick.ghmod.GitHubError(422, update_error, "PUT", path)

            def post(self, path, payload=None):
                if other_fails and (path.endswith("/comments") or path.endswith("/labels")):
                    raise tick.ghmod.GitHubError(500, "boom", "POST", path)
                if board_fails:
                    return None

            def patch(self, path, payload):
                if board_fails:
                    raise tick.ghmod.GitHubError(500, "boom", "PATCH", path)
                seen["states"].append(tick.read_state(payload["body"]))

        with mock.patch.object(tick.ghmod, "GitHub", return_value=GH()), \
                mock.patch.object(tick, "load_snapshot", return_value=snap), \
                mock.patch.object(tick.block, "load_config", return_value=self.cfg), \
                mock.patch.object(tick.ledger, "append"):
            code = tick.main(["--mode", "run"])
        return code, seen["states"]

    def test_conflict_alone_recovers_and_exits_zero(self):
        code, states = self.run_main("Merge conflict between base and head")
        self.assertEqual(code, 0)
        self.assertEqual(len(states), 1)
        self.assertNotIn("10", states[0].get("merge_main", {}))
        self.assertNotIn("10", states[0].get("fix_dispatched", {}))

    def test_other_422_fails(self):
        self.assertEqual(self.run_main("expected_head_sha does not match")[0], 1)

    def test_conflict_with_another_failed_action_fails(self):
        self.assertEqual(self.run_main("Merge conflict between base and head", other_fails=True)[0], 1)

    def test_conflict_with_failed_board_write_fails(self):
        self.assertEqual(self.run_main("Merge conflict between base and head", board_fails=True)[0], 1)

    def test_expected_conflict_needs_422_and_update_branch(self):
        ub = {"op": "update_branch", "pr": 10}
        self.assertTrue(tick.expected_conflict(ub, "PUT /x -> HTTP 422: Merge conflict"))
        self.assertFalse(tick.expected_conflict(ub, "PUT /x -> HTTP 500: merge conflict"))
        self.assertFalse(tick.expected_conflict({"op": "merge"}, "PUT /x -> HTTP 422: merge conflict"))
        self.assertFalse(tick.expected_conflict(ub, None))


class DoctorSettingsWiringTest(Base):
    """Doctor prints the five workflow-settings lines; run mode never reads them."""

    P = {"env": "/repos/{repo}/environments/agents", "br": "/repos/{repo}/branches",
         "wf": "/repos/{repo}/actions/permissions/workflow",
         "fork": "/repos/{repo}/actions/permissions/fork-pr-contributor-approval",
         "req": "/repos/{repo}/branches/main/protection/required_status_checks"}

    def good(self):
        P = self.P
        return {P["env"]: {"deployment_branch_policy": {"protected_branches": True, "custom_branch_policies": False}},
                P["br"]: [{"name": "main"}],
                P["wf"]: {"can_approve_pull_request_reviews": True},
                P["fork"]: {"approval_policy": "all_external_contributors"},
                P["req"]: {"strict": False, "contexts": ["linux-x64"], "checks": [{"context": "linux-x64"}]}}

    def fake(self, data):
        calls = []

        class GH:
            repo = "o/r"

            def _v(self, path):
                calls.append(path)
                if path in data:
                    v = data[path]
                    if isinstance(v, Exception):
                        raise v
                    return v
                if path.endswith("/issues/855") or path.endswith("/issues/856") or path.endswith("/issues/857"):
                    return {"state": "open", "user": {"login": OWNER}, "labels": []}
                if path == "/repos/{repo}":
                    return {"full_name": "o/r"}
                return [{}]

            def get(self, path, **kw):
                return self._v(path)

            def get_all(self, path, max_items=0, **kw):
                return self._v(path)

        return GH(), calls

    def doctor(self, data, expect=None):
        import contextlib
        import io
        gh, calls = self.fake(data)
        c = dict(self.cfg)
        if expect:
            c["doctor_expect"] = dict(c["doctor_expect"], **expect)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf), mock.patch.dict("os.environ", {"OWNER_LOGIN": OWNER, "APP_SLUG": "lab-app"}):
            code = tick.doctor(gh, c, False, True)
        return code, buf.getvalue(), calls

    def settings_lines(self, out):
        keys = ("deployment branches", "Actions can approve", "fork PR", "strict", "required lab/verdict")
        return [ln for ln in out.splitlines() if any(k in ln for k in keys)]

    def test_config_defaults(self):
        self.assertEqual(self.cfg["doctor_expect"], {
            "agents_branches": ["main"], "can_approve_pull_request_reviews": True,
            "fork_pr_approval": "all_external_contributors", "required_checks_strict": False,
            "required_lab_verdict": False})

    def test_five_pass_lines(self):
        code, out, _ = self.doctor(self.good())
        lines = self.settings_lines(out)
        self.assertEqual(len(lines), 5, out)
        self.assertTrue(all("PASS: " in ln for ln in lines), lines)
        self.assertEqual(code, 0, out)

    def test_each_mismatch_is_one_fail(self):
        P = self.P
        cases = {
            "branch": (P["br"], [{"name": "main"}, {"name": "dev"}], "deployment branches"),
            "approve": (P["wf"], {"can_approve_pull_request_reviews": False}, "Actions can approve"),
            "fork": (P["fork"], {"approval_policy": "first_time_contributors"}, "fork PR"),
            "strict": (P["req"], {"strict": True, "contexts": [], "checks": []}, "strict"),
            "verdict_ctx": (P["req"], {"strict": False, "contexts": ["lab/verdict"], "checks": []}, "required lab/verdict"),
            "verdict_chk": (P["req"], {"strict": False, "contexts": [], "checks": [{"context": "lab/verdict"}]},
                            "required lab/verdict"),
        }
        for name, (path, val, word) in cases.items():
            d = self.good()
            d[path] = val
            code, out, _ = self.doctor(d)
            fails = [ln for ln in self.settings_lines(out) if "FAIL: " in ln]
            self.assertEqual(len(fails), 1, (name, out))
            self.assertIn(word, fails[0])
            self.assertEqual(code, 1, name)

    def test_strict_and_verdict_expected_true(self):
        d = self.good()
        d[self.P["req"]] = {"strict": True, "contexts": [], "checks": [{"context": "lab/verdict"}]}
        code, out, _ = self.doctor(d, {"required_checks_strict": True, "required_lab_verdict": True})
        self.assertEqual(code, 0, out)

    def test_denied_read_is_unknown_and_stays_green(self):
        denied = tick.ghmod.GitHubError(403, "Resource not accessible", "GET", "x")
        code, out, _ = self.doctor({p: denied for p in self.P.values()})
        lines = self.settings_lines(out)
        self.assertEqual(len(lines), 5, out)
        self.assertTrue(all("UNKNOWN: needs an admin read" in ln for ln in lines), lines)
        self.assertEqual(code, 0, out)

    def test_missing_field_and_other_error_fail(self):
        for path, val in ((self.P["wf"], {}), (self.P["fork"], tick.ghmod.GitHubError(404, "nf", "GET", "x"))):
            d = self.good()
            d[path] = val
            code, out, _ = self.doctor(d)
            self.assertEqual(code, 1, out)
            self.assertEqual(sum("FAIL: " in ln for ln in self.settings_lines(out)), 1, out)

    def test_run_mode_never_reads_settings(self):
        snap = snapshot()
        paths = []

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                paths.append(path)
                return {"body": snap["board"]["body"]}

            def get_all(self, path, **kw):
                paths.append(path)
                return []

            def put(self, path, payload=None):
                paths.append(path)

            def post(self, path, payload=None):
                paths.append(path)

            def patch(self, path, payload):
                paths.append(path)

        with mock.patch.object(tick.ghmod, "GitHub", return_value=GH()), \
                mock.patch.object(tick, "load_snapshot", return_value=snap), \
                mock.patch.object(tick.block, "load_config", return_value=self.cfg), \
                mock.patch.object(tick, "doctor", side_effect=AssertionError("doctor in run mode")), \
                mock.patch.object(tick.ledger, "append"):
            tick.main(["--mode", "run"])
        banned = ("environments/", "actions/permissions", "protection", "/branches")
        self.assertFalse([p for p in paths if any(b in p for b in banned)], paths)


class SnapshotRaceTest(Base):
    def test_run_read_before_prs_so_a_new_pr_protects_the_claim(self):
        """The build run is in flight when runs are read; its PR opens before the PR list is read."""
        order = []

        class GH:
            repo = "o/r"
            opened = False

            def get(self, path, **kw):
                if "/actions/workflows/" in path:
                    order.append("runs")
                    if path.endswith(tick.BUILD_WF + "/runs"):
                        return {"workflow_runs": [{"status": "in_progress", "display_title": "build #1 Task 1",
                                                   "created_at": t(5)}]}
                    return {"workflow_runs": []}
                return {"body": "", "labels": [], "mergeable_state": "clean", "committer": {"date": t(60)},
                        "statuses": [], "workflow_runs": []}

            def get_all(self, path, **kw):
                if path.endswith("/issues"):
                    return [{"number": 1, "title": "T", "body": issue(1)["body"], "user": {"login": OWNER},
                             "labels": [{"name": "status/in-progress"}], "updated_at": t(60)}]
                if path.endswith("/pulls"):
                    order.append("prs")
                    return [{"number": 10, "title": "P", "body": "Closes #1", "labels": [], "user": {"login": APP},
                             "head": {"ref": "task/1-task-1", "sha": HEAD, "repo": {"full_name": "o/r"}},
                             "updated_at": t(1)}]
                if path.endswith("/issues/1/timeline"):
                    return [{"event": "commented", "id": 1, "user": {"login": APP}, "created_at": t(30),
                             "body": claim(1)["body"]}]
                return []

        with mock.patch.object(tick.ledger, "read", return_value=[]), \
                mock.patch.object(tick.ghmod, "is_trusted", side_effect=lambda u: u in (OWNER, APP)):
            snap = tick.load_snapshot(GH(), self.cfg, NOW)
        self.assertLess(order.index("runs"), order.index("prs"))
        self.assertEqual([r["display_title"] for r in snap["runs_in_flight"]], ["build #1 Task 1"])
        actions, _, _ = self.decide(snapshot(issues=[issue(1, "status/in-progress", comments=[claim(1, minutes_ago=30)])],
                                             prs=[pr(10, 1)], flight=[]))
        self.assertFalse([a for a in actions if a.get("number") == 1 and (
            a.get("to") in ("status/ready", "status/blocked") or "produced no PR" in a.get("body", ""))])


class PendingAgeTest(Base):
    def stuck(self, *runs_, state=None, no_head_time=False, **kw):
        p = pr(10, 1, runs=list(runs_), **kw)
        if no_head_time:
            p["head_pushed_at"] = None
        snap = snapshot(issues=[issue(1, "status/review")], prs=[p], state=state)
        actions, _, new = self.decide(snap)
        return "needs/lead" in labels_added(actions, 10), actions

    def test_first_sighting_with_an_old_run_escalates(self):
        flagged, actions = self.stuck(run(status="queued", minutes_ago=200))
        self.assertTrue(flagged)
        self.assertTrue([a for a in actions if a["op"] == "comment" and "Verdict stuck pending" in a["body"]])

    def test_recent_run_does_not(self):
        self.assertFalse(self.stuck(run(status="in_progress", minutes_ago=20))[0])

    def test_unrelated_old_run_is_ignored(self):
        self.assertFalse(self.stuck(run(status="in_progress", minutes_ago=20),
                                    run(name="Docs", status="queued", minutes_ago=500, run_id=2))[0])

    def test_superseded_old_run_is_ignored(self):
        self.assertFalse(self.stuck(run(status="queued", minutes_ago=500, run_id=1),
                                    run(status="in_progress", minutes_ago=10, run_id=2))[0])

    def test_bad_run_time_falls_back_to_head_pushed_at(self):
        bad = run(status="queued")
        bad["created_at"] = "not a time"
        self.assertFalse(self.stuck(bad)[0])
        self.assertTrue(self.stuck(bad, pushed_minutes_ago=200)[0])
        self.assertFalse(self.stuck(run(status="completed", conclusion="success", minutes_ago=500))[0])

    def test_no_runs_old_head_escalates_on_first_sighting(self):
        flagged, actions = self.stuck(pushed_minutes_ago=200)
        self.assertTrue(flagged)
        self.assertTrue([a for a in actions if a["op"] == "comment"
                         and "with no relevant run in progress" in a["body"]])

    def test_no_runs_recent_head_does_not(self):
        self.assertFalse(self.stuck(pushed_minutes_ago=20)[0])

    def test_no_runs_no_head_time_falls_back_to_pending_seen(self):
        old = {"pending_seen": {HEAD: t(200)}}
        self.assertTrue(self.stuck(no_head_time=True, state=old)[0])
        self.assertFalse(self.stuck(no_head_time=True, state={"pending_seen": {HEAD: t(20)}})[0])


class UsageCheckpointConfigTest(unittest.TestCase):
    """The shipped config lists the named usage checkpoints in time order (0032 Stage 2)."""

    def test_checkpoints_in_time_order_with_plan_0032_last(self):
        import json
        import os
        path = os.path.join(os.path.dirname(__file__), "..", "config.json")
        with open(path, encoding="utf-8") as f:
            cks = json.load(f)["usage_checkpoints"]
        self.assertEqual([c["name"] for c in cks], ["post-879", "plan-0028", "plan-0032"])
        self.assertEqual(cks[-1], {"name": "plan-0032", "t": "2026-12-02T05:08:18Z"})
        times = [c["t"] for c in cks]
        self.assertEqual(times, sorted(times))


if __name__ == "__main__":
    unittest.main()


class ChangedPathsVerdictTest(Base):
    """WR-7: the changed paths reach verdict.compute; unknown paths take the Lab CI settle fallback."""

    def state(self, changed, runs, pushed=600):
        p = pr(10, 1, runs=runs, pushed_minutes_ago=pushed)
        p["changed_paths"] = changed
        actions, _, _ = self.decide(snapshot(issues=[issue(1, "status/review")], prs=[p]))
        return [a["state"] for a in ops(actions, "set_status")][-1]

    def test_known_paths_wait_for_a_matching_workflow(self):
        self.assertEqual(self.state(["engine/a.cpp"], [run(minutes_ago=500)]), "pending")
        golden = run(self.cfg["verdict_optional_workflows"][0], run_id=2)
        m1 = run(self.cfg["verdict_optional_workflows"][1], run_id=3)
        self.assertEqual(self.state(["engine/a.cpp"], [run(minutes_ago=500), golden, m1]), "success")

    def test_docs_only_head_is_green_at_once(self):
        self.assertEqual(self.state(["docs/a.md"], [run(minutes_ago=0)], pushed=0), "success")
        self.assertEqual(self.state([], [run(minutes_ago=0)], pushed=0), "success")

    def test_unknown_paths_settle_from_lab_ci_time(self):
        self.assertEqual(self.state(None, [run(minutes_ago=1)]), "pending")
        self.assertEqual(self.state(None, [run(minutes_ago=5)], pushed=0), "success")


class ChangedPathsSnapshotTest(unittest.TestCase):
    def load(self, pulls, files, second=None, fail_files=False):
        """pulls: single-PR payload; second: payload on the re-read (default the same)."""
        calls = []

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                if path.endswith("/pulls/10"):
                    calls.append("pull")
                    return pulls if calls.count("pull") == 1 or second is None else second
                return {"body": "", "labels": [], "committer": {"date": t(60)}, "statuses": [], "workflow_runs": []}

            def get_all(self, path, **kw):
                if path.endswith("/pulls"):
                    return [{"number": 10, "title": "P", "body": "", "labels": [], "user": {"login": APP},
                             "head": {"ref": "task/1-x", "sha": HEAD, "repo": {"full_name": "o/r"}},
                             "updated_at": t(1)}]
                if path.endswith("/pulls/10/files"):
                    if fail_files:
                        raise tick.ghmod.GitHubError(500, "boom", "GET", path)
                    return files
                return []

        with mock.patch.object(tick.ledger, "read", return_value=[]), \
                mock.patch.object(tick.ghmod, "is_trusted", side_effect=lambda u: u in (OWNER, APP)):
            snap = tick.load_snapshot(GH(), cfg(), NOW)
        return snap["prs"][0]["changed_paths"], snap["prs"][0]["head_pushed_at"]

    def info(self, n, sha=HEAD):
        return {"mergeable_state": "clean", "changed_files": n, "head": {"sha": sha}}

    def test_complete_list_is_known_and_commit_date_kept(self):
        paths, pushed = self.load(self.info(2), [{"filename": "a"}, {"filename": "b", "previous_filename": "c"}])
        self.assertEqual(paths, ["a", "b", "c"])
        self.assertEqual(pushed, t(60))

    def test_confirmed_empty_list_is_known(self):
        self.assertEqual(self.load(self.info(0), [])[0], [])

    def test_partial_unavailable_malformed_or_racing_is_unknown(self):
        self.assertIsNone(self.load(self.info(3), [{"filename": "a"}])[0])          # truncated
        self.assertIsNone(self.load(self.info(1), [{"filename": "a"}], fail_files=True)[0])
        self.assertIsNone(self.load(self.info(1), [{"name": "a"}])[0])              # malformed
        self.assertIsNone(self.load({"mergeable_state": "clean"}, [])[0])           # no changed_files
        self.assertIsNone(self.load(self.info(1, sha="b" * 40), [{"filename": "a"}])[0])  # head differs
        self.assertIsNone(self.load(self.info(1), [{"filename": "a"}], second=self.info(1, "c" * 40))[0])


class V2FoldTest(Base):
    """WR-9: a v2 event ID folds once (checkpoints, usage, cooldown, roles); legacy lines fold as before."""

    def v2(self, cid, eid, mins=30, **over):
        ln = {"_comment_id": cid, "v": 2, "event_id": eid, "t": t(mins), "kind": "job", "role": "builder",
              "issue": 3, "cost_usd": 1.0, "tokens": {"input": 10, "output": 5}}
        ln.update(over)
        return ln

    def test_duplicates_with_different_comment_ids_fold_once_in_one_pass(self):
        lines = [self.v2(5, "9:1"), self.v2(6, "9:1"), self.v2(7, "9:2")]
        _, _, new = self.decide(snapshot(issues=[issue(1)], ledger=lines))
        self.assertEqual((new["week"]["jobs"], new["week"]["tokens"], new["week"]["cost_usd"]), (2, 30, 2.0))
        self.assertEqual(new["ledger_cursor"], 7)  # the duplicate still moves the cursor
        self.assertEqual(new["week"]["event_ids"], ["9:1", "9:2"])

    def test_duplicate_across_two_passes_and_cursor_advances(self):
        snap = snapshot(issues=[issue(1)], ledger=[self.v2(5, "9:1")])
        _, _, first = self.decide(snap)
        again = dict(snap, board=snapshot(state=first)["board"], ledger=[self.v2(6, "9:1")])
        _, _, second = self.decide(again)
        self.assertEqual((second["week"]["jobs"], second["week"]["tokens"]), (1, 15))
        self.assertEqual(second["ledger_cursor"], 6)
        self.assertEqual(second["day"]["jobs"], 1)

    def test_duplicate_limit_hit_and_architect_fold_once(self):
        limit = self.v2(5, "9:1", limit={"hit": True, "resets_at": t(-60), "text": "5h"})
        _, _, first = self.decide(snapshot(issues=[issue(1)], ledger=[limit]))
        self.assertEqual(first["cooldown"]["interrupted"], [3])
        arch = self.v2(7, "8:architect", kind="architect", role="architect", seen=["1:x:"])
        _, _, new = self.decide(snapshot(issues=[issue(1)], state=first, ledger=[arch, dict(arch, _comment_id=8)]))
        self.assertEqual((new["week"]["jobs"], new["ledger_cursor"]), (2, 8))

    def test_event_ids_are_bounded_and_resend_of_a_newest_id_folds_once(self):
        lines = [self.v2(i, f"9:{i}") for i in range(1, 1001)]
        snap = snapshot(issues=[issue(1)], ledger=lines)
        _, _, first = self.decide(snap)
        self.assertLessEqual(len(first["week"]["event_ids"]), tick.EVENT_ID_CAP)
        self.assertEqual((first["week"]["jobs"], first["week"]["tokens"]), (1000, 15000))
        again = dict(snap, board=snapshot(state=first)["board"], ledger=[self.v2(1001, "9:1000")])
        _, _, second = self.decide(again)
        self.assertEqual((second["week"]["jobs"], second["week"]["tokens"]), (1000, 15000))
        self.assertEqual(second["ledger_cursor"], 1001)

    def test_week_rollover_expires_ids(self):
        snap = snapshot(issues=[issue(1)], ledger=[self.v2(5, "9:1")])
        _, _, first = self.decide(snap)
        later_now = NOW + tick.timedelta(days=7)
        line = self.v2(6, "9:1", mins=-7 * 24 * 60 + 30)
        later = tick.decide(dict(snap, board=snapshot(state=first)["board"], ledger=[line]), self.cfg, later_now)[2]
        self.assertNotEqual(later["week"]["start"], first["week"]["start"])
        self.assertEqual(later["week"]["jobs"], 1)  # a new week counts it again; the old IDs are gone
        self.assertEqual(later["week"]["event_ids"], ["9:1"])

    def test_checkpoint_replay_dedupes_within_the_read_and_keeps_old_totals(self):
        lines = [self.v2(1, "7:1", mins=80), self.v2(2, "7:1", mins=79), self.v2(3, "7:2", mins=20)]
        cks = [{"name": "a", "t": t(100)}]
        _, _, new = self.decide(snapshot(issues=[issue(1)], state={"ledger_cursor": 2}, ledger=lines),
                                usage_baseline=None, usage_checkpoints=cks)
        self.assertEqual((new["checkpoints"]["a"]["jobs"], new["checkpoints"]["a"]["tokens"]), (2, 30))
        # only comment 3 is new for the week: the old ones keep their previously folded totals
        self.assertEqual((new["week"]["jobs"], new["ledger_cursor"]), (1, 3))

    def test_unreported_usage_is_null_not_zero_and_zero_is_a_measurement(self):
        manual_like = self.v2(5, "9:1", tokens=None, cost_usd=None)
        zero = self.v2(6, "9:2", tokens={"input": 0, "output": 0})
        _, _, new = self.decide(snapshot(issues=[issue(1)], ledger=[manual_like]))
        self.assertEqual((new["week"]["jobs"], new["week"]["tokens"], new["week"]["tokens_unreported"]), (1, 0, 1))
        _, _, new = self.decide(snapshot(issues=[issue(1)], ledger=[zero]))
        self.assertEqual((new["week"]["jobs"], new["week"]["tokens"]), (1, 0))
        self.assertNotIn("tokens_unreported", new["week"])  # reported zeros: measured

    def test_manual_v2_lines_still_do_not_fold(self):
        man = self.v2(5, "loc-1:builder", kind="manual", tokens=None)
        _, _, new = self.decide(snapshot(issues=[issue(1)], ledger=[man]))
        self.assertEqual((new["week"]["jobs"], new["ledger_cursor"]), (0, 5))

    def test_legacy_lines_golden_totals(self):
        # Old line shapes, sanitized. Totals match what Tick produced before WR-9 (no `v`, no IDs).
        def job(cid, mins, **kw):
            return {"_comment_id": cid, "t": t(mins), "kind": "job", "role": "builder", "issue": 3, **kw}
        lines = [job(1, 600, tokens={"input": 100, "output": 9}, cost_usd=0.5),
                 job(2, 30, tokens={"input": 10, "output": 5, "cache_read": 20}, cost_usd=1.25),
                 job(3, 30, tokens={"input": 10, "output": 5, "cache_read": 20}, cost_usd=1.25),  # same figures: both count
                 job(4, 20, tokens=None, cost_usd="n/a"),
                 {"_comment_id": 5, "t": t(10), "kind": "manual", "role": "builder", "tokens": None},
                 {"_comment_id": 6, "t": t(5), "kind": "tick", "ops": []}]
        cks = [{"name": "a", "t": t(100)}]
        _, _, new = self.decide(snapshot(issues=[issue(1)], ledger=lines), usage_baseline=None, usage_checkpoints=cks)
        self.assertEqual(new["week"], {"start": new["week"]["start"], "jobs": 4, "tokens": 179, "output": 19,
                                       "cache_read": 40, "cost_usd": 3.0})
        self.assertEqual(new["day"]["jobs"], 4)
        self.assertEqual(new["checkpoints"]["a"], {"start": t(100), "jobs": 3, "tokens": 70, "output": 10,
                                                   "cache_read": 40, "meter": None})
        self.assertEqual(new["ledger_cursor"], 6)


class UnlistedIssueGh:
    """GitHub whose open-issue list omits open issues that a direct read returns (2026-12-02, #1233)."""

    def __init__(self, board_state, listed, direct, events=()):
        self.board = {"number": BOARD, "body": tick.render_body("board", board_state), "labels": []}
        self.listed, self.direct, self.events, self.read = listed, direct, list(events), []
        self.repo = "o/r"

    def get(self, path, **kw):
        if path.endswith(f"/issues/{BOARD}"):
            return self.board
        n = path.rsplit("/", 1)[-1]
        if "/issues/" in path and n.isdigit() and int(n) not in (856, 857):
            self.read.append(int(n))
            if int(n) in self.direct:
                return self.direct[int(n)]
            raise tick.ghmod.GitHubError(404, "nf", "GET", path)
        return {"body": "", "labels": [], "workflow_runs": []}

    def get_all(self, path, **kw):
        if path.endswith("/issues"):
            return self.listed
        if path.endswith("/issues/events"):
            return self.events
        return []


def raw_issue(n, state="open", status="status/queued", body=None, pr_=False):
    out = {"number": n, "title": f"Task {n}", "state": state, "body": body if body is not None else "",
           "labels": [{"name": status}], "user": {"login": OWNER}, "updated_at": t(30), "created_at": t(40)}
    if pr_:
        out["pull_request"] = {}
    return out


class UnlistedIssueTest(Base):
    def load(self, gh):
        with mock.patch.object(tick.ledger, "read", return_value=[]):
            return tick.load_snapshot(gh, self.cfg, NOW)

    def test_issue_in_recent_events_but_not_in_list_is_read_directly(self):
        ev = [{"event": "labeled", "created_at": t(20), "issue": {"number": 1233, "state": "open"}},
              {"event": "labeled", "created_at": t(21), "issue": {"number": 1240, "state": "open", "pull_request": {}}},
              {"event": "closed", "created_at": t(22), "issue": {"number": 1229, "state": "closed"}}]
        gh = UnlistedIssueGh({"last_tick": t(5)}, [raw_issue(1232)], {1233: raw_issue(1233)}, ev)
        snap = self.load(gh)
        self.assertEqual([i["number"] for i in snap["issues"]], [1232, 1233])
        self.assertEqual(snap["unlisted"], [1233])
        self.assertEqual(gh.read, [1233])  # no read for the PR or the closed issue

    def test_events_older_than_the_window_are_ignored(self):
        ev = [{"event": "labeled", "created_at": t(5 + 6 * 60 + 1), "issue": {"number": 1233, "state": "open"}}]
        gh = UnlistedIssueGh({"last_tick": t(5)}, [], {1233: raw_issue(1233)}, ev)
        self.assertEqual(self.load(gh)["unlisted"], [])

    def test_open_dependency_missing_from_list_is_recovered(self):
        body = block_body(depends="#1233")
        gh = UnlistedIssueGh({}, [raw_issue(1234, body=body)], {1233: raw_issue(1233)})
        snap = self.load(gh)
        self.assertEqual(snap["unlisted"], [1233])
        self.assertNotIn("1233", snap["deps"])  # open: an issue, not a closed dependency

    def test_remembered_issue_stays_until_closed_or_listed(self):
        gh = UnlistedIssueGh({"unlisted": [1235, 1236]}, [raw_issue(1236)],
                             {1235: raw_issue(1235), 1236: raw_issue(1236)})
        self.assertEqual(self.load(gh)["unlisted"], [1235])
        gh = UnlistedIssueGh({"unlisted": [1235]}, [], {1235: raw_issue(1235, state="closed")})
        snap = self.load(gh)
        self.assertEqual((snap["unlisted"], snap["issues"]), ([], []))

    def test_recovered_issue_is_released_and_remembered(self):
        snap = snapshot(issues=[issue(1233, "status/queued")])
        snap["unlisted"] = [1233]
        actions, md, new = self.decide(snap)
        self.assertEqual(new["unlisted"], [1233])
        self.assertIn("Missing from GitHub's issue list (read directly):** #1233", md)
        self.assertIn(1233, [a["number"] for a in ops(actions, "swap_status")]
                      + [a["number"] for a in ops(actions, "add_labels")])
        snap = snapshot(issues=[issue(1233, "status/queued")], state={"unlisted": [1233]})
        _, md, new = self.decide(snap)
        self.assertNotIn("unlisted", new)
        self.assertNotIn("Missing from GitHub", md)

    def test_events_read_failure_does_not_stop_the_tick(self):
        class Failing(UnlistedIssueGh):
            def get_all(self, path, **kw):
                if path.endswith("/issues/events"):
                    raise tick.ghmod.GitHubError(502, "bad", "GET", path)
                return super().get_all(path, **kw)
        self.assertEqual(self.load(Failing({}, [raw_issue(1)], {}))["unlisted"], [])

    def test_recovery_rotates_and_keeps_unsampled_open_ids_without_dispatch(self):
        ids = list(range(1300, 1345))
        gh = UnlistedIssueGh({'unlisted': ids[:40]}, [],
                             {n: raw_issue(n) for n in ids},
                             [{'created_at': t(1), 'issue': raw_issue(n)} for n in ids[40:]])
        first = self.load(gh)
        self.assertEqual(len(gh.read), 40)
        self.assertIn(1344, [i['number'] for i in first['issues']])  # new IDs are reserved reads
        self.assertTrue(first['unlisted_unresolved'])  # known IDs not read this tick hold dispatch
        _, _, state = self.decide(first)
        gh2 = UnlistedIssueGh(state, [], gh.direct)
        second = self.load(gh2)
        self.assertEqual(len(gh2.read), 40)
        # 45 open IDs exceed the 40-read budget: five stay unread each tick, so dispatch stays held
        self.assertEqual(second['unlisted_unresolved'], [1330, 1331, 1332, 1333, 1334])
        _, _, state2 = self.decide(second)
        self.assertEqual(state2['unlisted'], ids)

    def test_unresolved_candidate_holds_overlapping_dispatch_until_read(self):
        """SR16: an omitted in-progress task outside the read budget must still keep its paths busy."""
        omitted = list(range(2000, 2041))  # 41 omitted open issues, one of them running engine/** work
        direct = {n: raw_issue(n, status='status/in-progress', body=block_body(paths='engine/**'))
                  for n in omitted}
        ready = raw_issue(1, status='status/ready', body=block_body(paths='engine/a/x.cpp'))
        gh = UnlistedIssueGh({'unlisted': omitted}, [ready], direct)
        first = self.load(gh)
        self.assertEqual(len(gh.read), 40)
        self.assertEqual(first['unlisted_unresolved'], [2040])
        snap = snapshot(issues=[issue(1, 'status/ready', paths='engine/a/x.cpp')])
        snap['unlisted_unresolved'] = [2040]
        actions, md, _ = self.decide(snap)
        self.assertEqual(self.dispatches(actions), [])
        self.assertIn('issue recovery incomplete', md)
        self.assertIn('Issue recovery incomplete', md)
        snap['unlisted_unresolved'] = []
        self.assertEqual(len(self.dispatches(self.decide(snap)[0])), 1)

    def test_transient_read_error_keeps_candidate_holds_dispatch_and_does_not_stop_the_tick(self):
        class Flaky(UnlistedIssueGh):
            def get(self, path, **kw):
                if path.endswith('/issues/1300'):
                    raise tick.ghmod.GitHubError(502, 'bad', 'GET', path)
                return super().get(path, **kw)
        gh = Flaky({'unlisted': [1300, 1301]}, [], {1300: raw_issue(1300), 1301: raw_issue(1301)})
        snap = self.load(gh)
        self.assertEqual(snap['unlisted'], [1301])
        self.assertEqual(snap['unlisted_unresolved'], [1300])
        self.assertEqual(snap['unlisted_recovery']['unlisted'], [1300, 1301])  # still remembered

    def test_404_on_once_open_issue_never_expires_the_hold(self):
        state = {'unlisted': [1300]}
        for _ in range(tick.UNLISTED_MISSES + 2):
            snap = self.load(UnlistedIssueGh(state, [], {}))
            self.assertEqual(snap['unlisted_unresolved'], [1300])
            _, _, state = self.decide(snap)
        self.assertEqual(state['unlisted'], [1300])  # only a successful read that says closed clears it
        snap = self.load(UnlistedIssueGh(state, [], {1300: raw_issue(1300, state='closed')}))
        self.assertEqual(snap['unlisted_unresolved'], [])

    def test_open_event_beyond_budget_or_404_holds_dispatch_after_the_event_ages_out(self):
        ids = list(range(1300, 1345))  # 45 open-event candidates, 40 reads
        ev = [{'created_at': t(1), 'issue': raw_issue(n)} for n in ids]
        gh = UnlistedIssueGh({}, [], {n: raw_issue(n) for n in ids if n != 1344}, ev)
        first = self.load(gh)
        self.assertEqual(len(gh.read), 40)
        self.assertEqual(first['unlisted_unresolved'], [1340, 1341, 1342, 1343, 1344])
        _, _, state = self.decide(first)
        for _ in range(3):  # the events are gone; 1344 keeps 404ing
            snap = self.load(UnlistedIssueGh(state, [], {n: raw_issue(n) for n in ids if n != 1344}))
            self.assertIn(1344, snap['unlisted_unresolved'])
            _, _, state = self.decide(snap)
        self.assertIn(1344, state['unlisted'])

    def test_known_overflow_leaves_a_sticky_hold(self):
        ids = list(range(5000, 5000 + tick.UNLISTED_KNOWN_MAX + 3))
        snap = self.load(UnlistedIssueGh({'unlisted': ids}, [], {n: raw_issue(n) for n in ids}))
        self.assertIn(0, snap['unlisted_unresolved'])
        self.assertTrue(snap['unlisted_recovery']['unlisted_overflow'])
        _, _, state = self.decide(snap)
        keep = state['unlisted']
        snap2 = self.load(UnlistedIssueGh(state, [], {n: raw_issue(n) for n in ids}))
        self.assertIn(0, snap2['unlisted_unresolved'])  # still held although nothing is cut now
        self.assertEqual(snap2['unlisted_recovery']['unlisted'], keep)

    def test_ready_tasks_are_not_advertised_as_dispatchable_while_recovery_holds_them(self):
        snap = snapshot(issues=[issue(1, 'status/ready', paths='apps/**'),
                                issue(2, 'status/in-progress', paths='host/**', comments=[claim(2, minutes_ago=1)])])
        self.assertIn('2 of 3 slots can start', self.decide(snap, slots=3)[1])
        snap['unlisted_unresolved'] = [9]
        self.assertIn('1 of 3 slots can start', self.decide(snap, slots=3)[1])  # only the running task counts

    def test_never_confirmed_hint_does_not_hold_dispatch_and_expires(self):
        state = {'unlisted_pending': [1300]}
        for _ in range(tick.UNLISTED_MISSES):
            snap = self.load(UnlistedIssueGh(state, [], {}))
            self.assertEqual(snap['unlisted_unresolved'], [])
            _, _, state = self.decide(snap)
        self.assertNotIn('unlisted_pending', state)

    def test_saved_recovery_sets_are_bounded_and_not_duplicated(self):
        ids = list(range(3000, 3000 + 3 * tick.UNLISTED_KEEP))
        gh = UnlistedIssueGh({'unlisted_pending': ids}, [], {})
        snap = self.load(gh)
        rec = snap['unlisted_recovery']
        self.assertLessEqual(len(rec['unlisted_pending']), tick.UNLISTED_KEEP)
        self.assertFalse(set(rec.get('unlisted', [])) & set(rec['unlisted_pending']))
        self.assertTrue(snap['unlisted_unresolved'])  # what was cut is reported, not silently dropped

    def test_closed_dependency_backlog_does_not_starve_event_candidate(self):
        ids = list(range(1300, 1345))
        body = block_body(depends=', '.join(f'#{n}' for n in ids))
        direct = {n: raw_issue(n, state='closed') for n in ids}
        direct[1400] = raw_issue(1400)
        gh = UnlistedIssueGh({}, [raw_issue(1500, body=body)], direct,
                             [{'created_at': t(1), 'issue': raw_issue(1400)}])
        snap = self.load(gh)
        _, _, state = self.decide(snap)
        gh2 = UnlistedIssueGh(state, gh.listed, direct)
        self.assertIn(1400, self.load(gh2)['unlisted'])
        self.assertEqual(len(gh.read), len(set(gh.read)))
        self.assertEqual(len(gh2.read), len(set(gh2.read)))

    def test_dependency_results_are_reused_with_state_reason(self):
        direct = {1300: {**raw_issue(1300, state='closed'), 'state_reason': 'completed'},
                  1301: {**raw_issue(1301, state='closed'), 'state_reason': 'not_planned'}}
        gh = UnlistedIssueGh({}, [raw_issue(1500, body=block_body(depends='#1300, #1301, #1302'))], direct)
        snap = self.load(gh)
        self.assertEqual(sorted(gh.read), [1300, 1301, 1302])
        self.assertEqual(snap['deps'], {'1300': {'state': 'closed', 'state_reason': 'completed'},
                                     '1301': {'state': 'closed', 'state_reason': 'not_planned'},
                                     '1302': {'state': 'missing', 'state_reason': None}})

    def test_missing_read_retains_discovery_hint_without_authorizing_work(self):
        gh = UnlistedIssueGh({'unlisted': [1300]}, [], {})
        snap = self.load(gh)
        self.assertEqual(snap['issues'], [])
        _, _, state = self.decide(snap)
        self.assertEqual(state['unlisted'], [1300])
        gh2 = UnlistedIssueGh(state, [], {1300: raw_issue(1300)})
        self.assertEqual(self.load(gh2)['unlisted'], [1300])
