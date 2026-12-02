# SPDX-License-Identifier: GPL-3.0-only
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import architect_apply as aa  # noqa: E402
import architect_pack  # noqa: E402

ENV = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-agent", "GITHUB_REPOSITORY": "o/r"}
HEAD = "c" * 40
BLOCK = "## Task block\n```\npaths: engine/**\neffort: light\nmerge: lead\n```\n"


def info(n, is_pr=False, **kw):
    base = {"number": n, "is_pr": is_pr, "state": "open", "trusted": True, "labels": [], "head_sha": HEAD if is_pr else None,
            "green": True, "review": "none"}
    base.update(kw)
    return base


CTX = {"special": {855, 856, 857},
       "info": {40: info(40, True, labels=["needs/architect"]), 41: info(41, True, green=False),
                42: info(42, True, trusted=False), 43: info(43, True, review="design-gate"),
                44: info(44, True, review="design-gate", labels=["design-changes"]),
                12: info(12, labels=["status/queued"]), 13: info(13, trusted=False), 14: info(14, state="closed")}}
PACK = {40: "40:k", 41: "41:k", 42: "42:k", 43: "43:k", 44: "44:k", 12: "12:k"}


def run(actions, role="architect", pack=PACK):
    return aa.validate(actions, role, pack, CTX)


class ValidateTest(unittest.TestCase):
    def ok(self, action, role="architect"):
        valid, skipped = run([action], role)
        self.assertEqual(skipped, [], action)
        return valid[0]

    def bad(self, action, role="architect", text=""):
        valid, skipped = run([action], role)
        self.assertEqual(valid, [], action)
        self.assertIn(text, skipped[0][1])

    def test_approve(self):
        self.ok({"op": "approve", "pr": 40, "sha": HEAD, "note": "fine"})
        self.bad({"op": "approve", "pr": 40, "sha": HEAD[:7]}, text="current head")
        self.bad({"op": "approve", "pr": 40, "sha": "d" * 40}, text="current head")
        self.bad({"op": "approve", "pr": 41, "sha": HEAD}, text="not green")
        self.bad({"op": "approve", "pr": 42, "sha": HEAD}, text="trusted")
        self.bad({"op": "approve", "pr": 12, "sha": HEAD}, text="not a pull request")
        self.bad({"op": "approve", "pr": 99, "sha": HEAD}, text="not found")
        self.bad({"op": "approve", "pr": 40, "sha": HEAD}, role="reviewer", text="not allowed")
        valid, _ = aa.validate([{"op": "approve", "pr": 40, "sha": HEAD}], "architect", {12: "k"}, CTX)
        self.assertEqual(valid, [])  # not an item of this run

    def test_one_verdict_per_pr(self):
        valid, skipped = run([{"op": "approve", "pr": 40, "sha": HEAD},
                              {"op": "request_changes", "pr": 40, "body": "no"}])
        self.assertEqual([a["op"] for a in valid], ["approve"])
        self.assertIn("already", skipped[0][1])

    def test_comment_and_control_prefixes(self):
        self.ok({"op": "comment", "number": 13, "body": "noted"})
        for body in ("Approved for merge cccccc", "  Released: reset", "INFRA: x", "Lead claim: me", "", "x" * 20001):
            self.bad({"op": "comment", "number": 12, "body": body})
        self.ok({"op": "comment", "number": 13, "body": "Merge main: please"})
        self.bad({"op": "comment", "number": 856, "body": "```json\n{}\n```"}, text="ledger")
        self.bad({"op": "comment", "number": 13, "body": "x"}, role="reviewer", text="not an item")

    def test_set_labels(self):
        a = self.ok({"op": "set_labels", "number": 12, "add": ["status/ready"], "remove": ["needs/lead"]})
        self.assertEqual(a["labels"], ["status/queued"])
        self.bad({"op": "set_labels", "number": 12, "add": ["architect-approved"]}, text="only status")
        self.bad({"op": "set_labels", "number": 12, "add": ["status/ready", "status/blocked"]}, text="more than one")
        self.bad({"op": "set_labels", "number": 855, "add": ["needs/lead"]}, text="board")
        self.bad({"op": "set_labels", "number": 12, "add": "needs/lead"}, text="bad add")
        self.ok({"op": "set_labels", "number": 40, "add": ["design-reviewed"], "remove": ["needs/design-review"]},
                role="reviewer")
        self.bad({"op": "set_labels", "number": 40, "add": ["status/ready"]}, role="reviewer", text="not allowed")

    def test_create_issue(self):
        self.ok({"op": "create_issue", "title": "Task", "body": BLOCK, "labels": ["status/queued"]})
        self.ok({"op": "create_issue", "title": "Note", "body": "text", "labels": []})
        self.bad({"op": "create_issue", "title": "Task", "body": "no block", "labels": ["status/ready"]},
                 text="invalid task block")
        self.bad({"op": "create_issue", "title": "a\nb", "body": "x"}, text="bad title")
        self.bad({"op": "create_issue", "title": "T", "body": "x", "labels": ["agents/paused"]}, text="not allowed")
        self.ok({"op": "create_issue", "title": "Owner review: knob feel", "body": "brief",
                 "labels": ["owner-reviews", "needs/owner"]}, role="reviewer")
        self.bad({"op": "create_issue", "title": "Idea", "body": "x"}, role="reviewer", text="title must start")
        self.bad({"op": "create_issue", "title": "Design proposal: x", "body": BLOCK}, role="reviewer",
                 text="task block")
        self.bad({"op": "create_issue", "title": "Design proposal: x", "body": "x", "labels": ["status/queued"]},
                 role="reviewer", text="not allowed")

    def test_update_close_reset_flag(self):
        self.ok({"op": "update_issue", "number": 12, "body": BLOCK})
        self.bad({"op": "update_issue", "number": 12, "body": "lost the block"}, text="valid task block")
        self.bad({"op": "update_issue", "number": 13, "title": "x"}, text="not trusted")
        self.bad({"op": "update_issue", "number": 40, "title": "x"}, text="is a pull request")
        self.ok({"op": "close_issue", "number": 12, "reason": "not_planned"})
        self.bad({"op": "close_issue", "number": 14, "reason": "completed"}, text="not open")
        self.bad({"op": "close_issue", "number": 12, "reason": "duplicate"}, text="bad reason")
        self.ok({"op": "reset_attempts", "number": 12})
        self.ok({"op": "set_flag", "name": "queue_exhausted", "value": True})
        self.bad({"op": "set_flag", "name": "paused", "value": True}, text="only queue_exhausted")
        self.bad({"op": "set_flag", "name": "queue_exhausted", "value": 1})

    def test_reviewer_request_changes_only_on_gates(self):
        self.ok({"op": "request_changes", "pr": 43, "body": "tighten the knob"}, role="reviewer")
        self.bad({"op": "request_changes", "pr": 40, "body": "x"}, role="reviewer", text="gate")
        self.bad({"op": "request_changes", "pr": 44, "body": "x"}, role="reviewer", text="gate")

    def test_garbage(self):
        self.assertEqual(aa.validate({"op": "x"}, "architect", PACK, CTX)[1][0][1], "actions.json is not a JSON list")
        valid, skipped = run([5, {"op": 3}, {"op": "merge", "pr": 40}])
        self.assertEqual(valid, [])
        self.assertEqual(len(skipped), 3)
        valid, skipped = run([{"op": "set_flag", "name": "queue_exhausted", "value": True}] * 105)
        self.assertEqual(len(valid), aa.MAX_ACTIONS)
        self.assertIn("more than", skipped[-1][1])


class HelpersTest(unittest.TestCase):
    def test_pack_items_from_keeps_current_items_only(self):
        current = [{"number": 40}, {"number": 12}]
        entries = [{"number": 40, "key": "40:a"}, {"number": 99, "key": "99:x"}, {"number": 12, "key": 5}, "junk"]
        self.assertEqual(aa.pack_items_from(entries, current), {40: "40:a"})
        self.assertEqual(aa.pack_items_from(None, current), {})

    def test_signed(self):
        with mock.patch.object(aa, "et_date", return_value="2026-11-28"):
            self.assertEqual(aa.signed("hi", "reviewer"), "hi\n\nSigned: claude-reviewer, 2026-11-28")
            self.assertEqual(aa.signed("hi\nSigned: x, y", "architect"), "hi\nSigned: x, y")

    def test_report_is_capped(self):
        text = aa.report_text("architect", "batch", "\n".join(["@owner line"] * 100), {"comment": 2},
                              [(i, "r") for i in range(20)], "no doc edits", "url")
        self.assertLessEqual(len(text.splitlines()), 60)
        self.assertNotIn("@owner", text)

    def test_readme_doc_paths_are_the_apply_check(self):
        text = architect_pack.render_readme("architect", [], set(), "batch")
        doc_paths = architect_pack.block.load_config()["architect_doc_paths"]
        for g in doc_paths:
            self.assertIn(f"`{g}`", text)
        self.assertNotIn("`docs/`,", text)
        self.assertEqual(aa.paths_outside(["CLAUDE.md", "docs/workflow/CURRENT.md"], doc_paths), ["CLAUDE.md"])

    @mock.patch.dict(os.environ, ENV)
    def test_select_items_matches_role(self):
        cfg = {"board_issue": 855, "ledger_issue": 856, "codex_issue": 857}
        raw = [{"number": 855, "labels": [{"name": "needs/lead"}]},
               {"number": 5, "labels": [{"name": "needs/design-review"}], "user": {"login": "owner"}},
               {"number": 6, "labels": [{"name": "needs/lead"}], "pull_request": {}, "user": {"login": "x"}}]
        self.assertEqual([i["number"] for i in architect_pack.select_items(raw, cfg, "architect")], [6])
        self.assertEqual([i["number"] for i in architect_pack.select_items(raw, cfg, "reviewer")], [5])


class FakeGitHub:
    repo = "o/r"

    def __init__(self):
        self.calls = []

    def post(self, path, body=None):
        self.calls.append(("POST", path, body))
        return {"number": 77}

    def patch(self, path, body=None):
        self.calls.append(("PATCH", path, body))

    def delete(self, path):
        self.calls.append(("DELETE", path, None))

    def get(self, path, **params):
        return {"labels": []}


class ApplyTest(unittest.TestCase):
    def test_approve_sequence(self):
        gh = FakeGitHub()
        with mock.patch.object(aa, "et_date", return_value="2026-11-28"):
            aa.apply_action(gh, {"op": "approve", "pr": 40, "sha": HEAD, "note": "good"}, "architect", [])
        self.assertEqual(gh.calls[0], ("POST", "/repos/{repo}/issues/40/comments",
                                       {"body": "Approved for merge ccccccc\n\ngood\n\nSigned: claude-architect, 2026-11-28"}))
        self.assertEqual(gh.calls[1], ("POST", "/repos/{repo}/issues/40/labels", {"labels": ["architect-approved"]}))
        self.assertEqual(gh.calls[2], ("DELETE", "/repos/{repo}/issues/40/labels/needs%2Farchitect", None))

    def test_reviewer_request_changes_labels(self):
        gh = FakeGitHub()
        aa.apply_action(gh, {"op": "request_changes", "pr": 43, "body": "x"}, "reviewer", [])
        self.assertTrue(gh.calls[0][2]["body"].startswith("Changes requested:\n\nx\n\nSigned: claude-reviewer"))
        self.assertEqual(gh.calls[1][2], {"labels": ["design-changes", "changes-requested"]})
        self.assertEqual(len(gh.calls), 2)

    def test_set_labels_swaps_status(self):
        gh = FakeGitHub()
        aa.apply_action(gh, {"op": "set_labels", "number": 12, "add": ["status/ready", "needs/owner"],
                             "remove": ["needs/lead"], "labels": ["status/queued"]}, "architect", [])
        self.assertEqual([c[:2] for c in gh.calls], [
            ("DELETE", "/repos/{repo}/issues/12/labels/status%2Fqueued"),
            ("POST", "/repos/{repo}/issues/12/labels"), ("POST", "/repos/{repo}/issues/12/labels"),
            ("DELETE", "/repos/{repo}/issues/12/labels/needs%2Flead")])

    def test_close_and_create(self):
        gh, created = FakeGitHub(), []
        aa.apply_action(gh, {"op": "create_issue", "title": "T", "body": "b", "labels": []}, "architect", created)
        aa.apply_action(gh, {"op": "close_issue", "number": 12, "reason": "completed", "comment": ""}, "architect", [])
        self.assertEqual(created, [77])
        self.assertEqual(gh.calls[-1], ("PATCH", "/repos/{repo}/issues/12", {"state": "closed",
                                                                            "state_reason": "completed"}))


    def test_block_text_round_trips(self):
        body = ("## Task block\n```\npaths: engine/**, docs/x.md\nread first: docs/a.md, docs/b.md\n"
                "must_pass: python -m a\nmust_pass: ctest -R a\ndone when: it passes\neffort: heavy\n"
                "merge: lead\ndepends: #12, #13\norder: 100\ninputs: ledger\n```\n")
        blk, errors = architect_pack.block.parse_block(body)
        self.assertEqual(errors, [])
        text = architect_pack.block_text(body)
        self.assertIn("must_pass: python -m a\nmust_pass: ctest -R a", text)
        self.assertIn("depends: #12, #13", text)
        back, errors = architect_pack.block.parse_block("## Task block\n```\n" + text + "\n```\n")
        self.assertEqual(errors, [])
        self.assertEqual(back, blk)
        none_deps = body.replace("depends: #12, #13", "depends: none")
        self.assertIn("depends: none", architect_pack.block_text(none_deps))

    def test_docs_pr_refuses_a_protected_path_touched_by_any_commit(self):
        # Review of #1182: a commit that changes `.claude/**` and a later revert leave the diff clean.
        gh, cfg = FakeGitHub(), aa.block.load_config()
        with mock.patch.object(aa, "changed_files", return_value=["docs/workflow/a.md"]), \
                mock.patch.object(aa, "history_files", return_value=[".claude/settings.json", "docs/workflow/a.md"]), \
                mock.patch.object(aa, "push_head", side_effect=AssertionError("pushed")):
            out = aa.docs_pr(gh, cfg, "architect", "/w", "docs", "123", "T")
        self.assertTrue(out.startswith("no docs PR: outside architect_doc_paths"), out)
        self.assertIn(".claude/settings.json", out)

    def test_docs_pr_body_names_files_without_mentions_or_closing_keywords(self):
        gh, cfg = FakeGitHub(), aa.block.load_config()
        files = ["docs/workflow/@owner.md", "docs/workflow/closes #12.md"]
        with mock.patch.object(aa, "changed_files", return_value=files), \
                mock.patch.object(aa, "history_files", return_value=files), \
                mock.patch.object(aa, "push_head", return_value="ok"):
            self.assertEqual(aa.docs_pr(gh, cfg, "architect", "/w", "docs", "123", "T"), "docs PR #77 (2 files)")
        body = gh.calls[0][2]["body"]
        self.assertNotIn("@owner", body)
        self.assertIsNone(aa.first_closes(body))

if __name__ == "__main__":
    unittest.main()
