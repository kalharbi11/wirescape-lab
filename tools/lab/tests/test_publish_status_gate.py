# SPDX-License-Identifier: GPL-3.0-only
"""W2p (a): a PR whose handoff Status is not `done` is held with needs/lead and one comment."""
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(__file__))
import publish  # noqa: E402
from test_publish import BUILD, FIX, FakeGitHub  # noqa: E402

USAGE = publish.sanitise_usage({"model": "haiku", "num_turns": 4, "tokens": {"input": 1}, "cost_usd": 0.1})

# The Status line of #1268, which merged with a red must_pass and no approval.
STATUS_1268 = ("**Status:** partial. The probe fix is done, but `must_pass` is still red because of one test that "
               "was already failing at `main` and needs a file outside my paths (`facts/`")
HANDOFF_1268 = STATUS_1268 + "`).\n**Done:** the probe fix\n**Tests:** must_pass red\n**Not verified:** none\n**Next:** none\n"

NEWEST_20 = {
    1277: "done", 1275: "done", 1269: "done", 1267: "done", 1268: STATUS_1268[len("**Status:** "):],
    1265: "done", 1264: "done", 1261: "done", 1254: "done", 1257: "done", 1252: "done", 1247: "done",
    1248: "done", 1241: "done", 1237: "done (committed locally on the task branch; not pushed and no PR opened)",
    1229: "done", 1227: "done", 1225: "done", 1222: "done", 1219: "done",
}


def run(task, handoff):
    outcome = "pr_opened" if task["mode"] == "build" else "fix_pushed"
    gh = OrderedGH({"/repos/{repo}/pulls": []})
    with mock.patch.object(publish, "push_head", return_value="ok"):
        publish.execute(gh, task, USAGE, {"outcome": outcome, "push": True, "bad_files": []}, handoff, "/w", "T",
                        "b" * 40)
    pr = 41 if task["mode"] == "build" else 40
    held = {"labels": ["needs/lead"]} in [b for _, p, b in gh.calls if p == f"/repos/{{repo}}/issues/{pr}/labels"]
    held_comments = [b["body"] for _, p, b in gh.calls
                     if p == f"/repos/{{repo}}/issues/{pr}/comments" and b["body"].startswith("Held for the lead")]
    return held, held_comments


class OrderedGH(FakeGitHub):
    """Records every call in order; `fail` is a substring of a POST path that raises."""
    def __init__(self, gets=None, fail=None, order=None, graphql=None):
        super().__init__(gets)
        self.fail, self.order = fail, order if order is not None else []
        self.graphql = graphql if graphql is not None else {"data": {}}

    def post(self, path, body=None):
        self.order.append(("post", path, body))
        if self.fail and self.fail in path:
            raise RuntimeError("boom")
        super().post(path, body)
        if path.endswith("/pulls"):
            return {"number": 41, "node_id": "PR_x"}
        return self.graphql if path == "/graphql" else {}


def labelled(order):
    return [i for i, (k, p, b) in enumerate(order) if k == "post" and p.endswith("/labels") and b == {"labels": ["needs/lead"]}]


def graphql_calls(order):
    return [i for i, o in enumerate(order) if o[1] == "/graphql"]


def gate(task, handoff, existing=False, fail=None, graphql=None):
    """Run execute with a recording gh and push_head; returns (order, raised)."""
    order = []
    outcome = "pr_opened" if task["mode"] == "build" else "fix_pushed"
    gets = {"/repos/{repo}/pulls": [{"number": 41}] if existing else []}
    gh = OrderedGH(gets, fail, order, graphql)

    def push(*a, **k):
        order.append(("push", None, None))
        return "ok"
    raised = None
    with mock.patch.object(publish, "push_head", side_effect=push):
        try:
            publish.execute(gh, task, USAGE, {"outcome": outcome, "push": True, "bad_files": []}, handoff, "/w", "T",
                            "b" * 40)
        except RuntimeError as exc:
            raised = exc
    return order, raised


class HoldBeforePushTest(unittest.TestCase):
    PARTIAL = "**Status:** partial\n**Done:** x"

    def cases(self):
        return ((FIX, False), (BUILD, True))

    def test_label_before_push_on_an_existing_pr(self):
        for task, existing in self.cases():
            with self.subTest(mode=task["mode"]):
                order, raised = gate(task, self.PARTIAL, existing=existing)
                self.assertIsNone(raised)
                push = [i for i, o in enumerate(order) if o[0] == "push"][0]
                self.assertLess(labelled(order)[0], push)

    def test_label_failure_stops_the_push(self):
        for task, existing in self.cases():
            with self.subTest(mode=task["mode"]):
                order, raised = gate(task, self.PARTIAL, existing=existing, fail="/labels")
                self.assertIsNotNone(raised)
                self.assertFalse([o for o in order if o[0] == "push"])

    def test_new_pr_is_a_draft_labelled_before_comments(self):
        order, raised = gate(BUILD, self.PARTIAL)
        self.assertIsNone(raised)
        create = [o for o in order if o[1] and o[1].endswith("/pulls")][0]
        self.assertTrue(create[2]["draft"])
        comments = [i for i, o in enumerate(order) if o[1] and o[1].endswith("/comments")]
        self.assertLess(labelled(order)[0], comments[0])
        held = [o for o in order if o[1] and o[1].endswith("/comments") and o[2]["body"].startswith("Held for")]
        self.assertEqual(len(held), 1)
        self.assertEqual(len(comments), 2)

    def test_new_pr_stays_draft_and_labelled_when_a_comment_fails(self):
        order, raised = gate(BUILD, self.PARTIAL, fail="/comments")
        self.assertIsNotNone(raised)
        self.assertTrue([o for o in order if o[1] and o[1].endswith("/pulls")][0][2]["draft"])
        self.assertEqual(len(labelled(order)), 1)

    def test_new_pr_is_a_draft_when_the_label_fails(self):
        order, raised = gate(BUILD, self.PARTIAL, fail="/labels")
        self.assertIsNotNone(raised)
        self.assertTrue([o for o in order if o[1] and o[1].endswith("/pulls")][0][2]["draft"])

    def test_new_pr_is_marked_ready_last(self):
        order, raised = gate(BUILD, self.PARTIAL)
        self.assertIsNone(raised)
        self.assertEqual(graphql_calls(order), [len(order) - 1])
        comments = [i for i, o in enumerate(order) if o[1] and o[1].endswith("/comments")]
        self.assertEqual(len(comments), 2)
        self.assertLess(max(labelled(order) + comments), len(order) - 1)
        body = order[-1][2]
        self.assertEqual(body["variables"], {"id": "PR_x"})
        self.assertIn("markPullRequestReadyForReview", body["query"])

    def test_no_ready_when_the_label_or_a_comment_fails(self):
        for fail in ("/labels", "/comments"):
            with self.subTest(fail=fail):
                order, raised = gate(BUILD, self.PARTIAL, fail=fail)
                self.assertIsNotNone(raised)
                self.assertEqual(graphql_calls(order), [])

    def test_graphql_errors_raise(self):
        order, raised = gate(BUILD, self.PARTIAL, graphql={"errors": [{"message": "nope"}]})
        self.assertIsNotNone(raised)
        self.assertEqual(len(graphql_calls(order)), 1)
        self.assertTrue([o for o in order if o[1] and o[1].endswith("/pulls")][0][2]["draft"])
        self.assertEqual(len(labelled(order)), 1)

    def test_no_ready_for_existing_pr_fix_or_done(self):
        for task, existing, handoff in ((FIX, False, self.PARTIAL), (BUILD, True, self.PARTIAL),
                                        (FIX, False, "**Status:** done\n"), (BUILD, False, "**Status:** done\n"),
                                        (BUILD, True, "**Status:** done\n")):
            with self.subTest(mode=task["mode"], existing=existing, handoff=handoff):
                order, raised = gate(task, handoff, existing=existing)
                self.assertIsNone(raised)
                self.assertEqual(graphql_calls(order), [])

    def test_done_is_unchanged(self):
        for task, existing in ((FIX, False), (BUILD, False), (BUILD, True)):
            with self.subTest(mode=task["mode"], existing=existing):
                order, raised = gate(task, "**Status:** done\n", existing=existing)
                self.assertIsNone(raised)
                self.assertEqual(labelled(order), [])
                creates = [o for o in order if o[1] and o[1].endswith("/pulls")]
                self.assertTrue(all(o[2]["draft"] is False for o in creates))
                self.assertEqual(len(creates), 0 if existing or task["mode"] == "fix" else 1)
                kinds = [o[1].rsplit("/", 1)[-1] for o in order if o[0] == "post"]
                self.assertEqual(kinds[-1 if task["mode"] == "fix" else -2], "comments")


class StatusGateTest(unittest.TestCase):
    def test_modes(self):
        for task in (BUILD, FIX):
            for handoff, word in (("**Status:** partial\n**Done:** x", "partial"),
                                  ("**Status:** blocked\n**Done:** x", "blocked"),
                                  ("**Status:** Partial.\n", "partial"),
                                  ("**Done:** x\n", None), ("", None)):
                with self.subTest(mode=task["mode"], word=word, handoff=handoff):
                    held, comments = run(task, handoff)
                    self.assertTrue(held)
                    self.assertEqual(len(comments), 1)
                    self.assertIn(f"`{word}`" if word else "no Status field", comments[0])

    def test_done_changes_nothing(self):
        for task in (BUILD, FIX):
            for handoff in ("**Status:** done\n**Done:** x", "**Status:** Done.", "**Status:** done (local only)"):
                with self.subTest(mode=task["mode"], handoff=handoff):
                    self.assertEqual(run(task, handoff), (False, []))

    def test_1268_handoff_is_held(self):
        for task in (BUILD, FIX):
            held, comments = run(task, HANDOFF_1268)
            self.assertTrue(held)
            self.assertIn("`partial`", comments[0])

    def test_replay_of_the_20_newest_merged_prs(self):
        held = [n for n, status in NEWEST_20.items() if run(BUILD, f"**Status:** {status}")[0]]
        self.assertEqual(held, [1268])


if __name__ == "__main__":
    unittest.main()
