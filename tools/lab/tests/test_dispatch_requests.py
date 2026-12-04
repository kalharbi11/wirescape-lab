# SPDX-License-Identifier: GPL-3.0-only
"""WH5 (0037 §7, A243): Tick serves the Architect's `dispatch_requests` before its own rules.

A request skips wake predicates, gaps, seen keys and queue order. It keeps claims and one job per
target, path overlap (SR16), `needs/owner` and owner-only items, protected paths, the weekly token cap and
the owner's pause, and it waits out the Claude-limit cooldown. A request that cannot start is reported on
its target and dropped."""
import unittest
from unittest import mock

from helpers import BOARD, HEAD, NOW, cfg, comment, flight, issue, ops, pr, run, snapshot, t
import tick

NO, NL, NA = "needs/owner", "needs/lead", "needs/architect"
DROPPED = "Dispatch request dropped"


def req(role, number, reason="the Architect wants it now", minutes_ago=5, rid=None, **kw):
    return {"id": rid or f"9-{role}-{number}", "role": role, "number": number, "reason": reason,
            "at": t(minutes_ago), "run": "9", **kw}


def decide(issues=(), prs=(), requests=(), state=None, flight_=(), board_labels=(), c=None, now=NOW):
    st = dict(state or {})
    st.setdefault("architect", {"last_run_at": t(60)})  # no daily or queue wake
    if requests:
        st["dispatch_requests"] = [dict(r) if isinstance(r, dict) else r for r in requests]
    snap = snapshot(issues=list(issues), prs=list(prs), state=st, flight=list(flight_),
                    board_labels=list(board_labels))
    return tick.decide(snap, c or cfg(), now)


def dispatches(actions, **want):
    return [a for a in ops(actions, "dispatch") if all(a["inputs"].get(k) == str(v) for k, v in want.items())]


def dropped(actions, n):
    return [a["body"] for a in ops(actions, "comment") if a["number"] == n and a["body"].startswith(DROPPED)]


def ready(n, paths="engine/a/**", **kw):
    return issue(n, paths=paths, **kw)


def queued(n, **kw):
    """A queued task whose comments load_snapshot read (it does for a requested one)."""
    got = issue(n, status="status/queued", **kw)
    got["comments_loaded"] = True
    return got


def live_claim(ago=5):
    return comment(f"Claimed: builder/claude; {t(ago)}; expires {t(ago - 120)}; branch: task/x; attempt: 1", ago)


def red_pr(n=40, task=20, labels=(), head=HEAD, **kw):
    return pr(n, task, head=head, labels=list(labels), runs=[run(conclusion="failure")], **kw)


class ServedTest(unittest.TestCase):
    def test_builder_served_before_queue_order(self):
        c = cfg()
        c["slots"] = 1
        issues = [ready(10, order=100), ready(11, paths="host/b/**", order=900)]
        actions, _, st = decide(issues, c=c)
        self.assertEqual([a["inputs"]["issue"] for a in dispatches(actions, mode="build")], ["10"])
        actions, _, st = decide(issues, requests=[req("builder", 11)], c=c)
        self.assertEqual([a["inputs"]["issue"] for a in dispatches(actions, mode="build")], ["11"])
        claim = [a["body"] for a in ops(actions, "comment") if a["number"] == 11]
        self.assertTrue(claim and claim[0].startswith("Claimed: builder/claude;"), claim)
        self.assertIn({"op": "swap_status", "number": 11, "to": "status/in-progress", "needs_prev": True}, actions)
        self.assertNotIn("dispatch_requests", st)  # served: gone from the state

    def test_lead_served_despite_wake_gap_and_seen_keys(self):
        item = issue(50, status=None, labels=[NL], label_since={NL: t(60)}, body="Decide 50.")
        actions, _, st = decide([item])
        self.assertEqual(len(dispatches(actions, role="lead")), 1)  # the first state of the item wakes the Lead
        st["lead"].update(dispatched_at=t(5), last_run_at=t(2))  # a run finished 2 min ago; the 10-min gap holds
        actions, _, _ = decide([item], state=st)
        self.assertEqual(dispatches(actions, role="lead"), [])  # seen keys and the gap: no ordinary wake
        actions, _, after = decide([item], requests=[req("lead", 50)], state=st)
        self.assertEqual(len(dispatches(actions, role="lead", reason="dispatch")), 1)
        self.assertEqual(after["lead"]["dispatched_at"], tick.iso(NOW))
        self.assertNotIn("dispatch_requests", after)

    def test_architect_follow_up_waits_30_minutes_then_skips_gap_and_seen_keys(self):
        item = issue(60, status=None, labels=[NA], label_since={NA: t(120)}, body="Rule on 60.")
        key = tick.item_key({"number": 60, "body": "Rule on 60.", "labels": [NA]})
        st = {"architect": {"last_run_at": t(5)},  # 5 min ago: inside the 30-min gap
              "architect_hist": {key: {"first": t(200), "second": t(5), "last": t(5)}}}  # seen twice
        actions, _, _ = decide([item], state=st)
        self.assertEqual(dispatches(actions, role="architect"), [])
        early = req("architect", 60, minutes_ago=10)
        actions, _, after = decide([item], requests=[early], state=st)
        self.assertEqual(dispatches(actions, role="architect"), [])
        self.assertEqual(after["dispatch_requests"], [early])  # kept until 30 min after the request
        self.assertEqual(dropped(actions, 60), [])
        actions, _, after = decide([item], requests=[req("architect", 60, minutes_ago=31)], state=st)
        self.assertEqual(len(dispatches(actions, role="architect", reason="follow-up")), 1)
        self.assertIn({"op": "add_labels", "number": BOARD, "labels": ["architect-ready"]}, actions)
        self.assertEqual(after["architect"]["dispatched_at"], tick.iso(NOW))
        self.assertNotIn("dispatch_requests", after)

    def test_architect_follow_up_waits_for_a_running_architect(self):
        r = req("architect", 60, minutes_ago=45)
        item = issue(60, status=None, labels=[NA], body="x")
        actions, _, after = decide([item], requests=[r], flight_=[flight("architect batch", tick.ARCH_WF)])
        self.assertEqual(dispatches(actions, role="architect"), [])
        self.assertEqual(after["dispatch_requests"], [r])

    def test_reviewer_and_review_served(self):
        item = issue(70, status=None, labels=["needs/design-review"], label_since={"needs/design-review": t(1)})
        for role in ("reviewer", "review"):
            actions, _, after = decide([item], requests=[req(role, 70)])
            self.assertEqual(len(dispatches(actions, role=role, reason="dispatch")), 1, role)
            self.assertEqual(after[role]["dispatched_at"], tick.iso(NOW))

    def test_queued_task_with_open_depends_needs_the_reason_to_name_them(self):
        issues = [queued(30, depends="#31, #32"), queued(31, paths="x/**", release="architect"),
                  queued(32, paths="y/**", release="architect")]
        actions, _, st = decide(issues, requests=[req("builder", 30, reason="#31 only adds docs")])
        self.assertEqual(dispatches(actions, mode="build"), [])
        self.assertEqual(len(dropped(actions, 30)), 1)
        self.assertIn("#32", dropped(actions, 30)[0])
        self.assertNotIn("dispatch_requests", st)
        why = "#31 only adds docs and #32 touches other files: neither binds this task"
        actions, _, _ = decide(issues, requests=[req("builder", 30, reason=why)])
        self.assertEqual([a["inputs"]["issue"] for a in dispatches(actions, mode="build")], ["30"])
        self.assertIn({"op": "swap_status", "number": 30, "to": "status/in-progress", "needs_prev": True}, actions)

    def test_served_builder_is_not_released_in_the_same_pass(self):
        # A queued task never claimed: in_progress() must not read it as "in progress without a claim".
        actions, _, _ = decide([queued(30, updated_minutes_ago=600)],
                               requests=[req("builder", 30)])
        self.assertEqual(len(dispatches(actions, mode="build")), 1)
        self.assertNotIn(NL, [lb for a in ops(actions, "add_labels") for lb in a["labels"]])

    def test_fixer_on_a_red_pr(self):
        actions, _, st = decide([issue(20, status="status/review")], [red_pr()], requests=[req("fixer", 40)])
        fix = dispatches(actions, mode="fix")
        self.assertEqual(len(fix), 1)
        self.assertEqual((fix[0]["inputs"]["pr"], fix[0]["inputs"]["issue"], fix[0]["inputs"]["reason"],
                          fix[0]["inputs"]["attempt"]), ("40", "20", "red", "1"))
        self.assertEqual(st["fix_dispatched"]["40"], HEAD)

    def test_fixer_on_a_green_pr_with_changes_requested_is_not_merged_in_the_same_pass(self):
        green = pr(40, 20, labels=["changes-requested"])
        green["changed_paths"] = ["docs/notes.md"]  # no optional workflow: without the request this PR merges
        actions, _, _ = decide([issue(20, status="status/review", merge="lead")], [dict(green, labels=[])])
        self.assertEqual(len(ops(actions, "merge")), 1)
        actions, _, _ = decide([issue(20, status="status/review", merge="lead")], [green],
                               requests=[req("fixer", 40)])
        self.assertEqual(len(dispatches(actions, mode="fix", reason="review")), 1)
        self.assertEqual(ops(actions, "merge"), [])
        self.assertEqual(ops(actions, "update_branch"), [])


CAPPED = ("fix-round/1", "fix-round/2")  # max_fix_rounds is 2: Tick's own rule sends no fixer


class ClaudeLimitTest(unittest.TestCase):
    def test_request_waits_out_the_claude_limit_then_is_served(self):
        """The Claude-limit cooldown is a limit, not a wake rule: the request is kept as it is (no try counted)
        and served on the first pass after the reset time."""
        r = req("builder", 10)
        for until in (t(-60), None):  # a known reset time, or unknown (probing)
            cool = {"cooldown": {"since": t(30), "until": until, "reason": "limit", "interrupted": []}}
            actions, md, st = decide([ready(10)], requests=[r], state=cool)
            self.assertEqual((dispatches(actions, mode="build"), dropped(actions, 10)), ([], []))
            self.assertEqual(st["dispatch_requests"], [r])
            self.assertIn("**Dispatch requests:** 1 waits for the Claude limit", md)
        st["cooldown"]["until"] = t(1)  # the reset time has passed
        actions, md, after = decide([ready(10)], requests=st["dispatch_requests"], state=st)
        self.assertEqual([a["inputs"]["issue"] for a in dispatches(actions, mode="build")], ["10"])
        self.assertNotIn("dispatch_requests", after)
        self.assertNotIn("Claude limit", md)


class RoundCapTest(unittest.TestCase):
    CAPPED = CAPPED

    def test_fixer_past_the_round_cap_once_per_head(self):
        issues = [issue(20, status="status/blocked")]
        actions, _, _ = decide(issues, [red_pr(labels=self.CAPPED + (NL,))])
        self.assertEqual(dispatches(actions, mode="fix"), [])  # Tick's own rule: rounds used up
        actions, _, st = decide(issues, [red_pr(labels=self.CAPPED + (NL,))], requests=[req("fixer", 40)])
        fix = dispatches(actions, mode="fix")
        self.assertEqual(len(fix), 1)
        self.assertEqual(fix[0]["inputs"]["attempt"], "3")
        self.assertIn({"op": "add_labels", "number": 40, "labels": ["fix-round/3"]}, actions)
        self.assertEqual(st["dispatch_over_cap"], {"40": HEAD})
        # The same head again: the one extra round is used.
        capped = self.CAPPED + ("fix-round/3", NL)
        actions, _, st2 = decide(issues, [red_pr(labels=capped)], requests=[req("fixer", 40, rid="9-b")], state=st)
        self.assertEqual(dispatches(actions, mode="fix"), [])
        self.assertEqual(len(dropped(actions, 40)), 1)
        self.assertIn("extra round", dropped(actions, 40)[0])
        # A new head: one more extra round.
        new = "b" * 40
        st2["fix_dispatched"] = {"40": HEAD}
        actions, _, st3 = decide(issues, [red_pr(labels=capped, head=new)], requests=[req("fixer", 40, rid="9-c")],
                                 state=st2)
        self.assertEqual([a["inputs"]["attempt"] for a in dispatches(actions, mode="fix")], ["3"])
        self.assertEqual(st3["dispatch_over_cap"], {"40": new})

    def test_under_the_cap_is_an_ordinary_round(self):
        actions, _, st = decide([issue(20, status="status/review")], [red_pr(labels=("fix-round/1",))],
                                requests=[req("fixer", 40)])
        self.assertEqual([a["inputs"]["attempt"] for a in dispatches(actions, mode="fix")], ["2"])
        self.assertNotIn("dispatch_over_cap", st)


class RefusedTest(unittest.TestCase):
    def assert_dropped(self, actions, st, n, text):
        got = dropped(actions, n)
        self.assertEqual(len(got), 1, actions)
        self.assertIn(text, got[0])
        self.assertNotIn("dispatch_requests", st)
        self.assertEqual([a for a in ops(actions, "dispatch") if a["inputs"].get("reason") in ("dispatch", "follow-up")
                          or a["inputs"].get("issue") == str(n) or a["inputs"].get("pr") == str(n)], [])

    def test_needs_owner(self):
        actions, _, st = decide([queued(12, labels=[NO], release="owner")], requests=[req("builder", 12)])
        self.assert_dropped(actions, st, 12, "owner")
        item = issue(50, status=None, labels=[NL, NO], body="x")
        for role in ("lead", "reviewer", "review"):
            actions, _, st = decide([item], requests=[req(role, 50)])
            self.assert_dropped(actions, st, 50, "owner")
        for owner_on in ("issue", "pr"):
            task = issue(20, status="status/blocked", labels=[NO] if owner_on == "issue" else [])
            capped = red_pr(labels=CAPPED + ((NO,) if owner_on == "pr" else ()))
            actions, _, st = decide([task], [capped], requests=[req("fixer", 40)])
            self.assert_dropped(actions, st, 40, "owner")

    def test_protected_path_task(self):
        actions, _, st = decide([ready(13, paths=".github/workflows/x.yml", merge="architect")],
                                requests=[req("builder", 13)])
        self.assert_dropped(actions, st, 13, "protected")
        actions, _, st = decide([issue(20, status="status/blocked", paths=".claude/**", merge="architect")],
                                [red_pr(labels=CAPPED)],
                                requests=[req("fixer", 40)])
        self.assert_dropped(actions, st, 40, "protected")

    def test_target_with_a_job_running(self):
        claimed = issue(14, status="status/in-progress", comments=[live_claim()])
        actions, _, st = decide([claimed], requests=[req("builder", 14)],
                                flight_=[flight("build #14 (standard, attempt 1)")])
        self.assert_dropped(actions, st, 14, "running")
        actions, _, st = decide([issue(20, status="status/review")], [red_pr()], requests=[req("fixer", 40)],
                                flight_=[flight("fix #20 pr 40")])
        self.assert_dropped(actions, st, 40, "running")
        item = issue(50, status=None, labels=[NL], body="x")
        actions, _, st = decide([item], requests=[req("lead", 50)], flight_=[flight("lead item", tick.ARCH_WF)])
        self.assert_dropped(actions, st, 50, "running")

    def test_one_fixer_for_two_requests_on_one_pr_in_one_pass(self):
        """Review of #1394, Medium 1: one job per target, whichever Architect runs asked."""
        two = [req("fixer", 40, rid="9-a"), req("fixer", 40, rid="10-b")]
        actions, _, st = decide([issue(20, status="status/review")], [red_pr()], requests=two)
        self.assertEqual([a["inputs"]["attempt"] for a in dispatches(actions, mode="fix")], ["1"])
        got = dropped(actions, 40)
        self.assertEqual(len(got), 1, actions)
        self.assertIn("already started for it on this pass", got[0])
        self.assertNotIn("dispatch_requests", st)

    def test_fixer_request_right_after_ticks_own_fixer_on_the_same_head(self):
        sent = {"fix_dispatched": {"40": HEAD}, "fix_dispatched_at": {"40": t(2)}}
        actions, _, st = decide([issue(20, status="status/review")], [red_pr(labels=["fix-round/1"])],
                                requests=[req("fixer", 40)], state=sent)
        self.assert_dropped(actions, st, 40, f"a fixer was sent on head {HEAD[:7]} 2 min ago")
        # Past claim_grace_minutes with no fixer in flight, the request is served.
        sent["fix_dispatched_at"]["40"] = t(30)
        actions, _, _ = decide([issue(20, status="status/review")], [red_pr(labels=["fix-round/1"])],
                               requests=[req("fixer", 40)], state=sent)
        self.assertEqual([a["inputs"]["attempt"] for a in dispatches(actions, mode="fix")], ["2"])

    def test_daily_role_caps(self):
        """A246: a dispatch request keeps the daily role caps."""
        c = cfg()
        item = issue(70, status=None, labels=["needs/design-review"], label_since={"needs/design-review": t(1)})
        for role, key in (("reviewer", "reviewer_max_runs_per_day"), ("review", "review_max_runs_per_day"),
                          ("architect", "architect_max_runs_per_day")):
            day = {"date": tick.et_date(NOW), f"{role}_runs": c[key]}
            actions, _, st = decide([item], requests=[req(role, 70, minutes_ago=40)], state={"day": day}, c=c)
            self.assert_dropped(actions, st, 70, f"the daily cap (`{key}`, {c[key]}) is reached")
            day[f"{role}_runs"] = c[key] - 1
            actions, _, _ = decide([item], requests=[req(role, 70, minutes_ago=40)], state={"day": day}, c=c)
            self.assertEqual(len(dispatches(actions, role=role)), 1, role)

    def test_lead_in_fallback(self):
        c = cfg()
        item = issue(50, status=None, labels=[NL], body="x")
        lead = {"lead": {"failed_launches": c["lead"]["max_failed_launches"]}}
        actions, _, st = decide([item], requests=[req("lead", 50)], state=lead, c=c)
        self.assert_dropped(actions, st, 50, "the hosted Lead is in fallback")

    def test_a_claimed_task(self):
        claimed = issue(14, status="status/in-progress", comments=[live_claim()])
        actions, _, st = decide([claimed], requests=[req("builder", 14)])
        self.assert_dropped(actions, st, 14, "claimed")

    def test_overlapping_path(self):
        busy = issue(16, status="status/in-progress", paths="engine/a/**", comments=[live_claim()])
        actions, _, st = decide([busy, ready(17, paths="engine/a/x.cpp")], requests=[req("builder", 17)])
        self.assert_dropped(actions, st, 17, "overlap")

    def test_workflow_reviewer_not_enabled(self):
        health = issue(1381, status=None, body="Workflow health.")
        actions, _, st = decide([health], requests=[req("workflow", 1381)])
        self.assert_dropped(actions, st, 1381, "Workflow Reviewer not enabled")
        c = cfg()
        c["workflow_reviewer"] = {"enabled": True}
        actions, _, st = decide([health], requests=[req("workflow", 1381)], c=c)
        self.assertEqual(len(dispatches(actions, role="workflow", reason="dispatch")), 1)

    def test_owners_pause(self):
        actions, _, st = decide([ready(10)], requests=[req("builder", 10)], board_labels=["agents/paused"])
        self.assert_dropped(actions, st, 10, "paused")

    def test_weekly_token_cap(self):
        c = cfg()
        c["weekly_token_cap"] = 100
        st = {"week": {"start": tick.week_start(NOW), "jobs": 1, "tokens": 500}}
        actions, _, st = decide([ready(10)], requests=[req("builder", 10)], state=st, c=c)
        self.assert_dropped(actions, st, 10, "token cap")

    def test_nothing_to_fix(self):
        actions, _, st = decide([issue(20, status="status/review")], [pr(40, 20)], requests=[req("fixer", 40)])
        self.assert_dropped(actions, st, 40, "nothing to fix")

    def test_closed_target(self):
        actions, _, st = decide([], requests=[req("builder", 99)])
        self.assert_dropped(actions, st, 99, "not open")


class DispatchFailureTest(unittest.TestCase):
    def test_failed_dispatch_puts_the_request_back_once(self):
        r = req("builder", 10)
        task = queued(10, release="architect")  # Tick's own rules never start it
        actions, _, st = decide([task], requests=[r])
        results = [(a, "HTTP 500" if a["op"] == "dispatch" else None) for a in actions]

        class GH:
            def get(self, path, **kw):
                return []

            def post(self, path, body=None):
                return {}

            def delete(self, path):
                return None
        with mock.patch.object(tick.ledger, "append"):
            tick.reconcile_dispatches(GH(), cfg(), st, results)
        self.assertEqual(st["dispatch_requests"], [{**r, "tries": 1}])
        swap = next(p["action"] for p in ops(actions, "dispatch")[0]["undo"]["post"] if p["action"]["op"] == "swap_status")
        self.assertEqual(swap["to"], "status/queued")  # a failed start puts the task back where it was
        actions, _, st = decide([task], requests=[{**r, "tries": 2}])
        self.assertEqual(dispatches(actions, mode="build"), [])
        self.assertIn("failed", dropped(actions, 10)[0])
        self.assertNotIn("dispatch_requests", st)

    def test_malformed_request_is_dropped_silently(self):
        actions, _, st = decide([ready(10, order=1)], requests=[{"role": "builder"}, "junk", req("planner", 10)])
        self.assertNotIn("dispatch_requests", st)
        self.assertEqual(dropped(actions, 10), [])


class BoardStateTest(unittest.TestCase):
    def test_merge_keeps_requests_written_while_tick_ran(self):
        a, b = req("builder", 10), req("lead", 50, rid="9-x")
        old, fresh = {"dispatch_requests": [a]}, {"dispatch_requests": [a, b]}
        new = tick.merge_external(old, fresh, {})  # Tick served `a`; apply added `b`
        self.assertEqual(new["dispatch_requests"], [b])
        kept = tick.merge_external(old, dict(old), {"dispatch_requests": [a]})
        self.assertEqual(kept["dispatch_requests"], [a])

    def test_over_cap_marks_of_closed_prs_are_pruned(self):
        _, _, st = decide([ready(10)], state={"dispatch_over_cap": {"40": HEAD}})
        self.assertNotIn("dispatch_over_cap", st)

    def test_snapshot_reads_the_comments_of_a_requested_queued_task(self):
        state = {"dispatch_requests": [req("builder", 30)]}
        asked = []

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                if path.endswith(f"/issues/{BOARD}"):
                    return {"number": BOARD, "body": tick.render_body("board", state), "labels": []}
                return {"body": "", "labels": [], "workflow_runs": []}

            def get_all(self, path, **kw):
                asked.append(path)
                if path.endswith("/issues"):
                    return [{"number": n, "title": "T", "body": "b", "labels": [{"name": "status/queued"}],
                             "user": {"login": "owner"}, "updated_at": t(5), "created_at": t(50)} for n in (30, 31)]
                return []

        with mock.patch.object(tick.ledger, "read", return_value=[]):
            snap = tick.load_snapshot(GH(), cfg(), NOW)
        self.assertIn("/repos/{repo}/issues/30/timeline", asked)
        self.assertNotIn("/repos/{repo}/issues/31/timeline", asked)
        self.assertTrue(next(i for i in snap["issues"] if i["number"] == 30)["comments_loaded"])


if __name__ == "__main__":
    unittest.main()


class ReviewTargetTest(unittest.TestCase):
    """#1409: the served review dispatch records its item; one request gives one run."""

    def test_target_recorded_and_cleared_after_one_run(self):
        item = issue(70, status=None, labels=[])
        for role in ("review", "reviewer"):
            actions, _, after = decide([item], requests=[req(role, 70)])
            self.assertEqual(after[role]["requested"], [70], role)
            # The run is queued: the entry stays. Apply nulls dispatched_at: the next pass clears it.
            _, _, queued_ = decide([item], state=after)
            self.assertEqual(queued_[role].get("requested"), [70], role)
            done = {**after, role: {**after[role], "dispatched_at": None, "last_run_at": t(1)}}
            _, _, later = decide([item], state=done)
            self.assertNotIn("requested", later.get(role, {}), role)

    def test_entry_dropped_when_the_item_closes(self):
        st = {"review": {"requested": [70], "dispatched_at": t(1)}}
        _, _, after = decide([], state=st, flight_=[flight("review x", tick.ARCH_WF)])
        self.assertNotIn("requested", after.get("review", {}))
