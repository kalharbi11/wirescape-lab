# SPDX-License-Identifier: GPL-3.0-only
"""The independent review role (WR-14): Tick's selection and wake rules, the pack, and apply validation."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import architect_apply as aa  # noqa: E402
import architect_pack  # noqa: E402
import tick  # noqa: E402
from helpers import HEAD, NOW, cfg, comment, flight, issue, labels_added, ops, pr, snapshot, t  # noqa: E402

SHA7 = HEAD[:7]


def snap(prs=None, issues=None, state=None, flight_=(), **kw):
    prs = [pr(10, 1, pushed_minutes_ago=30)] if prs is None else prs
    issues = [issue(1, "status/review", merge="architect")] if issues is None else issues
    return snapshot(issues=issues, prs=prs, state=state, flight=list(flight_), **kw)


def decide(s, **over):
    return tick.decide(s, dict(cfg(), **dict({"review_enabled": True}, **over)), NOW)


def reviews(actions):
    return [a["inputs"] for a in ops(actions, "dispatch")
            if a["workflow"] == tick.ARCH_WF and a["inputs"].get("role") == "review"]


class SelectionTest(unittest.TestCase):

    def wakes(self, s, **over):
        return reviews(decide(s, **over)[0])

    def test_green_unreviewed_waits_then_wakes(self):
        # Pushed 30 minutes ago, review_wait_minutes is 10, batch is 3.
        self.assertEqual(self.wakes(snap()), [{"role": "review", "reason": "waited"}])
        self.assertEqual(self.wakes(snap(prs=[pr(10, 1, pushed_minutes_ago=5)])), [])

    def test_disqualifying_comments(self):
        for body in (f"Reviewed {SHA7}: ok", "Changes requested:\n\n1. fix", f"Approved for merge {SHA7}\nok"):
            self.assertEqual(self.wakes(snap(prs=[pr(10, 1, pushed_minutes_ago=30, comments=[comment(body, 5)])])), [],
                             body)

    def test_comment_older_than_head_push_does_not_count(self):
        old = comment(f"Reviewed {SHA7}: ok", 50)
        self.assertEqual(len(self.wakes(snap(prs=[pr(10, 1, pushed_minutes_ago=30, comments=[old])]))), 1)

    def test_reviewed_for_another_head_does_not_count(self):
        other = comment("Reviewed bbbbbbb: ok", 5)
        self.assertEqual(len(self.wakes(snap(prs=[pr(10, 1, pushed_minutes_ago=30, comments=[other])]))), 1)

    def test_untrusted_comment_does_not_count(self):
        fake = comment(f"Reviewed {SHA7}: ok", 5, author="stranger")
        self.assertEqual(len(self.wakes(snap(prs=[pr(10, 1, pushed_minutes_ago=30, comments=[fake])]))), 1)

    def test_untrusted_pr_and_other_classes_are_not_picked(self):
        self.assertEqual(self.wakes(snap(prs=[pr(10, 1, pushed_minutes_ago=30, author="stranger")])), [])
        self.assertEqual(self.wakes(snap(issues=[issue(1, "status/review", merge="lead")])), [])

    def test_red_or_pending_head_is_not_picked(self):
        from helpers import run
        red = pr(10, 1, pushed_minutes_ago=30, runs=[run(conclusion="failure")])
        self.assertEqual(self.wakes(snap(prs=[red])), [])
        pending = pr(10, 1, pushed_minutes_ago=30, runs=[run(status="in_progress")])
        self.assertEqual(self.wakes(snap(prs=[pending])), [])

    def test_issue_with_and_without_newer_prep(self):
        def one(comments):
            return snapshot(issues=[issue(5, None, labels=["needs/architect"], comments=comments,
                                          label_since={"needs/architect": t(30)})])
        self.assertEqual(self.wakes(one([])), [{"role": "review", "reason": "waited"}])
        self.assertEqual(self.wakes(one([comment("Review prep: notes", 5)])), [])
        self.assertEqual(self.wakes(one([comment("Review prep: old", 50)])), [{"role": "review", "reason": "waited"}])
        self.assertEqual(self.wakes(one([comment("Review prep: x", 5, author="stranger")])),
                         [{"role": "review", "reason": "waited"}])

    def test_needs_lead_issue_is_picked(self):
        s = snapshot(issues=[issue(5, None, labels=["needs/lead"], label_since={"needs/lead": t(30)})])
        self.assertEqual(len(self.wakes(s)), 1)


class WakeRulesTest(unittest.TestCase):
    def two_more(self):
        return [issue(1, "status/review", merge="architect"), issue(2, "status/review", merge="architect"),
                issue(3, "status/review", merge="architect")]

    def test_batch_wakes_before_wait(self):
        prs = [pr(10 + i, i, head=str(i) * 40, pushed_minutes_ago=5) for i in (1, 2, 3)]
        s = snap(prs=prs, issues=self.two_more())
        self.assertEqual(reviews(decide(s)[0]), [{"role": "review", "reason": "batch"}])
        s = snap(prs=prs[:2], issues=self.two_more()[:2])
        self.assertEqual(reviews(decide(s)[0]), [])

    def test_gap_cap_and_one_at_a_time(self):
        self.assertEqual(reviews(decide(snap(state={"review": {"last_run_at": t(15)}}))[0]), [])
        self.assertEqual(len(reviews(decide(snap(state={"review": {"last_run_at": t(25)}}))[0])), 1)
        capped = {"day": {"date": tick.et_date(NOW), "review_runs": cfg()["review_max_runs_per_day"]}}
        self.assertEqual(reviews(decide(snap(state=capped))[0]), [])
        busy = snap(flight_=[flight("review waited", tick.ARCH_WF)])
        self.assertEqual(reviews(decide(busy)[0]), [])
        # A reviewer run in flight is not a review run.
        other = snap(flight_=[flight("reviewer gate", tick.ARCH_WF)])
        self.assertEqual(len(reviews(decide(other)[0])), 1)

    def test_disabled_switch_dispatches_nothing_and_keeps_state(self):
        prs = [pr(10 + i, i, head=str(i) * 40, pushed_minutes_ago=30) for i in (1, 2, 3)]
        s = snap(prs=prs, issues=self.two_more())
        self.assertEqual(len(reviews(decide(s)[0])), 1)  # enabled: would dispatch
        self.assertTrue(cfg().get("review_enabled"))  # shipped default is on (WR-14b)
        acts_off, _, new_off = decide(s, review_enabled=False)
        self.assertEqual(reviews(acts_off), [])
        self.assertNotIn("review_runs", new_off["day"])
        self.assertNotIn("dispatched_at", new_off.get("review", {}))

    def test_dispatch_records_state(self):
        _, _, new = decide(snap())
        self.assertEqual(new["day"]["review_runs"], 1)
        self.assertEqual(new["review"]["dispatched_at"], tick.iso(NOW))

    def test_no_label_and_architect_wake_unchanged(self):
        s = snap()
        with_review = decide(s)[0]
        without = decide(s, review_max_runs_per_day=0)[0]
        strip = lambda acts: [a for a in acts if not (a["op"] == "dispatch"  # noqa: E731
                                                       and a["inputs"].get("role") == "review")]
        self.assertEqual(strip(with_review), without)
        self.assertEqual(labels_added(with_review, 10), labels_added(without, 10))
        arch = lambda acts: [a for a in acts if a["op"] == "dispatch" and a["inputs"].get("role") == "architect"]  # noqa: E731
        self.assertEqual(arch(with_review), arch(without))


class PackTest(unittest.TestCase):
    def test_role_and_prompt(self):
        self.assertEqual(architect_pack.ROLE_LABELS["review"], ("needs/architect", "needs/lead"))
        text = architect_pack.PROMPTS["review"].format(d="/x", r="waited")
        self.assertIn("independent reviewer", text)
        self.assertIn("docs/roles/REVIEW.md", text)
        self.assertIn("/x/pack/README.md", text)
        self.assertEqual(cfg()["review"], {"model": "sonnet", "max_turns": 60, "budget_usd": 5})

    def test_readme_lists_only_review_ops(self):
        text = architect_pack.render_readme("review", [{"number": 3, "kind": "pr"}], set(), "waited")
        self.assertIn('"op":"review"', text)
        self.assertIn('"op":"prep"', text)
        self.assertNotIn('"op":"approve"', text)
        self.assertNotIn('"op":"set_labels"', text)

    def test_item_includes_task_block_body_and_handoff(self):
        item = {"number": 3, "kind": "pr", "title": "t", "body": "pr body", "labels": [], "author": "owner",
                "head_sha": HEAD, "pr": {"head": {"ref": "task/1-x"}}}
        data = {"task_issue": {"number": 1, "title": "T", "block": "merge: architect", "body": "issue body"},
                "runs": {}, "files": [], "handoff": "**Status:** done", "comments": []}
        os.environ.setdefault("OWNER_LOGIN", "owner")
        text = architect_pack.render_item(item, data)
        self.assertIn("issue body", text)
        self.assertIn("merge: architect", text)
        self.assertIn("**Status:** done", text)


def info(n, is_pr=True, **kw):
    base = {"number": n, "is_pr": is_pr, "state": "open", "trusted": True, "labels": [],
            "head_sha": HEAD if is_pr else None, "green": True, "review": "none"}
    base.update(kw)
    return base


CTX = {"special": {855, 856, 857}, "info": {40: info(40), 41: info(41, trusted=False), 12: info(12, False),
                                            13: info(13, False, state="closed"), 14: info(14, False)}}
PACK = {40: "k", 41: "k", 12: "k", 13: "k"}


class ApplyTest(unittest.TestCase):
    def run_(self, action):
        return aa.validate([action], "review", PACK, CTX)

    def ok(self, action):
        valid, skipped = self.run_(action)
        self.assertEqual(skipped, [], action)
        return valid[0]

    def bad(self, action, text=""):
        valid, skipped = self.run_(action)
        self.assertEqual(valid, [], action)
        self.assertIn(text, skipped[0][1])

    def test_valid_ok_and_changes(self):
        self.ok({"op": "review", "pr": 40, "sha": HEAD, "body": f"Looks right.\n\nReviewed {SHA7}: ok"})
        self.ok({"op": "review", "pr": 40, "body": f"Reviewed {SHA7}: ok\n\nSigned: claude-review, 2026-12-01"})
        self.ok({"op": "review", "pr": 40, "body": "Changes requested:\n\n1. Fix a.\n2. Fix b."})
        self.ok({"op": "prep", "number": 12, "body": "Review prep: the facts are in #3."})

    def test_wrong_sha_refused(self):
        self.bad({"op": "review", "pr": 40, "body": "Reviewed bbbbbbb: ok"}, "Reviewed <head sha7>")
        self.bad({"op": "review", "pr": 40, "sha": "d" * 40, "body": f"Reviewed {SHA7}: ok"}, "current head")

    def test_ok_line_must_be_last_non_signature_line(self):
        self.bad({"op": "review", "pr": 40, "body": f"Reviewed {SHA7}: ok\nbut also this"}, "Reviewed <head sha7>")

    def test_changes_need_prefix_and_numbered_list(self):
        self.bad({"op": "review", "pr": 40, "body": "Changes requested: fix it"}, "numbered list")
        self.bad({"op": "review", "pr": 40, "body": "Changes requested:\n\nfix it\n- a"}, "numbered list")
        self.bad({"op": "review", "pr": 40, "body": "Note first.\nChanges requested:\n\n1. a"}, "Reviewed <head sha7>")

    def test_approval_and_other_ops_refused(self):
        self.bad({"op": "approve", "pr": 40, "sha": HEAD}, "not allowed")
        self.bad({"op": "request_changes", "pr": 40, "body": "no"}, "not allowed")
        self.bad({"op": "comment", "number": 40, "body": "hi"}, "not allowed")
        self.bad({"op": "set_labels", "number": 40, "add": ["needs/architect"]}, "not allowed")
        self.bad({"op": "set_labels", "number": 40, "remove": ["needs/architect"]}, "not allowed")
        self.bad({"op": "create_issue", "title": "t", "body": "b"}, "not allowed")
        self.bad({"op": "frobnicate"}, "not allowed")
        self.bad({"op": "review", "pr": 40, "body": f"Approved for merge {SHA7}\nReviewed {SHA7}: ok"}, "control prefix")

    def test_targets(self):
        self.bad({"op": "review", "pr": 12, "body": f"Reviewed {SHA7}: ok"}, "not a pull request")
        self.bad({"op": "review", "pr": 41, "body": f"Reviewed {SHA7}: ok"}, "trusted")
        self.bad({"op": "review", "pr": 99, "body": f"Reviewed {SHA7}: ok"}, "not found")
        self.bad({"op": "prep", "number": 40, "body": "Review prep: x"}, "is a pull request")
        self.bad({"op": "prep", "number": 13, "body": "Review prep: x"}, "not an open issue")
        self.bad({"op": "prep", "number": 14, "body": "Review prep: x"}, "not an item")
        self.bad({"op": "prep", "number": 12, "body": "notes"}, "Review prep:")

    def test_one_comment_per_item(self):
        valid, skipped = aa.validate([{"op": "review", "pr": 40, "body": f"Reviewed {SHA7}: ok"},
                                      {"op": "review", "pr": 40, "body": "Changes requested:\n\n1. a"}],
                                     "review", PACK, CTX)
        self.assertEqual((len(valid), len(skipped)), (1, 1))

    def test_apply_posts_comment_only(self):
        class GH:
            def __init__(self):
                self.calls = []

            def post(self, path, body=None):
                self.calls.append(("post", path, body))
                return {}

            def patch(self, *a, **k):
                self.calls.append(("patch",))

            def delete(self, *a, **k):
                self.calls.append(("delete",))

        gh = GH()
        aa.apply_action(gh, {"op": "review", "pr": 40, "body": "Changes requested:\n\n1. a"}, "review", [])
        aa.apply_action(gh, {"op": "review", "pr": 40, "body": f"Reviewed {SHA7}: ok"}, "review", [])
        self.assertEqual(len(gh.calls), 2)
        self.assertTrue(all(c[0] == "post" and c[1].endswith("/issues/40/comments") for c in gh.calls))
        self.assertTrue(gh.calls[0][2]["body"].startswith("Changes requested:"))
        self.assertIn("Signed: claude-review", gh.calls[1][2]["body"])


if __name__ == "__main__":
    unittest.main()
