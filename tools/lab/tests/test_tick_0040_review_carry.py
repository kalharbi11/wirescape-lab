# SPDX-License-Identifier: GPL-3.0-only
"""0040 §3 step 6 (A280): a review of the content head carries to a merge-of-main head; `tools/lab/**` stays
exact-head (A256)."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from helpers import HEAD, comment, issue, pr, run, t  # noqa: E402
from test_review_role import decide, reviews, snap  # noqa: E402

NEW = "b" * 40


def carried(paths=None, body=None, at_ago=120):
    """PR 10 at a merge-of-main head NEW whose content head HEAD was first seen `at_ago` minutes ago and was
    reviewed 60 minutes ago (when `body` is given)."""
    lab = bool(paths) and any(x.startswith("tools/lab/") for x in paths)
    runs = [run(), run("Agent settings canary", run_id=2)] if lab else None
    p = pr(10, 1, head=NEW, pushed_minutes_ago=30, comments=[comment(body, 60)] if body else [], runs=runs)
    p["content_carry"] = True
    if paths is not None:
        p["changed_paths"] = paths
    state = {"content_head": {"10": {"head": HEAD, "seen": HEAD, "verdict": "success", "at": t(at_ago)}}}
    task = issue(1, "status/review", merge="architect", **({"paths": "tools/lab/**"} if lab else {}))
    return snap(prs=[p], issues=[task], state=state)


class ReviewCarryTest(unittest.TestCase):
    def test_review_of_content_head_carries(self):
        self.assertEqual(reviews(decide(carried(body=f"Reviewed {HEAD[:7]}: ok"))[0]), [])

    def test_no_review_of_content_head_still_wakes(self):
        self.assertEqual(len(reviews(decide(carried())[0])), 1)

    def test_review_older_than_the_era_does_not_carry(self):
        self.assertEqual(len(reviews(decide(carried(body=f"Reviewed {HEAD[:7]}: ok", at_ago=30))[0])), 1)

    def test_lab_tooling_stays_exact_head(self):
        got = decide(carried(paths=["tools/lab/tick.py"], body=f"Reviewed {HEAD[:7]}: ok"))[0]
        self.assertEqual(len(reviews(got)), 1)


if __name__ == "__main__":
    unittest.main()
