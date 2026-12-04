# SPDX-License-Identifier: GPL-3.0-only
"""Tick scenarios (proposal 0027 section 7, task W-4): `decide` run tick after tick against a simulator.

Every scenario ends in the state it expects (a) and then asserts silence (c). The simulator checks, on every
tick, that no action repeats without an outside event (b) and that at most `slots` jobs run (d)."""
import unittest

import helpers as H
import sim
import tick


def titles(s: sim.Sim) -> list[str]:
    return [d["title"] for d in s.dispatched]


class FakeGh:
    def __init__(self, listed, closers):
        self.listed, self.closers = listed, closers

    def get_all(self, path, **kw):
        return [dict(i) for i in self.listed.get(kw["labels"], [])]

    def get(self, path, **kw):
        n = int(path.rsplit("/", 1)[1])
        return {"number": n, "closed_by": {"login": self.closers[n]}}


class OwnerClosed(unittest.TestCase):
    def test_closer_comes_from_single_issue_get(self):
        item = {"number": 7, "closed_at": "2026-11-30T10:00:00Z"}  # no closed_by in the list
        gh = FakeGh({"owner-decides": [item], "needs/owner": [dict(item), {"number": 8, "closed_at": "x", "pull_request": {}}]},
                    {7: H.OWNER})
        got = tick._owner_closed(gh, "2026-11-30T00:00:00Z")
        self.assertEqual(got, [{"number": 7, "closed_at": "2026-11-30T10:00:00Z", "closed_by": H.OWNER}])

    def test_other_closer_is_recorded(self):
        gh = FakeGh({"needs/owner": [{"number": 9, "closed_at": "2026-11-30T10:00:00Z"}]}, {9: "someone"})
        self.assertEqual(tick._owner_closed(gh, "s")[0]["closed_by"], "someone")


class Scenarios(unittest.TestCase):
    def green(self, s: sim.Sim, pr: int) -> None:
        s.ci(pr, "success")
        s.advance(4)  # past verdict_settle_seconds

    def test_1_queued_to_merged_releases_dependant(self):
        s = sim.Sim()
        s.task(1, status="status/queued", paths="engine/a/**")
        s.task(2, status="status/queued", paths="engine/b/**", depends="#1")
        s.settle()
        self.assertEqual(s.status(1), "status/in-progress")
        self.assertEqual(s.status(2), "status/queued")
        self.assertEqual([t.split(" attempt")[0] for t in titles(s)], ["build #1"])
        s.quiet()
        pr = s.job_opened_pr(1)
        s.settle()
        self.assertEqual(s.status(1), "status/review")
        self.assertEqual(s.pr(pr["number"])["verdict"]["state"], "pending")
        self.assertEqual(s.ops("merge"), [])
        self.green(s, pr["number"])
        s.settle()
        self.assertEqual(s.merged, [pr["number"]])
        self.assertEqual(s.status(2), "status/in-progress")  # released and dispatched
        self.assertEqual([t.split(" attempt")[0] for t in titles(s)], ["build #1", "build #2"])
        self.assertEqual(len(s.ops("merge")), 1)
        s.quiet()

    def test_2_red_fixer_green_merged(self):
        s = sim.Sim()
        s.task(1)
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        s.ci(pr, "failure")
        s.settle()
        self.assertIn("fix-round/1", s.labels(pr))
        self.assertEqual([t.split(" attempt")[0] for t in titles(s)], ["build #1", f"fix #1 pr {pr}"])
        s.quiet()
        s.fixer_pushed(pr)
        s.settle()
        self.assertEqual(s.pr(pr)["verdict"]["state"], "pending")
        self.green(s, pr)
        s.settle()
        self.assertEqual(s.merged, [pr])
        self.assertEqual(len(s.ops("dispatch")), 2)
        s.quiet()

    def test_3_red_three_times_needs_lead(self):
        s = sim.Sim(architect_ago=0)  # keep the Architect out of this: nothing here wakes it
        s.task(1)
        s.task(90, paths="engine/z/**")  # a job that stays in flight, so the pipeline is not starved
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        s.ci(pr, "failure")  # red 1
        s.settle()
        s.fixer_pushed(pr)
        s.settle()
        s.ci(pr, "failure")  # red 2
        s.settle()
        self.assertIn("fix-round/2", s.labels(pr))
        s.fixer_pushed(pr)
        s.settle()
        s.ci(pr, "failure")  # red 3
        s.settle()
        self.assertIn(tick.NL, s.labels(pr))
        self.assertEqual(s.status(1), "status/blocked")
        fixes = [t for t in titles(s) if t.startswith("fix")]
        self.assertEqual(len(fixes), 2)
        self.assertTrue(fixes[1].endswith("attempt 2"))
        self.assertEqual(s.ops("merge"), [])
        s.quiet()

    def test_1369_rounds_used_up_needs_owner_lead_not_woken_again(self):
        """#1352 on 2026-12-03: rounds used up, the owner holds the PR, the Lead takes needs/lead off. Tick adds
        no label and posts nothing while needs/owner stays; once the owner removes it, today's path returns."""
        s = sim.Sim(architect_ago=0)
        s.task(1)
        s.task(90, paths="engine/z/**")  # keeps the pipeline from starving
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        for _ in range(2):
            s.ci(pr, "failure")
            s.settle()
            s.fixer_pushed(pr)
            s.settle()
        s.ci(pr, "failure")
        s.settle()
        self.assertIn(tick.NL, s.labels(pr))
        s._label(pr, tick.NO)
        s._add_comment(pr, "Owner question: set the Lab CI variables.")
        s._unlabel(pr, tick.NL)
        s._touch(pr)
        before = len(s.comments(pr))
        for _ in range(3):
            s.advance(20)
            s.settle()
            self.assertNotIn(tick.NL, s.labels(pr))
        self.assertEqual(len(s.comments(pr)), before)
        self.assertIn("next: owner: Owner question: set the Lab CI variables.", s.last_md)
        s.quiet()
        s._unlabel(pr, tick.NO)
        s._touch(pr)
        s.settle()
        self.assertIn(tick.NL, s.labels(pr))
        self.assertEqual(s.comments(pr)[-1], "Fix rounds used up (red).")
        self.assertEqual(len([t for t in titles(s) if t.startswith("fix")]), 2)
        s.quiet()

    def test_unrelated_lead_removes_needs_lead_stays_off(self):
        s = sim.Sim(architect_ago=0)
        s.task(1)
        s.task(90, paths="engine/z/**")  # keeps the pipeline from starving
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        s.ci(pr, "failure")
        s.settle()
        s._add_comment(pr, "UNRELATED: flaky host test")
        s._touch(pr)
        s.settle()
        self.assertIn(tick.NL, s.labels(pr))
        s._unlabel(pr, tick.NL)  # the lead removes it, posts nothing newer
        s._touch(pr)
        fixes = len([t for t in titles(s) if t.startswith("fix")])
        for _ in range(4):
            s.advance(3)
            s.quiet()
            self.assertNotIn(tick.NL, s.labels(pr))
        self.assertEqual(len([t for t in titles(s) if t.startswith("fix")]), fixes)
        self.assertEqual(s.ops("merge"), [])

    def test_4_architect_merge_class(self):
        s = sim.Sim()
        s.task(1, merge="architect", paths="tools/lab/**")
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        self.green(s, pr)
        s.settle()
        self.assertIn(tick.NA, s.labels(pr))
        self.assertEqual(s.merged, [])
        self.assertEqual(titles(s)[-1], "architect starved")  # nothing else to do: the Architect is woken
        s.quiet()
        s.architect_run(approve=[pr])
        s.main_moves()  # main moved: the approved head is behind
        s.settle()
        self.assertEqual(len(s.ops("update_branch")), 1)
        self.assertEqual(s.merged, [])
        s.settle()
        self.green(s, pr)  # the new head's CI
        s.settle()
        self.assertEqual(s.merged, [pr])  # approval carried over the GitHub-made merge of main
        self.assertEqual(len(s.ops("merge")), 1)
        s.quiet()

    def test_5_claude_limit_cooldown_reset_same_task_first(self):
        s = sim.Sim({"slots": 1}, architect_ago=0)
        s.task(1, paths="engine/a/**", order=50)
        s.settle()
        self.assertEqual(s.status(1), "status/in-progress")
        s.job_limit(1, resets_in_minutes=90)
        s.task(2, paths="engine/b/**", order=10)  # ready meanwhile; it would go first without the limit
        s.settle()
        self.assertIn("agents/cooldown", s.labels(H.BOARD))
        self.assertEqual(s.status(1), "status/ready")
        self.assertEqual(s.status(2), "status/ready")
        n_dispatch = len(s.ops("dispatch"))
        s.advance(30)
        s.settle()
        s.advance(30)
        s.settle()
        self.assertEqual(len(s.ops("dispatch")), n_dispatch)  # nothing starts in cooldown
        s.quiet()
        s.advance(40)  # past the reset
        s.settle()
        self.assertNotIn("agents/cooldown", s.labels(H.BOARD))
        self.assertEqual(s.status(1), "status/in-progress")
        self.assertEqual(s.status(2), "status/ready")
        self.assertEqual(titles(s)[-1], "build #1 attempt 1")  # same attempt, same tier: the limit was not a failure
        s.quiet()

    def test_6_lead_item_codex_online_then_architect(self):
        s = sim.Sim()
        s.keep_codex_online()
        s.task(90, paths="engine/z/**")  # a build in flight: not starved
        s.task(1, status="status/blocked", labels=[tick.NL])
        s.settle()
        self.assertIn("lead-ready", s.labels(H.BOARD))
        self.assertEqual([d for d in titles(s) if d.startswith("architect")], [])
        for _ in range(4):  # 40 minutes, no claim; Codex stays online
            s.advance(10)
            s.settle()
        self.assertIn("lead-ready", s.labels(H.BOARD))
        self.assertEqual([d for d in titles(s) if d.startswith("architect")], [])
        s.advance(10)  # 50 minutes
        s.settle()
        self.assertNotIn("lead-ready", s.labels(H.BOARD))
        self.assertEqual([d for d in titles(s) if d.startswith("architect")], ["architect lead"])
        self.assertIn("architect-ready", s.labels(H.BOARD))
        s.quiet()
        s.architect_run(resolve=[1])
        s.settle()
        self.assertNotIn("architect-ready", s.labels(H.BOARD))
        self.assertNotIn("lead-ready", s.labels(H.BOARD))
        self.assertEqual(len([d for d in titles(s) if d.startswith("architect")]), 1)
        s.quiet()

    def test_7_design_gate_waits_for_review(self):
        s = sim.Sim()
        s.task(1, review="design-gate")
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        self.green(s, pr)
        s.settle()
        self.assertIn(tick.ND, s.labels(pr))
        self.assertEqual(titles(s)[-1], "reviewer gate")
        self.assertEqual(s.merged, [])
        s.advance(60)
        s.settle()
        self.assertEqual(s.merged, [])  # still waiting, and the reviewer is not started twice
        self.assertEqual(len([t for t in titles(s) if t.startswith("reviewer")]), 1)
        s.reviewer_run(reviewed=[pr])
        s.settle()
        self.assertEqual(s.merged, [pr])
        s.quiet()

    def test_8_two_green_prs_behind_main_updated_one_at_a_time(self):
        s = sim.Sim()
        s.task(1, paths="engine/a/**")
        s.task(2, paths="engine/b/**")
        s.settle()
        p1, p2 = s.job_opened_pr(1)["number"], s.job_opened_pr(2)["number"]
        s.settle()
        s.ci(p1, "success")
        s.ci(p2, "success")
        s.advance(4)
        s.main_moves()
        s.settle()
        updates = s.ops("update_branch")
        self.assertEqual(len(updates), 1)  # one at a time
        self.assertEqual(updates[0]["pr"], min(p1, p2))
        self.assertEqual(s.merged, [])
        s.settle()
        self.assertEqual(len(s.ops("update_branch")), 1)  # still waiting for the first new verdict
        self.green(s, p1)
        s.settle()
        self.assertEqual(s.merged, [p1])
        updates = s.ops("update_branch")
        self.assertEqual([u["pr"] for u in updates], [p1, p2])
        self.green(s, p2)
        s.settle()
        self.assertEqual(s.merged, [p1, p2])
        s.quiet()

    def test_9_review_after_unrelated_on_same_head_gets_one_fixer(self):
        """#899: a red round ends in UNRELATED: on head H; the Architect then requests changes on H.
        Exactly one review fixer round is dispatched, and a second empty round goes to the lead."""
        s = sim.Sim(architect_ago=0)
        s.task(1)
        s.task(90, paths="engine/z/**")  # a job in flight: not starved
        s.settle()
        pr = s.job_opened_pr(1)["number"]
        s.settle()
        s.ci(pr, "failure")
        s.settle()
        head = s.pr(pr)["head_sha"]
        s.fixer_nothing(pr)
        s.advance(5)
        s._add_comment(pr, "UNRELATED: the failure is in engine/z")
        s._touch(pr)
        s.settle()
        self.assertIn(tick.NL, s.labels(pr))
        s.advance(60)  # past lead_wait_minutes: the Architect takes the lead item
        s.settle()
        self.assertEqual([t for t in titles(s) if t.startswith("architect")], ["architect lead"])
        s.architect_run(request_changes=[pr], resolve=[pr])
        s.settle()
        self.assertEqual(s.pr(pr)["head_sha"], head)
        fixes = [t for t in titles(s) if t.startswith("fix")]
        self.assertEqual(fixes, [f"fix #1 pr {pr} attempt 1", f"fix #1 pr {pr} attempt 2"])
        self.assertIn("fix-round/2", s.labels(pr))
        self.assertNotIn("changes-requested", s.labels(pr))
        self.assertNotIn(tick.NL, s.labels(pr))
        s.quiet()
        s.fixer_nothing(pr)  # the review round also pushes nothing: the lead decides, no third round
        s.advance(15)
        s.settle()
        self.assertIn(tick.NL, s.labels(pr))
        self.assertEqual(len([t for t in titles(s) if t.startswith("fix")]), 2)
        s.quiet()

    # ---- W-10: queue_exhausted ----
    def exhausted(self, **kw) -> sim.Sim:
        s = sim.Sim(state={"architect": {"last_run_at": tick.iso(H.NOW)}, "flags": {"queue_exhausted": True}})
        s.snap["issues"].append(H.issue(50, status=None, labels=("owner-decides",), title="Pick a name", **kw))
        s.snap["issues"].append(H.issue(51, status=None, labels=(tick.NO,), title="Fixed item", **kw))
        s.settle()
        return s

    def flag(self, s: sim.Sim) -> bool:
        return bool((s.state().get("flags") or {}).get("queue_exhausted"))

    def test_w10_owner_answer_clears_flag(self):
        for n in (50, 51):
            s = self.exhausted()
            self.assertTrue(self.flag(s))
            s.advance(5)
            s.owner_comments(n)
            s.settle()
            self.assertFalse(self.flag(s))
            self.assertNotIn("queue_exhausted_since", s.state())
            s.quiet()

    def test_w10_non_owner_comment_does_not_clear(self):
        s = self.exhausted()
        s.advance(5)
        s._add_comment(50, "I think so too.", author="someone")
        s._touch(50)
        s.settle()
        self.assertTrue(self.flag(s))
        s.quiet()

    def test_w10_owner_close_clears_flag(self):
        s = self.exhausted()
        s.advance(5)
        s.snap["issues"] = [i for i in s.snap["issues"] if i["number"] != 50]
        s.snap["owner_closed"] = [{"number": 50, "closed_at": s.iso(), "closed_by": H.OWNER}]
        s._touch("time")
        s.settle()
        self.assertFalse(self.flag(s))

    def test_w10_non_owner_close_does_not_clear(self):
        s = self.exhausted()
        s.advance(5)
        s.snap["issues"] = [i for i in s.snap["issues"] if i["number"] != 50]
        s.snap["owner_closed"] = [{"number": 50, "closed_at": s.iso(), "closed_by": "someone"}]
        s._touch("time")
        s.settle()
        self.assertTrue(self.flag(s))

    def test_w10_reminder_once_after_six_hours_then_daily(self):
        s = self.exhausted()
        s.advance(5 * 60)
        s.settle()
        self.assertEqual([a for a in s.ops("comment") if "exhausted" in a["body"]], [])
        s.advance(61)  # 6h 1m since the flag was first seen
        s.settle()
        pings = lambda: [a for a in s.ops("comment") if "exhausted" in a["body"]]  # noqa: E731
        self.assertEqual(len(pings()), 1)
        self.assertIn(f"@{H.OWNER}", pings()[0]["body"])
        self.assertIn("#51", pings()[0]["body"])
        s.advance(23 * 60)
        s.settle()
        self.assertEqual(len(pings()), 1)
        s.advance(2 * 60)
        s.settle()
        self.assertEqual(len(pings()), 2)

    def test_w10_no_reminder_while_paused(self):
        s = self.exhausted()
        s._label(H.BOARD, "agents/paused")
        s.advance(7 * 60)
        s.settle()
        self.assertEqual([a for a in s.ops("comment") if "exhausted" in a["body"]], [])


if __name__ == "__main__":
    unittest.main()
