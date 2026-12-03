# SPDX-License-Identifier: GPL-3.0-only
"""W2o (A219): one trusted exact-head review-marker parser for the wake, review_state, P10, the review pack and apply."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import architect_apply as aa  # noqa: E402
import architect_pack  # noqa: E402
import tick  # noqa: E402
from helpers import APP, HEAD, NOW, OWNER, cfg, comment, issue, ops, pr, snapshot, t  # noqa: E402
from test_review_role import decide, reviews  # noqa: E402
from test_tick import other_pr, rcomment  # noqa: E402
from test_tick_merge_check import approved_pr, decide as merge_decide, on_cfg  # noqa: E402

S7 = HEAD[:7]
OK = f"Reviewed {S7}: ok"
CHANGES = f"Reviewed {S7}: changes requested"


class ParserTest(unittest.TestCase):
    def test_own_line_after_text(self):
        self.assertEqual(aa.review_marker(f"Looks right.\n\n{OK}\n\nSigned: x", HEAD), "ok")
        self.assertEqual(aa.review_marker(f"Notes\n{CHANGES}", HEAD), "changes")
        self.assertEqual(aa.review_marker(OK + "\r\n", HEAD), "ok")

    def test_not_on_its_own_line(self):
        self.assertIsNone(aa.review_marker(f"I said {OK} before", HEAD))
        self.assertIsNone(aa.review_marker(f"{OK} and more", HEAD))
        self.assertIsNone(aa.review_marker(f"    {OK}", HEAD))

    def test_quote_and_fence_do_not_count(self):
        self.assertIsNone(aa.review_marker(f"> {OK}\n", HEAD))
        self.assertIsNone(aa.review_marker(f">{OK}", HEAD))
        self.assertIsNone(aa.review_marker(f"```\n{OK}\n```", HEAD))
        self.assertIsNone(aa.review_marker(f"~~~text\n{OK}\n~~~", HEAD))
        self.assertIsNone(aa.review_marker(f"```\n{OK}", HEAD))  # an unclosed fence runs to the end
        self.assertEqual(aa.review_marker(f"```\nx\n```\n{OK}", HEAD), "ok")

    def test_exact_head_only(self):
        self.assertIsNone(aa.review_marker("Reviewed bbbbbbb: ok", HEAD))
        self.assertIsNone(aa.review_marker(OK, "b" * 40))
        self.assertEqual(aa.review_marker(f"Reviewed {HEAD}: ok", HEAD), "ok")


def state_of(p):
    md = tick.decide(snapshot(prs=[p]), cfg(), NOW)[1]
    return next(ln for ln in md.splitlines() if ln.startswith("- #20 ") and "PR" in ln)


class ReviewStateTest(unittest.TestCase):
    def test_marker_after_a_paragraph_counts(self):
        line = state_of(other_pr(comments=[rcomment(f"I read the diff.\n\n{OK}\n\nSigned: claude-review", 10)]))
        self.assertTrue(line.endswith("reviewed ok, waits for the owner"), line)
        line = state_of(other_pr(comments=[rcomment(f"Found a gap.\n\n{CHANGES}", 10)]))
        self.assertTrue(line.endswith("changes requested"), line)

    def test_quote_fence_and_untrusted_do_not(self):
        for body, author in ((f"> {OK}\n\nWhy?", OWNER), (f"```\n{OK}\n```", OWNER), (f"text\n{OK}", "stranger")):
            line = state_of(other_pr(comments=[rcomment(body, 10, author=author)]))
            self.assertFalse(line.endswith("waits for the owner"), (body, line))

    def test_p10_reads_the_same_marker(self):
        def merged(body, author=APP):
            p = approved_pr(changed=("tools/lab/tick.py",))
            p["review_evidence"] = {"head_since": t(60), "reviews": [],
                                    "comments": [{"id": 1, "author": author, "body": body, "created_at": t(8)}]}
            return bool(ops(merge_decide(on_cfg(), p)[0], "merge"))
        self.assertTrue(merged(f"Reviewed it.\n\n{OK}\nSigned: claude-review"))
        self.assertFalse(merged(f"> {OK}"))
        self.assertFalse(merged(f"```\n{OK}\n```"))
        self.assertFalse(merged(OK, author="stranger"))


class WakeTest(unittest.TestCase):
    def wakes(self, s):
        return reviews(decide(s)[0])

    def snap(self, prs, issues=()):
        from helpers import issue as mk
        return snapshot(issues=[mk(1, "status/review", merge="architect"), *issues], prs=prs)

    def test_marker_after_text_suppresses_and_quote_fence_do_not(self):
        def one(body, author=APP):
            return self.wakes(self.snap([pr(10, 1, pushed_minutes_ago=30, comments=[comment(body, 5, author=author)])]))
        self.assertEqual(one(f"Fine.\n\n{OK}\n\nSigned: claude-review"), [])
        self.assertEqual(one(f"> {OK}"), [{"role": "review", "reason": "waited"}])
        self.assertEqual(one(f"```\n{OK}\n```"), [{"role": "review", "reason": "waited"}])
        self.assertEqual(one(OK, author="stranger"), [{"role": "review", "reason": "waited"}])

    def test_reviewed_pr_plus_new_issue_wakes_for_the_issue_only(self):
        reviewed = pr(10, 1, pushed_minutes_ago=30, comments=[comment(f"Fine.\n\n{OK}", 5)])
        new = issue(5, None, labels=["needs/architect"], label_since={"needs/architect": t(30)})
        s = self.snap([reviewed], [new])
        tk = tick._Decider(s, dict(cfg(), review_enabled=True), NOW)
        tk.verdicts()
        self.assertEqual([i["number"] for i in tk.review_items()], [5])
        bare = self.snap([pr(10, 1, pushed_minutes_ago=30)], [new])
        tk = tick._Decider(bare, dict(cfg(), review_enabled=True), NOW)
        tk.verdicts()
        self.assertEqual([i["number"] for i in tk.review_items()], [10, 5])

    def test_new_head_stays_eligible(self):
        old = comment("Reviewed bbbbbbb: ok", 5)
        tk = tick._Decider(self.snap([pr(10, 1, pushed_minutes_ago=30, comments=[old])]),
                           dict(cfg(), review_enabled=True), NOW)
        tk.verdicts()
        self.assertEqual([i["number"] for i in tk.review_items()], [10])


class FakeGH:
    """Serves the timeline, commit and reviews reads of the pack and of apply."""

    def __init__(self, timelines, pushed="2026-12-03T00:00:00Z"):
        self.timelines, self.pushed, self.posts = timelines, pushed, []

    def get_all(self, path, **kw):
        if path.endswith("/timeline"):
            return self.timelines[int(path.split("/")[-2])]
        return []

    def get(self, path, **kw):
        assert "/git/commits/" in path, path
        return {"committer": {"date": self.pushed}}

    def post(self, path, body=None):
        self.posts.append((path, body))
        return {}


def commented(body, when="2026-12-03T01:00:00Z", who=APP):
    return {"event": "commented", "user": {"login": who}, "body": body, "created_at": when}


def labeled(name, when="2026-12-03T00:30:00Z"):
    return {"event": "labeled", "label": {"name": name}, "created_at": when}


class PackTest(unittest.TestCase):
    def setUp(self):
        os.environ.setdefault("OWNER_LOGIN", OWNER)
        os.environ.setdefault("APP_SLUG", "lab")

    def items(self):
        return [{"number": 10, "kind": "pr", "title": "p", "body": "", "labels": [], "author": OWNER, "head_sha": HEAD},
                {"number": 5, "kind": "issue", "title": "i", "body": "", "labels": ["needs/architect"],
                 "author": OWNER, "head_sha": None}]

    def test_reviewed_pr_left_out_and_issue_kept(self):
        gh = FakeGH({10: [commented(f"Fine.\n\n{OK}", who=OWNER)], 5: [labeled("needs/architect")]})
        self.assertEqual([i["number"] for i in architect_pack.needing_review(gh, self.items())], [5])

    def test_quote_is_not_a_review_and_prepped_issue_is_left_out(self):
        gh = FakeGH({10: [commented(f"> {OK}", who=OWNER)],
                     5: [labeled("needs/architect"), commented("Review prep: facts", who=OWNER)]})
        self.assertEqual([i["number"] for i in architect_pack.needing_review(gh, self.items())], [10])

    def test_new_head_stays(self):
        gh = FakeGH({10: [commented("Reviewed bbbbbbb: ok", who=OWNER)], 5: [labeled("needs/architect")]})
        self.assertEqual([i["number"] for i in architect_pack.needing_review(gh, self.items())], [10, 5])


class ApplyDuplicateTest(unittest.TestCase):
    CTX = {"info": {10: {"head_sha": HEAD, "labels": []}, 5: {"head_sha": None, "labels": ["needs/architect"]}}}

    def setUp(self):
        os.environ.setdefault("OWNER_LOGIN", OWNER)
        os.environ.setdefault("APP_SLUG", "lab")

    def test_same_head_review_posted_meanwhile_is_skipped(self):
        gh = FakeGH({10: [commented(f"Done.\n\n{OK}\nSigned: claude-review", who=OWNER)]})
        why = aa.duplicate_review(gh, {"op": "review", "pr": 10, "body": OK}, self.CTX)
        self.assertIn("already has a review", why)

    def test_no_review_yet_or_other_head_posts(self):
        for timeline in ([], [commented("Reviewed bbbbbbb: ok", who=OWNER)], [commented(f"> {OK}", who=OWNER)]):
            gh = FakeGH({10: timeline})
            self.assertIsNone(aa.duplicate_review(gh, {"op": "review", "pr": 10, "body": OK}, self.CTX))

    def test_prep_already_there_is_skipped(self):
        gh = FakeGH({5: [labeled("needs/architect"), commented("Review prep: x", who=OWNER)]})
        self.assertIn("already", aa.duplicate_review(gh, {"op": "prep", "number": 5, "body": "Review prep: y"}, self.CTX))
        gh = FakeGH({5: [commented("Review prep: old", "2026-12-03T00:10:00Z", OWNER), labeled("needs/architect")]})
        self.assertIsNone(aa.duplicate_review(gh, {"op": "prep", "number": 5, "body": "Review prep: y"}, self.CTX))


if __name__ == "__main__":
    unittest.main()
