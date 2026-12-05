# SPDX-License-Identifier: GPL-3.0-only
"""W2c (0034 §6.3, §3.1, P14): with the Lead live, a green `merge: architect` PR goes to the Lead; the
design record and PRs with unknown changed paths go to the Architect. Off, Tick is unchanged."""
import json
import unittest
from datetime import timedelta

from helpers import (HEAD, NOW, apply_to_snapshot, cfg, comment, flight, issue, labels_added, ops, pr, pre_v3_cfg,
                     run as ci_run, snapshot, t)
import tick

NA, NL, NO = "needs/architect", "needs/lead", "needs/owner"
HEAD2 = "b" * 40


def on_cfg(**over) -> dict:
    c = cfg()
    c["lead"] = dict(c["lead"], enabled=True, **over)
    return c


def green_pr(n=10, task=1, changed=("docs/notes/x.md",), head=None, labels=()):
    p = pr(n, task, labels=list(labels), **({"head": head} if head else {}))
    if changed is not None:
        p["changed_paths"] = list(changed)
    return p


def filler(c):
    """Queued tasks up to `queue_low`, so the Lead's own queue wake (W1 QFILL) stays quiet."""
    return [issue(900 + i, status="status/queued") for i in range(c["queue_low"])]


def run(c, prs, state=None, flight_=()):
    state = dict(state or {})
    state.setdefault("architect", {"last_run_at": t(60)})
    snap = snapshot(issues=[issue(1, "status/review", merge="architect", paths="tools/lab/**")] + filler(c),
                    prs=list(prs), state=state, flight=list(flight_))
    return tick.decide(snap, c, NOW)


def lead_dispatches(actions):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"]


def arch_dispatches(actions):
    return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "architect"]


def lead_keys(c, prs, state=None):
    d = tick._Decider(snapshot(issues=[issue(1, "status/review", merge="architect", paths="tools/lab/**")],
                               prs=list(prs), state=state or {}), c, NOW)
    d.verdicts()
    d.prs_rule(True)
    return sorted(tick.item_key(i) for i in d.lead_items()), d


class RoutingTest(unittest.TestCase):
    def test_lead_off_adds_needs_architect_as_today(self):
        cases = [[green_pr()], [green_pr(changed=None)], [green_pr(changed=("proposals/0034-x.md",))],
                 [green_pr(labels=(NA,))], [green_pr(labels=(NL,))]]
        for prs in cases:
            off = pre_v3_cfg()
            self.assertIs(off["lead"]["enabled"], False)
            without = pre_v3_cfg()
            without.pop("lead")
            a = run(off, json.loads(json.dumps(prs)))
            b = run(without, json.loads(json.dumps(prs)))
            # actions, board text and board state byte-identical with the flag off or absent
            self.assertEqual(json.dumps(a, sort_keys=True), json.dumps(b, sort_keys=True))
            self.assertEqual(lead_dispatches(a[0]), [])
            if NA not in prs[0]["labels"]:
                self.assertIn(NA, labels_added(a[0], 10))
            self.assertIn("Architect approval", a[1])
            self.assertNotIn("Lead approval", a[1])
        # a live-looking lead state changes nothing while the flag is off
        st = {"lead": {"failed_launches": 0, "seen": []}}
        off = pre_v3_cfg()
        a = run(off, [green_pr()], st)
        self.assertIn(NA, labels_added(a[0], 10))
        self.assertEqual(a[2]["lead"], st["lead"])

    def test_lead_live_green_pr_goes_to_lead(self):
        c = on_cfg()
        actions, md, st = run(c, [green_pr()])
        self.assertNotIn(NA, labels_added(actions, 10))
        self.assertEqual(labels_added(actions, 10), [])
        self.assertIn("Lead approval", md)
        keys, _ = lead_keys(c, [green_pr()])
        self.assertEqual(keys, [f"10:{'a' * 40}:"])
        got = lead_dispatches(actions)
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0]["inputs"], {"role": "lead", "reason": "item", "model": "sonnet"})
        self.assertEqual(st["lead"]["seen"], keys)
        self.assertEqual(arch_dispatches(actions), [])
        # merge still waits for the approval
        self.assertEqual(ops(actions, "merge"), [])

    def test_lead_in_fallback_routes_as_today(self):
        c = on_cfg()
        st = {"lead": {"failed_launches": c["lead"]["max_failed_launches"]}}
        actions, md, _ = run(c, [green_pr()], st)
        self.assertIn(NA, labels_added(actions, 10))
        self.assertEqual(lead_dispatches(actions), [])

    def test_design_record_pr_goes_to_architect(self):
        c = on_cfg()
        for path in ("proposals/0034-workflow-v3.md", "docs/workflow/STANDING.md"):
            prs = [green_pr(changed=("docs/notes/x.md", path))]
            actions, md, _ = run(c, prs)
            self.assertIn(NA, labels_added(actions, 10))
            self.assertIn("Architect approval", md)
            self.assertEqual(lead_dispatches(actions), [])
            self.assertEqual(lead_keys(c, prs)[0], [])
        # the configured list wins over snapshot's default
        c2 = on_cfg()
        c2["design_record_paths"] = ["docs/notes/**"]
        self.assertIn(NA, labels_added(run(c2, [green_pr()])[0], 10))

    def test_unknown_changed_paths_go_to_architect(self):
        c = on_cfg()
        prs = [green_pr(changed=None)]
        self.assertNotIn("changed_paths", prs[0])
        actions, md, _ = run(c, prs)
        self.assertIn(NA, labels_added(actions, 10))
        self.assertEqual(lead_dispatches(actions), [])
        self.assertEqual(lead_keys(c, prs)[0], [])

    def test_new_head_is_new_lead_item_state(self):
        c = on_cfg(min_gap_minutes=0)
        keys1, _ = lead_keys(c, [green_pr()])
        keys2, _ = lead_keys(c, [green_pr(head=HEAD2)])
        self.assertNotEqual(keys1, keys2)
        self.assertEqual(keys2, [f"10:{HEAD2}:"])
        # the old head already seen, the lead run done: the same head wakes nothing, a new one wakes the Lead
        st = {"lead": {"seen": keys1, "dispatched_at": t(120), "last_run_at": t(100)}}
        self.assertEqual(lead_dispatches(run(c, [green_pr()], st)[0]), [])
        actions, _, st2 = run(c, [green_pr(head=HEAD2)], st)
        self.assertEqual(len(lead_dispatches(actions)), 1)
        self.assertIn(keys2[0], st2["lead"]["seen"])

    def test_existing_needs_architect_kept(self):
        c = on_cfg()
        actions, md, _ = run(c, [green_pr(labels=(NA,))])
        self.assertEqual([a for a in ops(actions, "remove_label") if a["number"] == 10], [])
        self.assertEqual(labels_added(actions, 10), [])
        self.assertIn("Architect approval", md)
        self.assertEqual(lead_dispatches(actions), [])
        # with a lead run in flight as well
        actions, _, _ = run(c, [green_pr(labels=(NA,))], flight_=[flight("lead item", tick.ARCH_WF)])
        self.assertEqual([a for a in ops(actions, "remove_label") if a["number"] == 10], [])


def fixes(actions):
    """Builder and fixer dispatches (an Architect wake for a starved queue is not one)."""
    return [a["inputs"] for a in ops(actions, "dispatch") if a["workflow"] == tick.BUILD_WF]


class OwnerHoldTest(unittest.TestCase):
    """#1369 (A241): with needs/owner on a red PR or its task issue, the fix-rounds-used-up branch is silent."""

    def snap(self, pr_labels=(), issue_labels=(), state=None, comments=()):
        return snapshot(issues=[issue(1, "status/review", effort="light", labels=issue_labels)],
                        prs=[pr(10, 1, labels=["fix-round/1", "fix-round/2", *pr_labels], comments=list(comments),
                                runs=[ci_run(conclusion="failure", run_id=77)])],
                        state=state)

    def silent_two_passes(self, snap, owner_item):
        c = pre_v3_cfg()
        for _ in range(2):
            actions, md, new = tick.decide(snap, c, NOW)
            mine = [a for a in actions if a.get("number") in (10, 1)]
            self.assertEqual([a for a in mine if a["op"] in ("add_labels", "comment", "swap_status")], [])
            self.assertEqual(fixes(actions), [])
            self.assertIn("next: owner: Owner question: set the Lab CI variables.", md)
            snap = apply_to_snapshot(snap, actions, new, md)
        self.assertIn(NO, snap["prs"][0]["labels"] if owner_item == 10 else snap["issues"][0]["labels"])
        self.assertNotIn(NL, snap["prs"][0]["labels"])

    def test_needs_owner_on_pr_no_label_no_comment_two_passes(self):
        q = comment("Owner question: set the Lab CI variables.\n\nSigned: claude-architect, 2026-12-03", 30)
        self.silent_two_passes(self.snap(pr_labels=[NO], comments=[q]), 10)

    def test_needs_owner_on_task_issue_no_label_no_comment_two_passes(self):
        snap = self.snap(issue_labels=[NO])
        snap["issues"][0]["comments"] = [comment("Owner question: set the Lab CI variables.", 30)]
        self.silent_two_passes(snap, 1)

    def test_without_needs_owner_rounds_used_up_goes_to_lead(self):
        actions, md, _ = tick.decide(self.snap(), pre_v3_cfg(), NOW)
        self.assertEqual(labels_added(actions, 10), [NL])
        self.assertEqual([a["body"] for a in ops(actions, "comment") if a["number"] == 10],
                         ["Fix rounds used up (red)."])
        self.assertIn({"op": "swap_status", "number": 1, "to": "status/blocked"}, actions)
        self.assertIn("next: lead: fix rounds used up", md)
        # the Lead removed needs/lead and the owner label is gone: today's path again on the next pass
        actions, _, _ = tick.decide(self.snap(), pre_v3_cfg(), NOW)
        self.assertEqual(labels_added(actions, 10), [NL])


class AutoUpdateInFlightTest(unittest.TestCase):
    """#1369 (added after #1363): after W3e's automatic branch update, a pass that still sees the old head within
    claim_grace_minutes sends no fixer and no `Merge main:` update."""
    MAIN = "m" * 40

    def snap(self, labels=(), comments=(), state=None, head=HEAD, behind=3, red_minutes_ago=30):
        p = pr(10, 1, head=head, labels=list(labels), comments=list(comments),
               runs=[ci_run(conclusion="failure", run_id=77, minutes_ago=red_minutes_ago)])
        p["behind_by"] = behind
        s = snapshot(issues=[issue(1, "status/review", effort="light")], prs=[p], state=state)
        s["main"] = {"sha": self.MAIN, "date": t(5)}
        s["main_runs"] = {}
        return s

    def first(self, **kw):
        actions, md, new = tick.decide(self.snap(**kw), pre_v3_cfg(), NOW)
        self.assertEqual(ops(actions, "update_branch"), [{"op": "update_branch", "pr": 10, "expected_head_sha": HEAD}])
        self.assertEqual(fixes(actions), [])
        self.assertEqual(new["main_update"], {"10": self.MAIN})
        self.assertEqual(new["main_update_at"], {"10": {"head": HEAD, "at": tick.iso(NOW)}})
        return new

    def assert_waits(self, actions, md):
        self.assertEqual(ops(actions, "update_branch"), [])
        self.assertEqual(fixes(actions), [])
        self.assertEqual(labels_added(actions, 10), [])
        self.assertEqual([a for a in ops(actions, "comment") if a["number"] == 10], [])
        self.assertIn("next: branch update (main moved)", md)

    def test_free_round_with_merge_main_comment_waits_for_the_update(self):
        mm = comment("Merge main: go", 2)
        new = self.first(comments=[mm])
        actions, md, new2 = tick.decide(self.snap(comments=[mm], state=new), pre_v3_cfg(), NOW + timedelta(minutes=3))
        self.assert_waits(actions, md)
        self.assertNotIn("10", new2.get("merge_main", {}))

    def test_free_round_no_comment_sends_no_fixer_on_the_old_head(self):
        new = self.first()
        actions, md, _ = tick.decide(self.snap(state=new), pre_v3_cfg(), NOW + timedelta(minutes=3))
        self.assert_waits(actions, md)

    def test_head_moved_red_again_gets_a_fixer(self):
        new = self.first()
        snap = self.snap(state=new, head="c" * 40, behind=0, red_minutes_ago=-2)
        actions, _, _ = tick.decide(snap, pre_v3_cfg(), NOW + timedelta(minutes=3))
        self.assertEqual(ops(actions, "update_branch"), [])
        self.assertEqual([d["attempt"] for d in fixes(actions)], ["1"])
        self.assertEqual(labels_added(actions, 10), ["fix-round/1"])

    def test_failed_update_after_grace_sends_a_fixer(self):
        new = self.first()
        grace = pre_v3_cfg()["claim_grace_minutes"]
        actions, _, _ = tick.decide(self.snap(state=new), pre_v3_cfg(), NOW + timedelta(minutes=grace + 1))
        self.assertEqual(ops(actions, "update_branch"), [])  # one update per main SHA, as before
        self.assertEqual([d["attempt"] for d in fixes(actions)], ["1"])

    def test_failed_update_after_grace_with_merge_main_spends_a_round(self):
        mm = comment("Merge main: go", 2)
        new = self.first(comments=[mm])
        grace = pre_v3_cfg()["claim_grace_minutes"]
        actions, _, _ = tick.decide(self.snap(comments=[mm], state=new), pre_v3_cfg(),
                                    NOW + timedelta(minutes=grace + 1))
        self.assertEqual(ops(actions, "update_branch"), [{"op": "update_branch", "pr": 10, "expected_head_sha": HEAD}])
        self.assertEqual(labels_added(actions, 10), ["fix-round/1"])

    def test_old_string_form_is_read_as_main_only(self):
        # A mark written before #1369 has no head or time: no wait, and no second update for the same main.
        actions, _, new = tick.decide(self.snap(state={"main_update": {"10": self.MAIN}}), pre_v3_cfg(), NOW)
        self.assertEqual(ops(actions, "update_branch"), [])
        self.assertEqual([d["attempt"] for d in fixes(actions)], ["1"])
        self.assertEqual(new["main_update"], {"10": self.MAIN})
        snap = self.snap(state={"main_update": {"10": "n" * 40}})
        self.assertEqual(len(ops(tick.decide(snap, pre_v3_cfg(), NOW)[0], "update_branch")), 1)

    def test_marks_dropped_when_the_pr_closes(self):
        new = self.first()
        snap = snapshot(issues=[issue(1, "status/review")], state=new)
        _, _, new2 = tick.decide(snap, pre_v3_cfg(), NOW)
        self.assertEqual((new2.get("main_update"), new2.get("main_update_at")), ({}, {}))


if __name__ == "__main__":
    unittest.main()
