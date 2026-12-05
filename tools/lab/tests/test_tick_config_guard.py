# SPDX-License-Identifier: GPL-3.0-only
"""W2p (b, c): the Lead never approves config or gate code (A227); merges stop while merge_check and the role
marker disagree (D6)."""
import unittest

from helpers import NOW, cfg, issue, labels_added, ops, snapshot
import tick
from test_tick_merge_check import approval, approved_pr, nxt
from test_tick_routing import lead_dispatches

NA = "needs/architect"
GUARDED = ("tools/lab/config.json", "tools/lab/verdict.py")


def on_cfg(**over) -> dict:
    c = cfg()
    c["lead"] = dict(c["lead"], enabled=True)
    c["merge_check"] = {"enabled": True}
    c["approval_role_marker"] = True
    c.update(over)
    return c


def green_pr(changed):
    """A green `merge: architect` PR with no approval (all verdict workflows passed)."""
    p = approved_pr(changed=changed)
    p["labels"], p["comments"] = [], []
    return p


def filler(c):
    """Queued tasks up to `queue_low`, so the Lead's own queue wake (W1 QFILL) stays quiet."""
    return [issue(900 + i, status="status/queued") for i in range(c["queue_low"])]


def route(c, prs):
    return tick.decide(snapshot(issues=[issue(1, "status/review", merge="architect", paths="tools/lab/**")] + filler(c),
                                prs=list(prs), state={"architect": {"last_run_at": "2026-11-25T14:00:00Z"}}),
                       c, NOW)


def decide(c, p):
    return tick.decide(snapshot(issues=[issue(1, "status/review", merge="architect", paths="tools/lab/**")],
                                prs=[p]), c, NOW)


class RoutingTest(unittest.TestCase):
    def test_guarded_paths_go_to_the_architect(self):
        for path in GUARDED:
            with self.subTest(path=path):
                actions, md, _ = route(on_cfg(), [green_pr(("docs/notes/x.md", path))])
                self.assertIn(NA, labels_added(actions, 10))
                self.assertEqual(lead_dispatches(actions), [])
                self.assertIn("Architect approval", md)

    def test_other_lab_file_still_goes_to_the_lead(self):
        actions, md, _ = route(on_cfg(), [green_pr(("tools/lab/snapshot.py",))])
        self.assertEqual(labels_added(actions, 10), [])
        self.assertIn("Lead approval", md)
        self.assertEqual(len(lead_dispatches(actions)), 1)

    def test_missing_or_empty_key_uses_the_default(self):
        for mod in (lambda c: c.pop("architect_only_paths", None), lambda c: c.update(architect_only_paths=[])):
            c = on_cfg()
            mod(c)
            with self.subTest(cfg=c.get("architect_only_paths")):
                actions, _, _ = route(c, [green_pr(("tools/lab/config.json",))])
                self.assertIn(NA, labels_added(actions, 10))
                self.assertEqual(lead_dispatches(actions), [])

    def test_shipped_default(self):
        self.assertEqual(cfg()["architect_only_paths"], list(tick.ARCHITECT_ONLY_PATHS))
        self.assertEqual(len(tick.ARCHITECT_ONLY_PATHS), 6)


class MergeTimeTest(unittest.TestCase):
    def test_lead_approval_refused_architect_passes(self):
        for path in GUARDED:
            with self.subTest(path=path):
                p = approved_pr(appr=approval(role="lead"), changed=(path,), reviewed=True)
                actions, md, _ = decide(on_cfg(), p)
                self.assertFalse(ops(actions, "merge"))
                self.assertIn("a Lead approval on an Architect-only item", nxt(md))
                p = approved_pr(appr=approval(role="architect"), changed=(path,), reviewed=True)
                self.assertEqual(len(ops(decide(on_cfg(), p)[0], "merge")), 1)

    def test_refused_lead_approval_is_routed_to_the_architect(self):
        p = approved_pr(appr=approval(role="lead"), changed=("tools/lab/tick.py",), reviewed=True)
        actions, md, _ = decide(on_cfg(), p)
        self.assertFalse(ops(actions, "merge"))
        self.assertEqual(labels_added(actions, 10).count(NA), 1)
        self.assertIn("a Lead approval on an Architect-only item", nxt(md))

    def test_lead_approval_on_other_lab_file_counts(self):
        p = approved_pr(appr=approval(role="lead"), changed=("tools/lab/snapshot.py",), reviewed=True)
        self.assertEqual(len(ops(decide(on_cfg(), p)[0], "merge")), 1)


class FlagMismatchTest(unittest.TestCase):
    def test_mismatch_merges_nothing_and_says_why(self):
        for check, marker in ((True, False), (False, True)):
            c = on_cfg(approval_role_marker=marker)
            c["merge_check"] = {"enabled": check}
            with self.subTest(check=check, marker=marker):
                actions, md, _ = decide(c, approved_pr(changed=("engine/a/x.cpp",)))
                self.assertFalse(ops(actions, "merge"))
                self.assertEqual(md.count("merge_check.enabled and approval_role_marker differ"), 1)
                self.assertIn("Merges paused", md)

    def test_matching_flags_merge(self):
        for on in (True, False):
            c = on_cfg(approval_role_marker=on)
            c["merge_check"] = {"enabled": on}
            with self.subTest(on=on):
                actions, md, _ = decide(c, approved_pr(changed=("engine/a/x.cpp",)))
                self.assertEqual(len(ops(actions, "merge")), 1)
                self.assertNotIn("Merges paused", md)


if __name__ == "__main__":
    unittest.main()
