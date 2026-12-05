# SPDX-License-Identifier: GPL-3.0-only
"""Proposal 0040 §1.7: (a) "main moved" is decided by ancestry, not dates; (b) a trusted `Changes requested:`
comment reaches the review fixer without the `changes-requested` label."""
import unittest

from helpers import APP, HEAD, NOW, issue, ops, pre_v3_cfg, pr, run, snapshot, t
import tick

MAIN = "m" * 40
BUILD = tick.BUILD_WF


def note(body, minutes_ago, cid, author=APP):
    return {"author": author, "body": body, "created_at": t(minutes_ago), "id": cid}


def decide(snap):
    return tick.decide(snap, pre_v3_cfg(), NOW)


def dispatches(actions):
    return [a["inputs"] for a in ops(actions, "dispatch") if a["workflow"] == BUILD]


class MainMovedByAncestry(unittest.TestCase):
    def snap(self, behind, main_minutes_ago, state=None):
        s = snapshot(issues=[issue(1, "status/review", effort="light")],
                     prs=[pr(10, 1, runs=[run(conclusion="failure", run_id=77, minutes_ago=30)])], state=state)
        s["prs"][0]["behind_by"] = behind
        s["main"] = {"sha": MAIN, "date": t(main_minutes_ago)}
        s["main_runs"] = {}
        return s

    def test_behind_with_main_older_than_checks_updates(self):
        actions, _, _ = decide(self.snap(3, 60))  # main's date is older than the checks (30 min ago)
        self.assertEqual(len(ops(actions, "update_branch")), 1)
        self.assertEqual(dispatches(actions), [])

    def test_behind_with_main_just_after_checks_updates(self):
        actions, _, _ = decide(self.snap(1, 29.95))
        self.assertEqual(len(ops(actions, "update_branch")), 1)

    def test_not_behind_does_not_update(self):
        for behind in (0, None):
            actions, _, _ = decide(self.snap(behind, 5))
            self.assertEqual(ops(actions, "update_branch"), [])
            self.assertEqual(len(dispatches(actions)), 1)

    def test_once_per_main_sha(self):
        actions, _, new = decide(self.snap(2, 60))
        self.assertEqual(len(ops(actions, "update_branch")), 1)
        actions, _, _ = decide(self.snap(2, 60, state=new))
        self.assertEqual(ops(actions, "update_branch"), [])
        s = self.snap(2, 60, state=new)
        s["main"]["sha"] = "n" * 40
        self.assertEqual(len(ops(decide(s)[0], "update_branch")), 1)


class ReviewRequestWithoutLabel(unittest.TestCase):
    def snap(self, comments=(), labels=(), state=None):
        return snapshot(issues=[issue(1, "status/review", effort="light")],
                        prs=[pr(10, 1, labels=labels, comments=list(comments))], state=state)

    def test_trusted_request_without_label_dispatches_review_fixer(self):
        actions, _, new = decide(self.snap([note("Changes requested:\n1. fix it", 5, 101)]))
        self.assertEqual([x["reason"] for x in dispatches(actions)], ["review"])
        self.assertIn("10", new["fix_dispatched_at"])

    def test_untrusted_request_does_not(self):
        actions, _, _ = decide(self.snap([note("Changes requested: x", 5, 101, author="stranger")]))
        self.assertEqual(dispatches(actions), [])

    def test_request_older_than_last_fixer_dispatch_does_not(self):
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(2)}}
        actions, _, _ = decide(self.snap([note("Changes requested: x", 5, 101)], state=st))
        self.assertEqual(dispatches(actions), [])

    def test_request_newer_than_last_fixer_dispatch_does(self):
        st = {"fix_dispatched": {"10": HEAD}, "fix_dispatched_at": {"10": t(40)}}
        actions, _, _ = decide(self.snap([note("Changes requested: x", 5, 101)], state=st))
        self.assertEqual([x["reason"] for x in dispatches(actions)], ["review"])

    def test_request_before_the_head_push_does_not(self):
        actions, _, _ = decide(self.snap([note("Changes requested: x", 90, 101)]))  # head pushed 60 min ago
        self.assertEqual(dispatches(actions), [])

    def test_request_answered_by_approval_does_not(self):
        ok = note(f"Approved for merge {HEAD[:7]}\nAnswers changes 101: fixed\nSigned: claude-lead\nLab role: lead",
                  2, 202)
        actions, _, _ = decide(self.snap([note("Changes requested: x", 5, 101), ok]))
        self.assertEqual(dispatches(actions), [])

    def test_label_path_still_works(self):
        actions, _, _ = decide(self.snap(labels=["changes-requested"]))
        self.assertEqual([x["reason"] for x in dispatches(actions)], ["review"])

    def test_no_request_no_dispatch(self):
        actions, _, _ = decide(self.snap())
        self.assertEqual(dispatches(actions), [])


if __name__ == "__main__":
    unittest.main()
