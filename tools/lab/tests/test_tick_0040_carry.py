# SPDX-License-Identifier: GPL-3.0-only
"""0040 section 3 step 5: a merge of main is the same content. A head reached only by web-flow merges keeps
the PR's per-head records (fixer no-push guard, Lead wake key, stuck timer); anything else resets them."""
import unittest
from unittest import mock

import helpers
from helpers import APP, BOARD, HEAD, NOW, OWNER, issue, ops, pr, pre_v3_cfg, run, snapshot, t
import state as statemod
import tick

H1, H2, H3 = HEAD, "b" * 40, "c" * 40
NL = "needs/lead"


def era(head=H1, seen=None, verdict="failure"):
    return {"content_head": {"10": {"head": head, "seen": seen or head, "verdict": verdict}}}


def decide(prs, state=None, issues=None, cfg=None):
    snap = snapshot(issues=issues if issues is not None else [issue(1, "status/review")], prs=prs, state=state)
    return tick.decide(snap, cfg or pre_v3_cfg(), NOW)


def fixers(actions):
    return [a for a in ops(actions, "dispatch") if a["workflow"] == tick.BUILD_WF]


def red(head, carry=None, **kw):
    p = pr(10, 1, head=head, runs=[run(conclusion="failure", run_id=7)], **kw)
    p["content_carry"] = carry
    return p



def rec10(st):
    """The content-head record without its first-seen time `at` (A280)."""
    return {k: v for k, v in st["content_head"]["10"].items() if k != "at"}


class ContentHeadStateTest(unittest.TestCase):
    def test_first_sighting_records_the_head(self):
        _, _, new = decide([red(H1)])
        self.assertEqual(rec10(new), {"head": H1, "seen": H1, "verdict": "failure"})

    def test_web_flow_merge_with_same_verdict_keeps_it(self):
        _, _, new = decide([red(H2, carry=True)], era())
        self.assertEqual(rec10(new), {"head": H1, "seen": H2, "verdict": "failure"})

    def test_pending_on_the_new_head_does_not_break_the_carry(self):
        p = pr(10, 1, head=H2, runs=[run(status="in_progress", minutes_ago=1)], pushed_minutes_ago=1)
        p["content_carry"] = True
        _, _, new = decide([p], era())
        self.assertEqual(rec10(new), {"head": H1, "seen": H2, "verdict": "failure"})

    def test_non_merge_push_resets(self):
        _, _, new = decide([red(H2, carry=False)], era())
        self.assertEqual(rec10(new), {"head": H2, "seen": H2, "verdict": "failure"})

    def test_no_compare_result_resets(self):
        _, _, new = decide([red(H2, carry=None)], era())
        self.assertEqual(new["content_head"]["10"]["head"], H2)

    def test_verdict_change_resets(self):
        ok = pr(10, 1, head=H2, runs=[run()])
        ok["content_carry"] = True
        _, _, new = decide([ok], era(verdict="failure"))
        self.assertEqual(rec10(new), {"head": H2, "seen": H2, "verdict": "success"})

    def test_verdict_change_on_the_same_head_resets_the_era(self):
        ok = pr(10, 1, head=H2, runs=[run()])
        _, _, new = decide([ok], {"content_head": {"10": {"head": H1, "seen": H2, "verdict": "failure"}}})
        self.assertEqual(rec10(new), {"head": H2, "seen": H2, "verdict": "success"})

    def test_closed_pr_entry_is_pruned(self):
        st = {"content_head": {"10": era()["content_head"]["10"], "99": {"head": H1, "seen": H1, "verdict": None}}}
        _, _, new = decide([red(H1)], st)
        self.assertEqual(set(new["content_head"]), {"10"})


class FixerGuardTest(unittest.TestCase):
    def state(self):
        return {**era(), "fix_dispatched": {"10": H1}, "fix_dispatched_at": {"10": t(600)}}

    def test_carried_head_keeps_the_no_push_guard(self):
        actions, _, _ = decide([red(H2, carry=True)], self.state())
        self.assertEqual(fixers(actions), [])
        self.assertIn(NL, helpers.labels_added(actions, 10))

    def test_a_pushed_head_gets_a_new_fixer(self):
        actions, _, _ = decide([red(H2, carry=False)], self.state())
        self.assertEqual(len(fixers(actions)), 1)

    def test_fixer_dispatch_records_the_content_head(self):
        st = {**era(), "fix_dispatched": {}, "fix_dispatched_at": {}}
        actions, _, new = decide([red(H2, carry=True)], st)
        self.assertEqual(len(fixers(actions)), 1)
        self.assertEqual(new["fix_dispatched"]["10"], H1)


class LeadWakeTest(unittest.TestCase):
    def cfg(self):
        c = helpers.cfg()
        c["lead"] = dict(c["lead"], enabled=True)
        return c

    def tick(self, head, carry, state):
        p = pr(10, 1, head=head, labels=[NL], label_since={NL: t(60)}, runs=[run(conclusion="failure", run_id=7)])
        p["content_carry"] = carry
        snap = snapshot(issues=[issue(1, "status/review")], prs=[p],
                        state={"architect": {"last_run_at": t(60)}, **state})
        return tick.decide(snap, self.cfg(), NOW)

    def leads(self, actions):
        return [a for a in ops(actions, "dispatch") if a["inputs"].get("role") == "lead"]

    def test_carried_head_does_not_wake_the_lead_again(self):
        actions, _, st = self.tick(H1, None, {})
        self.assertEqual(len(self.leads(actions)), 1)
        st["lead"]["dispatched_at"] = t(300)
        again, _, st2 = self.tick(H2, True, st)
        self.assertEqual(self.leads(again), [])
        self.assertEqual(st2["lead"]["seen"], st["lead"]["seen"])

    def test_pushed_head_wakes_it_again(self):
        _, _, st = self.tick(H1, None, {})
        st["lead"]["dispatched_at"] = t(300)
        again, _, _ = self.tick(H2, False, st)
        self.assertEqual(len(self.leads(again)), 1)


class StuckTimerTest(unittest.TestCase):
    def stuck(self, carry):
        p = pr(10, 1, head=H2, runs=[], pushed_minutes_ago=5)
        p["content_carry"] = carry
        st = {"content_head": {"10": {"head": H1, "seen": H1, "verdict": None}}, "pending_seen": {H1: t(200)}}
        actions, _, new = decide([p], st)
        return actions, new

    def test_carried_head_keeps_the_timer(self):
        actions, new = self.stuck(True)
        self.assertIn(NL, helpers.labels_added(actions, 10))
        self.assertEqual(new["pending_seen"], {H1: t(200)})

    def test_pushed_head_restarts_it(self):
        actions, new = self.stuck(False)
        self.assertNotIn(NL, helpers.labels_added(actions, 10))
        self.assertEqual(list(new["pending_seen"]), [H2])


class SnapshotCompareTest(unittest.TestCase):
    """load_snapshot makes one compare per new head, from the content head, and never raises."""

    def snap(self, state, compare):
        calls = []
        body = statemod.render_body("board", state)

        class GH:
            repo = "o/r"

            def get(self, path, **kw):
                if "/compare/" in path:
                    calls.append(path)
                    if isinstance(compare, Exception):
                        raise compare
                    return compare
                if path.endswith(f"/issues/{BOARD}"):
                    return {"body": body, "labels": []}
                return {"body": "", "labels": [], "mergeable_state": "clean", "committer": {"date": t(60)},
                        "statuses": [], "workflow_runs": []}

            def get_all(self, path, **kw):
                if path.endswith("/pulls"):
                    return [{"number": 10, "title": "P", "body": "Closes #1", "labels": [], "user": {"login": APP},
                             "head": {"ref": "task/1-x", "sha": H2, "repo": {"full_name": "o/r"}},
                             "updated_at": t(1)}]
                return []

        with mock.patch.object(tick.ledger, "read", return_value=[]), \
                mock.patch.object(tick.ghmod, "is_trusted", side_effect=lambda u: u in (OWNER, APP)):
            snap = tick.load_snapshot(GH(), pre_v3_cfg(), NOW)
        return snap["prs"][0], calls

    def merge_compare(self):
        return {"status": "ahead", "commits": [{"sha": H2, "parents": [{"sha": H1}, {"sha": H3}],
                                                "commit": {"verification": {"verified": True}},
                                                "committer": {"login": "web-flow"}}]}

    def test_web_flow_merge_carries_with_one_compare(self):
        p, calls = self.snap(era(), self.merge_compare())
        self.assertIs(p["content_carry"], True)
        self.assertEqual(calls, [f"/repos/{{repo}}/compare/{H1}...{H2}"])

    def test_a_plain_commit_does_not_carry(self):
        cmp = self.merge_compare()
        cmp["commits"][0]["parents"] = [{"sha": H1}]
        self.assertIs(self.snap(era(), cmp)[0]["content_carry"], False)

    def test_a_compare_error_is_no_carry(self):
        p, _ = self.snap(era(), tick.ghmod.GitHubError(500, "boom"))
        self.assertIs(p["content_carry"], False)

    def test_no_compare_when_the_head_was_already_seen(self):
        p, calls = self.snap(era(head=H1, seen=H2), self.merge_compare())
        self.assertEqual(calls, [])
        self.assertIsNone(p["content_carry"])




class ContentItemKeyTest(unittest.TestCase):
    """A279: the pack keys a carried PR by its content head, as Tick's wake keys do."""

    def test_key_uses_content_head_only_while_seen(self):
        item = {"number": 7, "head_sha": "b" * 40, "labels": ["needs/lead"], "body": ""}
        carried = {"content_head": {"7": {"head": "a" * 40, "seen": "b" * 40, "verdict": "failure"}}}
        self.assertEqual(tick.content_item_key(item, carried), tick.item_key({**item, "head_sha": "a" * 40}))
        moved = {"content_head": {"7": {"head": "a" * 40, "seen": "c" * 40, "verdict": None}}}
        self.assertEqual(tick.content_item_key(item, moved), tick.item_key(item))
        self.assertEqual(tick.content_item_key(item, {}), tick.item_key(item))
        self.assertEqual(tick.content_item_key({**item, "head_sha": None}, carried),
                         tick.item_key({**item, "head_sha": None}))


if __name__ == "__main__":
    unittest.main()
