# SPDX-License-Identifier: GPL-3.0-only
import json
import os
import sys
import tempfile
import unittest
from unittest import mock
from urllib.parse import unquote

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
                12: info(12, labels=["status/queued"]), 13: info(13, trusted=False), 14: info(14, state="closed"),
                45: info(45, True, head_ref="lead/run-2026-12-02"), 46: info(46, True, head_ref="architect/run-7"),
                47: info(47, True, head_ref="feature/x"), 48: info(48, True, head_ref="lead/run-3", trusted=False),
                49: info(49, True, head_ref="lead/run-4", state="closed")}}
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

    def test_create_issue_status_blocked(self):
        self.ok({"op": "create_issue", "title": "Task", "body": BLOCK, "labels": ["status/blocked"]})
        self.bad({"op": "create_issue", "title": "Task", "body": "no block", "labels": ["status/blocked"]},
                 text="invalid task block")
        self.bad({"op": "create_issue", "title": "Task", "body": BLOCK,
                  "labels": ["status/blocked", "status/queued"]}, text="more than one status")

    def test_update_close_reset_flag(self):
        self.ok({"op": "update_issue", "number": 12, "body": BLOCK})
        self.bad({"op": "update_issue", "number": 12, "body": "lost the block"}, text="valid task block")
        self.bad({"op": "update_issue", "number": 13, "title": "x"}, text="not trusted")
        self.bad({"op": "update_issue", "number": 40, "title": "x"}, text="is a pull request")
        self.ok({"op": "close_issue", "number": 12, "reason": "not_planned"})
        self.bad({"op": "close_issue", "number": 14, "reason": "completed"}, text="not open")
        self.bad({"op": "close_issue", "number": 12, "reason": "duplicate"}, text="bad reason")
        self.ok({"op": "close_issue", "number": 45, "reason": "not_planned", "comment": "superseded by #50"})
        self.ok({"op": "close_issue", "number": 46, "reason": "not_planned"})
        self.bad({"op": "close_issue", "number": 47, "reason": "not_planned"}, text="is a pull request")
        self.bad({"op": "close_issue", "number": 48, "reason": "not_planned"}, text="is a pull request")
        self.bad({"op": "close_issue", "number": 49, "reason": "not_planned"}, text="not open")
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

    def test_close_superseded_docs_pr_comments_then_closes(self):
        gh = FakeGitHub()
        with mock.patch.object(aa, "et_date", return_value="2026-12-03"):
            aa.apply_action(gh, {"op": "close_issue", "number": 45, "reason": "not_planned",
                                 "comment": "superseded by #50"}, "architect", [])
        self.assertEqual(gh.calls[0][:2], ("POST", "/repos/{repo}/issues/45/comments"))
        self.assertEqual(gh.calls[-1], ("PATCH", "/repos/{repo}/issues/45", {"state": "closed",
                                                                            "state_reason": "not_planned"}))

    def test_item_info_carries_pr_head_ref(self):
        now = aa.datetime.now(aa.timezone.utc)
        self.assertEqual(aa.item_info(PRRefGitHub("lead/run-x"), aa.block.load_config(), 61, now)["head_ref"],
                         "lead/run-x")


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


# The Lead role (0034 §6.4, V3-13) ---------------------------------------------------------------

LEAD_CTX = {"special": {855, 856, 857},
            "info": {**CTX["info"],
                     50: info(50, True, files=["tools/lab/tick.py", "tools/lab/tests/test_tick.py"]),
                     51: info(51, True, files=["tools/lab/x.py", ".github/workflows/ci.yml"]),
                     52: info(52, True, files=["proposals/0099-x.md"]),
                     53: info(53, True, files=["docs/workflow/milestones/m1.md"]),
                     54: info(54, True, files=["tools/lab/new.py", "CLAUDE.md"]),  # CLAUDE.md is a previous_filename
                     55: info(55, True, files=None),
                     56: info(56, True),  # no file list read at all
                     57: info(57, True, labels=["needs/architect"], files=["tools/lab/x.py"])}}
LEAD_PACK = {**PACK, **{n: f"{n}:k" for n in range(50, 58)}}


def lead_run(actions, role="lead", ctx=LEAD_CTX, pack=LEAD_PACK):
    return aa.validate(actions, role, pack, ctx)


class FilesGitHub(FakeGitHub):
    """Enough of GitHub for item_info on one open, trusted, same-repo PR."""

    def __init__(self, files, changed=None):
        super().__init__()
        self.files, self.changed, self.paths = files, changed, []

    def get(self, path, **params):
        if path.endswith("/pulls/60"):
            return {"head": {"sha": HEAD, "repo": {"full_name": "o/r"}}, "body": "",
                    "changed_files": self.changed if self.changed is not None else len(self.files if isinstance(self.files, list) else [])}
        if "/commits/" in path:
            return {"commit": {"committer": {"date": "2026-12-01T00:00:00Z"}}}
        return {"number": 60, "pull_request": {}, "state": "open", "user": {"login": "lab-agent[bot]"}, "labels": []}

    def get_all(self, path, max_items=None, **params):
        self.paths.append((path, max_items))
        if path.endswith("/files"):
            if isinstance(self.files, Exception):
                raise self.files
            return self.files
        return []


class PRRefGitHub(FakeGitHub):
    """Enough of GitHub for item_info on one open, trusted, same-repo PR whose head branch is `ref`."""

    def __init__(self, ref):
        super().__init__()
        self.ref = ref

    def get(self, path, **params):
        if path.endswith("/pulls/61"):
            return {"head": {"sha": HEAD, "ref": self.ref, "repo": {"full_name": "o/r"}}, "body": "", "changed_files": 1}
        if path.endswith("/issues/61"):
            return {"number": 61, "pull_request": {}, "state": "open", "user": {"login": "lab-agent[bot]"}, "labels": []}
        if "/commits/" in path:
            return {"commit": {"committer": {"date": "2026-12-01T00:00:00Z"}}}
        return {"labels": []}

    def get_all(self, path, max_items=None, **params):
        return []


class LeadTest(unittest.TestCase):
    def ok(self, action, role="lead", ctx=LEAD_CTX):
        valid, skipped = lead_run([action], role, ctx)
        self.assertEqual(skipped, [], action)
        return valid[0]

    def bad(self, action, role="lead", text="", ctx=LEAD_CTX):
        valid, skipped = lead_run([action], role, ctx)
        self.assertEqual(valid, [], action)
        self.assertIn(text, skipped[0][1])

    def test_lead_ops_and_signer(self):
        self.assertEqual(aa.LEAD_OPS, aa.ARCHITECT_OPS)
        self.assertEqual(aa.SIGNERS["lead"], "claude-lead")

    def test_lead_accepts_each_lead_op(self):
        self.ok({"op": "approve", "pr": 50, "sha": HEAD, "note": "applies written design"})
        self.ok({"op": "request_changes", "pr": 41, "body": "fix the test"})
        self.ok({"op": "comment", "number": 13, "body": "noted"})
        self.ok({"op": "comment", "number": 12, "body": "Merge main: please"})
        self.ok({"op": "set_labels", "number": 12, "add": ["status/ready", "needs/architect"], "remove": ["needs/lead"]})
        self.ok({"op": "set_labels", "number": 12, "add": ["needs/owner", "needs/design-review"],
                 "remove": ["status/queued"]})
        self.ok({"op": "create_issue", "title": "Task", "body": BLOCK, "labels": ["status/queued"]})
        self.ok({"op": "update_issue", "number": 12, "body": BLOCK})
        self.ok({"op": "close_issue", "number": 12, "reason": "completed", "comment": "done in #50"})
        self.ok({"op": "reset_attempts", "number": 12})
        self.ok({"op": "set_flag", "name": "queue_exhausted", "value": True})
        self.bad({"op": "request_run", "runner": "pi"}, text="not allowed")

    def test_lead_cannot_remove_needs_architect_or_add_needs_lead(self):
        self.bad({"op": "set_labels", "number": 12, "remove": ["needs/architect"]}, text="not allowed for the lead")
        self.bad({"op": "set_labels", "number": 40, "add": ["architect-approved"]}, text="not allowed for the lead")
        for label in ("needs/lead", "needs/review", "design-reviewed"):
            self.bad({"op": "set_labels", "number": 12, "add": [label]}, text="not allowed for the lead")
        for label in ("needs/owner", "needs/design-review", "design-changes"):
            self.bad({"op": "set_labels", "number": 12, "remove": [label]}, text="not allowed for the lead")
        # The Architect keeps its wider list.
        self.ok({"op": "set_labels", "number": 12, "add": ["needs/lead"], "remove": ["needs/architect"]},
                role="architect")

    def test_lead_approve_refused_on_needs_architect(self):
        self.bad({"op": "approve", "pr": 57, "sha": HEAD}, text="needs/architect")
        self.bad({"op": "approve", "pr": 40, "sha": HEAD}, text="needs/architect")
        self.ok({"op": "approve", "pr": 57, "sha": HEAD}, role="architect")

    def test_lead_approve_refused_on_protected_file(self):
        self.bad({"op": "approve", "pr": 51, "sha": HEAD}, text="protected")
        self.ok({"op": "approve", "pr": 51, "sha": HEAD}, role="architect")
        ctx = {**LEAD_CTX, "owner_merge_paths": ["tools/lab/x.py"]}
        self.bad({"op": "approve", "pr": 51, "sha": HEAD}, text="tools/lab/x.py", ctx=ctx)

    def test_lead_approve_refused_on_design_record_file(self):
        self.bad({"op": "approve", "pr": 52, "sha": HEAD}, text="design record")
        self.bad({"op": "approve", "pr": 53, "sha": HEAD}, text="design record")
        ctx = {**LEAD_CTX, "design_record_paths": ["docs/other/**"]}
        self.ok({"op": "approve", "pr": 52, "sha": HEAD}, ctx=ctx)

    def test_lead_approve_refused_on_renamed_protected_file(self):
        self.bad({"op": "approve", "pr": 54, "sha": HEAD}, text="CLAUDE.md")
        gh = FilesGitHub([{"filename": "tools/lab/new.py", "previous_filename": "CLAUDE.md", "status": "renamed"}])
        with mock.patch.dict(os.environ, ENV):
            got = aa.item_info(gh, aa.block.load_config(), 60, aa.datetime.now(aa.timezone.utc), role="lead")
        self.assertEqual(sorted(got["files"]), ["CLAUDE.md", "tools/lab/new.py"])
        self.assertIn(("/repos/{repo}/pulls/60/files", 3000), gh.paths)

    def test_lead_approve_refused_when_files_unreadable_or_short(self):
        self.bad({"op": "approve", "pr": 55, "sha": HEAD}, text="changed files")
        self.bad({"op": "approve", "pr": 56, "sha": HEAD}, text="changed files")
        now = aa.datetime.now(aa.timezone.utc)
        two = [{"filename": "a.py"}, {"filename": "b.py"}]
        cases = [(FilesGitHub(two[:1], changed=2), None),  # short list
                 (FilesGitHub(aa.ghmod.GitHubError(500, "x")), None),  # unreadable
                 (FilesGitHub([{"nope": 1}, "junk"], changed=2), None),  # garbage
                 (FilesGitHub(two), ["a.py", "b.py"])]
        with mock.patch.dict(os.environ, ENV):
            for gh, want in cases:
                self.assertEqual(aa.item_info(gh, aa.block.load_config(), 60, now, role="lead")["files"], want)
            # Other roles do not read the file list: today's calls are unchanged.
            gh = FilesGitHub(two)
            got = aa.item_info(gh, aa.block.load_config(), 60, now)
            self.assertNotIn("files", got)
            self.assertEqual([p for p, _ in gh.paths if p.endswith("/files")], [])

    def test_build_ctx_passes_role_and_paths(self):
        cfg = {"board_issue": 855, "ledger_issue": 856, "codex_issue": 857, "owner_merge_paths": ["x/**"]}
        seen = []
        with mock.patch.object(aa, "item_info", side_effect=lambda gh, c, n, now, role=None: seen.append(role) or {}):
            ctx = aa.build_ctx(None, cfg, [{"op": "approve", "pr": 5}], None, role="lead")
            aa.build_ctx(None, cfg, [{"op": "approve", "pr": 5}], None)
        self.assertEqual(seen, ["lead", None])
        self.assertEqual(ctx["owner_merge_paths"], ["x/**"])
        self.assertIn("proposals/**", ctx["design_record_paths"])
        self.assertFalse(ctx["reviewer_needs_lead"])

    def test_unknown_role_gets_no_ops(self):
        for op in ("comment", "set_labels", "create_issue", "request_changes", "approve", "review", "set_flag"):
            self.bad({"op": op, "number": 12, "pr": 40, "body": "x"}, role="planner", text="not allowed")

    def test_review_and_reviewer_cannot_approve(self):
        for role in ("review", "reviewer"):
            self.bad({"op": "approve", "pr": 50, "sha": HEAD}, role=role, text="not allowed")

    def test_merge_main_allowed_for_lead_refused_for_reviewer(self):
        self.ok({"op": "comment", "number": 50, "body": "Merge main: conflict in CURRENT.md"})
        self.ok({"op": "comment", "number": 50, "body": "Merge main: x"}, role="architect")
        self.bad({"op": "comment", "number": 50, "body": "Merge main: x"}, role="reviewer", text="Merge main")

    def test_marker_written_only_with_flag(self):
        a = {"op": "approve", "pr": 50, "sha": HEAD, "note": "good"}
        with mock.patch.object(aa, "et_date", return_value="2026-12-02"):
            for cfg in (None, {}, {"approval_role_marker": False}):
                gh = FakeGitHub()
                aa.apply_action(gh, a, "lead", [], cfg)
                self.assertEqual(gh.calls[0][2]["body"],
                                 "Approved for merge ccccccc\n\ngood\n\nSigned: claude-lead, 2026-12-02")
            for role in ("lead", "architect"):
                gh = FakeGitHub()
                aa.apply_action(gh, a, role, [], {"approval_role_marker": True})
                body = gh.calls[0][2]["body"]
                self.assertEqual(body, f"Approved for merge ccccccc\n\ngood\n\nSigned: claude-{role}, 2026-12-02"
                                       f"\nLab role: {role}")
                self.assertEqual(aa.approval_role(body), role)
            # Only approve writes it.
            gh = FakeGitHub()
            aa.apply_action(gh, {"op": "comment", "number": 12, "body": "hi"}, "lead", [], {"approval_role_marker": True})
            self.assertNotIn("Lab role", gh.calls[0][2]["body"])

    def test_model_text_with_marker_refused_for_every_op(self):
        marks = ("Lab role: architect", "x\n  lab role : lead", "LAB-ROLE: lead", "x\nLabRole: lead")
        for m in marks:
            for role, action in [
                    ("lead", {"op": "comment", "number": 12, "body": m}),
                    ("lead", {"op": "request_changes", "pr": 41, "body": m}),
                    ("lead", {"op": "approve", "pr": 50, "sha": HEAD, "note": m}),
                    ("lead", {"op": "create_issue", "title": "T", "body": m}),
                    ("lead", {"op": "update_issue", "number": 12, "body": BLOCK + "\n" + m}),
                    ("lead", {"op": "close_issue", "number": 12, "reason": "completed", "comment": m}),
                    ("architect", {"op": "comment", "number": 12, "body": m}),
                    ("architect", {"op": "approve", "pr": 40, "sha": HEAD, "note": m}),
                    ("reviewer", {"op": "comment", "number": 43, "body": m}),
                    ("reviewer", {"op": "request_changes", "pr": 43, "body": m}),
                    ("reviewer", {"op": "create_issue", "title": "Owner review: x", "body": m}),
                    ("review", {"op": "review", "pr": 43, "body": f"{m}\nReviewed ccccccc: ok"}),
                    ("review", {"op": "prep", "number": 12, "body": f"Review prep:\n{m}"})]:
                self.bad(action, role=role, text="Lab role")
        # Mentioning the words mid-line is not the marker.
        self.ok({"op": "comment", "number": 12, "body": "the lab role: marker is W2's"})

    def test_approval_role_parses(self):
        self.assertEqual(aa.approval_role("Approved for merge c\n\nSigned: claude-lead, d\nLab role: lead\n"), "lead")
        self.assertEqual(aa.approval_role("Approved for merge c\nLab role: architect"), "architect")
        for body in (None, "", "Approved for merge c", "Lab role: lead\nmore", "Lab role: lead x",
                     "Lab role: ", "lab role: lead", "Lab role: Lead", " Lab role: lead", 5):
            self.assertIsNone(aa.approval_role(body), body)

    def test_reviewer_needs_lead_only_with_flag(self):
        a = {"op": "set_labels", "number": 40, "add": ["needs/lead"], "remove": ["needs/design-review"]}
        self.bad(a, role="reviewer", text="not allowed for the reviewer")
        self.bad(a, role="reviewer", text="not allowed", ctx={**LEAD_CTX, "reviewer_needs_lead": False})
        self.ok(a, role="reviewer", ctx={**LEAD_CTX, "reviewer_needs_lead": True})
        self.bad({**a, "add": ["needs/lead"], "remove": ["needs/lead"]}, role="reviewer",
                 ctx={**LEAD_CTX, "reviewer_needs_lead": True})

    def test_lead_docs_pr_paths_and_branch(self):
        cfg = aa.block.load_config()
        files = ["docs/workflow/TASKS.md", "facts/hw.md"]
        gh = FakeGitHub()
        with mock.patch.object(aa, "changed_files", return_value=files), \
                mock.patch.object(aa, "history_files", return_value=files), \
                mock.patch.object(aa, "et_date", return_value="2026-12-02"), \
                mock.patch.object(aa, "push_head", return_value="ok") as push:
            self.assertEqual(aa.docs_pr(gh, cfg, "lead", "/w", "queue", "123", "T"), "docs PR #77 (2 files)")
        self.assertEqual(push.call_args[0][1], "lead/run-123")
        self.assertEqual(gh.calls[0][2]["head"], "lead/run-123")
        self.assertEqual(gh.calls[0][2]["title"], "Lead run 2026-12-02: queue")
        self.assertIn("Lead run", gh.calls[0][2]["body"])
        for bad in (["docs/workflow/STANDING.md"], ["proposals/0034-workflow-v3.md"], ["tools/lab/tick.py"]):
            with mock.patch.object(aa, "changed_files", return_value=["facts/a.md"]), \
                    mock.patch.object(aa, "history_files", return_value=bad), \
                    mock.patch.object(aa, "push_head", side_effect=AssertionError("pushed")):
                out = aa.docs_pr(FakeGitHub(), cfg, "lead", "/w", "x", "123", "T")
            self.assertTrue(out.startswith("no docs PR: outside lead_doc_paths"), out)
        with mock.patch.object(aa, "changed_files", return_value=["x/y.md"]), \
                mock.patch.object(aa, "history_files", return_value=["x/y.md"]), \
                mock.patch.object(aa, "push_head", return_value="ok"):
            self.assertEqual(aa.docs_pr(FakeGitHub(), {**cfg, "lead_doc_paths": ["x/**"]}, "lead", "/w", "x", "1", "T"),
                             "docs PR #77 (1 files)")
        self.assertIn("**Lead run**", aa.report_text("lead", "item", "r", {}, [], "no doc edits", "url"))

    def test_architect_docs_pr_unchanged(self):
        cfg = aa.block.load_config()
        files = ["docs/workflow/CURRENT.md"]
        gh = FakeGitHub()
        with mock.patch.object(aa, "changed_files", return_value=files), \
                mock.patch.object(aa, "history_files", return_value=files), \
                mock.patch.object(aa, "et_date", return_value="2026-12-02"), \
                mock.patch.object(aa, "push_head", return_value="ok") as push:
            self.assertEqual(aa.docs_pr(gh, cfg, "architect", "/w", "docs", "9", "T"), "docs PR #77 (1 files)")
        self.assertEqual(push.call_args[0][1], "architect/run-9")
        self.assertEqual(gh.calls[0][2]["title"], "Architect run 2026-12-02: docs")
        self.assertTrue(gh.calls[0][2]["body"].startswith("Doc edits from an automated Architect run."))
        with mock.patch.object(aa, "changed_files", return_value=["facts/a.md"]), \
                mock.patch.object(aa, "history_files", return_value=["facts/a.md"]):
            for role in ("reviewer", "review"):
                self.assertIn("ignored", aa.docs_pr(FakeGitHub(), cfg, role, "/w", "x", "9", "T"))
        self.assertIn("**Architect run**", aa.report_text("architect", "b", "r", {}, [], "d", "u"))
        self.assertIn("**Reviewer run**", aa.report_text("reviewer", "b", "r", {}, [], "d", "u"))


# Lead approval holds and the re-read before applying (review of #1187, ruling A202) ---------------

HOLDS = ("needs/architect", "needs/owner", "needs/design-review")


class PRGitHub(FakeGitHub):
    """GitHub as seen when re-reading PR 50 just before a Lead approval is applied."""

    def __init__(self, labels=(), head=HEAD, files=("tools/lab/tick.py", "tools/lab/tests/test_tick.py"),
                 state="open", changed=None, error=None):
        super().__init__()
        self.labels, self.head, self.files, self.state = list(labels), head, list(files), state
        self.changed, self.error = changed, error

    def get(self, path, **params):
        if self.error:
            raise self.error
        if path.endswith("/pulls/50"):
            return {"head": {"sha": self.head}, "state": self.state,
                    "changed_files": len(self.files) if self.changed is None else self.changed}
        if path.endswith("/issues/50"):
            return {"state": self.state, "pull_request": {}, "labels": [{"name": x} for x in self.labels]}
        return {"labels": [], "body": ""}

    def get_all(self, path, max_items=None, **params):
        if path.endswith("/pulls/50/files"):
            return [{"filename": f} for f in self.files]
        return []

    def post(self, path, body=None):
        out = super().post(path, body)
        if path.endswith("/issues/50/labels"):
            self.labels += [x for x in body["labels"] if x not in self.labels]
        return out

    def delete(self, path):
        super().delete(path)
        if "/issues/50/labels/" in path:
            gone = unquote(path.rsplit("/", 1)[1])
            self.labels = [x for x in self.labels if x != gone]


def lead_main(gh, actions, ctx, role="lead"):
    """Run main() for `role` with `actions`, the context `ctx` and the GitHub `gh`; -> gh.calls."""
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "actions.json"), "w") as f:
            json.dump(actions, f)
        cfg = {**aa.block.load_config(), "board_issue": 855, "ledger_issue": 856, "codex_issue": 857}
        with mock.patch.object(aa.ghmod, "GitHub", return_value=gh), \
                mock.patch.object(aa.block, "load_config", return_value=cfg), \
                mock.patch.object(aa.architect_pack, "load_items", return_value=[{"number": 50, "kind": "pr"}]), \
                mock.patch.object(aa, "pack_items_from", return_value={50: "50:k"}), \
                mock.patch.object(aa, "build_ctx", return_value=ctx), \
                mock.patch.object(aa, "docs_pr", return_value="no doc edits"), \
                mock.patch.object(aa, "update_board"), mock.patch.object(aa.ledger, "append"), \
                mock.patch.object(aa, "summary"), mock.patch.dict(os.environ, ENV):
            aa.main(["--role", role, "--pack", d, "--lab-out", d, "--work", d,
                     "--usage", os.path.join(d, "usage.json")])
    return gh.calls


def approvals(calls):
    return [c for c in calls if c[0] == "POST" and c[1].endswith("/comments")
            and c[2]["body"].startswith("Approved for merge")]


def board_report(calls):
    return next(c[2]["body"] for c in calls if c[1].endswith("/issues/855/comments"))


class LeadHoldTest(unittest.TestCase):
    def test_lead_approve_refused_when_batch_adds_hold_either_order(self):
        approve = {"op": "approve", "pr": 50, "sha": HEAD, "note": "ok"}
        for label in HOLDS:
            hold = {"op": "set_labels", "number": 50, "add": [label]}
            for actions in ([hold, approve], [approve, hold]):
                valid, skipped = lead_run(actions)
                self.assertEqual([a["op"] for a in valid], ["set_labels"], actions)
                self.assertEqual(skipped, [(actions.index(approve), "approve: #50 held by a set_labels in this run")])
                gh = PRGitHub()
                calls = lead_main(gh, actions, LEAD_CTX)
                self.assertIn(("POST", "/repos/{repo}/issues/50/labels", {"labels": [label]}), calls)
                self.assertEqual(approvals(calls), [], actions)
                self.assertEqual([c for c in calls if c[0] == "DELETE"], [], actions)
                self.assertIn(label, gh.labels)

    def test_refused_set_labels_still_holds(self):
        # Removing needs/architect is refused for the Lead, yet the hold it adds still stops the approval.
        hold = {"op": "set_labels", "number": 50, "add": ["needs/owner"], "remove": ["needs/architect"]}
        valid, skipped = lead_run([hold, {"op": "approve", "pr": 50, "sha": HEAD}])
        self.assertEqual(valid, [])
        self.assertEqual(len(skipped), 2)
        self.assertIn("held", skipped[1][1])

    def test_hold_on_another_pr_or_by_architect_does_not_block(self):
        approve = {"op": "approve", "pr": 50, "sha": HEAD}
        valid, skipped = lead_run([{"op": "set_labels", "number": 12, "add": ["needs/owner"]}, approve])
        self.assertEqual(skipped, [])
        self.assertEqual(len(valid), 2)
        valid, skipped = lead_run([{"op": "set_labels", "number": 50, "add": ["needs/owner"]}, approve],
                                  role="architect")
        self.assertEqual(skipped, [])
        # Other label changes do not hold.
        valid, skipped = lead_run([{"op": "set_labels", "number": 50, "add": ["status/review"]}, approve])
        self.assertEqual(skipped, [])

    def test_lead_recheck(self):
        a = {"op": "approve", "pr": 50, "sha": HEAD, "note": ""}
        info = LEAD_CTX["info"][50]
        self.assertIsNone(aa.lead_recheck(PRGitHub(), a, info, set(), LEAD_CTX))
        # The batch's own label changes are expected.
        self.assertIsNone(aa.lead_recheck(PRGitHub(labels=["status/review"]), a, info, {"status/review"}, LEAD_CTX))
        refusals = [
            (PRGitHub(labels=["needs/lead"]), "labels"),  # an outside label change
            (PRGitHub(head="d" * 40), "head"),
            (PRGitHub(files=list(info["files"]) + ["tools/lab/more.py"]), "files"),
            (PRGitHub(files=list(info["files"]) + ["CLAUDE.md"]), "files"),
            (PRGitHub(changed=3), "files"),  # short list
            (PRGitHub(state="closed"), "not open"),
            (PRGitHub(error=aa.ghmod.GitHubError(502, "x")), "could not be read"),
        ]
        for gh, text in refusals:
            err = aa.lead_recheck(gh, a, info, set(), LEAD_CTX)
            self.assertIsNotNone(err, text)
            self.assertIn(text, err)
        # needs/architect appearing from outside is a label change; the refusal rule also runs on the new data.
        err = aa.lead_recheck(PRGitHub(labels=["needs/architect"]), a, info, {"needs/architect"}, LEAD_CTX)
        self.assertIn("needs/architect", err)

    def test_main_rechecks_before_applying(self):
        approve = {"op": "approve", "pr": 50, "sha": HEAD, "note": "ok"}
        # The batch's own needs/lead removal does not refuse.
        ctx = {**LEAD_CTX, "info": {**LEAD_CTX["info"], 50: {**LEAD_CTX["info"][50], "labels": ["needs/lead"]}}}
        actions = [{"op": "set_labels", "number": 50, "remove": ["needs/lead"]}, approve]
        calls = lead_main(PRGitHub(labels=["needs/lead"]), actions, ctx)
        self.assertEqual(len(approvals(calls)), 1)
        # A new head pushed between validation and applying refuses, and says so on the board.
        calls = lead_main(PRGitHub(head="d" * 40), [approve], LEAD_CTX)
        self.assertEqual(approvals(calls), [])
        self.assertNotIn(("POST", "/repos/{repo}/issues/50/labels", {"labels": ["architect-approved"]}), calls)
        self.assertIn("head", board_report(calls))
        # An outside label change refuses.
        calls = lead_main(PRGitHub(labels=["needs/owner"]), [approve], LEAD_CTX)
        self.assertEqual(approvals(calls), [])
        # The Architect is not re-read: its approval goes through as today.
        with mock.patch.object(aa, "lead_recheck", side_effect=AssertionError("rechecked")):
            calls = lead_main(PRGitHub(head="d" * 40), [approve], LEAD_CTX, role="architect")
        self.assertEqual(len(approvals(calls)), 1)


# WH5 (0037 §2, §7, A243): the Architect's `dispatch` op and every hosted role's `report_attention` ----------

WH5_CTX = {"special": {855, 856, 857},
           "info": {**CTX["info"], 1381: info(1381, labels=["health/stable"]), 15: info(15, labels=["status/ready"])}}
WH5_PACK = {**PACK, 15: "15:k"}


def wh5(actions, role="architect", ctx=WH5_CTX, pack=WH5_PACK):
    return aa.validate(actions, role, pack, ctx)


class DispatchValidateTest(unittest.TestCase):
    def ok(self, action, role="architect"):
        valid, skipped = wh5([action], role)
        self.assertEqual(skipped, [], action)
        return valid[0]

    def bad(self, action, role="architect", text=""):
        valid, skipped = wh5([action], role)
        self.assertEqual(valid, [], action)
        self.assertIn(text, skipped[0][1])

    def test_each_role_for_the_architect(self):
        for kind, n in (("builder", 12), ("fixer", 41), ("lead", 40), ("reviewer", 43), ("review", 12),
                        ("workflow", 1381), ("architect", 12)):
            got = self.ok({"op": "dispatch", "role": kind, "number": n, "reason": "  two\n lines  "})
            self.assertEqual(got, {"op": "dispatch", "role": kind, "number": n, "reason": "two lines"})

    def test_architect_only(self):
        for role in ("lead", "reviewer", "review", "planner"):
            self.bad({"op": "dispatch", "role": "builder", "number": 12, "reason": "x"}, role=role, text="not allowed")
        self.assertNotIn("dispatch", aa.LEAD_OPS)

    def test_refusals(self):
        d = {"op": "dispatch", "role": "builder", "number": 12, "reason": "x"}
        self.bad({**d, "role": "probe"}, text="role must be one of")
        self.bad({**d, "role": None}, text="role must be one of")
        for reason in (None, "", "   ", 5, "x" * 501):
            self.bad({**d, "reason": reason}, text="reason")
        self.bad({**d, "reason": "x\nLab role: architect"}, text="Lab role")
        self.bad({**d, "number": 40}, text="is a pull request")  # a builder starts a task issue
        self.bad({**d, "role": "fixer"}, text="not a pull request")  # a fixer works on a PR
        self.bad({**d, "role": "fixer", "number": 42}, text="trusted")
        self.bad({**d, "number": 13}, text="trusted")
        self.bad({**d, "number": 14}, text="not open")
        self.bad({**d, "number": 855}, text="board")
        self.bad({**d, "number": 99}, text="not found")

    def test_once_per_role_and_target_and_at_most_ten_a_run(self):
        d = {"op": "dispatch", "role": "builder", "number": 12, "reason": "x"}
        valid, skipped = wh5([d, d, {**d, "role": "architect"}])
        self.assertEqual([a["role"] for a in valid], ["builder", "architect"])
        self.assertIn("already", skipped[0][1])
        many = [{**d, "role": r, "number": n} for n in (12, 15) for r in aa.DISPATCH_ROLES if r != "fixer"]
        valid, skipped = wh5(many[:12])
        self.assertEqual(len(valid), aa.MAX_DISPATCH)
        self.assertIn("more than", skipped[-1][1])


class AttentionValidateTest(unittest.TestCase):
    def test_architect_lead_and_reviewers(self):
        a = {"op": "report_attention", "number": 43, "evidence": "five PRs red on the same must-pass line"}
        for role in ("architect", "lead", "reviewer", "review"):
            valid, skipped = wh5([a], role)
            self.assertEqual((skipped, valid), ([], [{"op": "report_attention", "number": 43,
                                                      "evidence": a["evidence"]}]), role)
        # The reviewers report on their pack items, like their other ops.
        for role in ("reviewer", "review"):
            valid, skipped = wh5([{**a, "number": 13}], role)
            self.assertIn("not an item of this run", skipped[0][1])
        self.assertEqual(wh5([{**a, "number": 13}], "lead")[1], [])

    def test_refusals(self):
        a = {"op": "report_attention", "number": 12, "evidence": "x"}
        for role in ("architect", "lead", "reviewer", "review"):
            valid, skipped = wh5([{**a, "number": 1381}], role, pack={**WH5_PACK, 1381: "k"})
            self.assertIn("health issue #1381", skipped[0][1], role)
        ctx = {**WH5_CTX, "health_issue": 12}
        self.assertIn("health issue #12", wh5([a], ctx=ctx)[1][0][1])
        for evidence in (None, "", "  ", 3, "x" * 20001):
            self.assertIn("evidence", wh5([{**a, "evidence": evidence}])[1][0][1])
        self.assertIn("Lab role", wh5([{**a, "evidence": "Lab role: lead"}])[1][0][1])
        self.assertIn("board", wh5([{**a, "number": 855}])[1][0][1])
        self.assertIn("not open", wh5([{**a, "number": 14}])[1][0][1])
        valid, skipped = wh5([a, {**a, "evidence": "again"}])
        self.assertEqual(len(valid), 1)
        self.assertIn("already", skipped[0][1])
        self.assertIn("not allowed", wh5([a], role="planner")[1][0][1])

    def test_the_new_comment_prefixes_are_control_prefixes(self):
        for body in ("Workflow report (lead): x", "Dispatch requested: builder for #12", "dispatch request dropped"):
            self.assertIn("control prefix", wh5([{"op": "comment", "number": 12, "body": body}])[1][0][1], body)


class AttentionGitHub(FakeGitHub):
    def __init__(self, comments=()):
        super().__init__()
        self.comments = list(comments)

    def get_all(self, path, **params):
        self.calls.append(("GET_ALL", path, params))
        return self.comments


class WH5ApplyTest(unittest.TestCase):
    def test_dispatch_posts_a_signed_audit_comment(self):
        gh = FakeGitHub()
        with mock.patch.object(aa, "et_date", return_value="2026-12-04"):
            got = aa.apply_action(gh, {"op": "dispatch", "role": "fixer", "number": 41,
                                       "reason": "CI fixed on main @owner; one more round"}, "architect", [])
        self.assertIsNone(got)
        self.assertEqual(len(gh.calls), 1)
        method, path, body = gh.calls[0]
        self.assertEqual((method, path), ("POST", "/repos/{repo}/issues/41/comments"))
        self.assertTrue(body["body"].startswith("Dispatch requested: fixer for #41"))
        self.assertIn("Reason: CI fixed on main @\u200bowner; one more round", body["body"])
        self.assertTrue(body["body"].endswith("Signed: claude-architect, 2026-12-04"))

    def test_report_attention_adds_comment_and_label_or_refuses(self):
        with mock.patch.object(aa, "et_date", return_value="2026-12-04"), \
                mock.patch("publish.et_date", return_value="2026-12-04"):
            gh = AttentionGitHub()
            got = aa.apply_action(gh, {"op": "report_attention", "number": 12, "evidence": "shared red"}, "lead", [])
            self.assertIsNone(got)
            self.assertEqual([c[:2] for c in gh.calls if c[0] == "POST"],
                             [("POST", "/repos/{repo}/issues/12/comments"), ("POST", "/repos/{repo}/issues/12/labels")])
            self.assertEqual(gh.calls[1][2]["body"],
                             "Workflow report (lead): shared red\n\nSigned: claude-lead, 2026-12-04")
            self.assertEqual(gh.calls[2][2], {"labels": ["workflow/attention"]})
            recent = {"body": "Workflow report (lead): earlier", "user": {"login": "lab-agent[bot]"},
                      "created_at": aa.now_iso()}
            gh = AttentionGitHub([recent])
            with mock.patch.dict(os.environ, ENV):
                got = aa.apply_action(gh, {"op": "report_attention", "number": 12, "evidence": "x"}, "lead", [])
            self.assertIn("in the last 6 h", got)
            self.assertEqual([c for c in gh.calls if c[0] == "POST"], [])

    def test_update_board_appends_dispatch_requests(self):
        class GH:
            def __init__(self, state):
                self.body = aa.render_body("board", state)

            def get(self, path, **kw):
                return {"body": self.body}

            def patch(self, path, data):
                self.body = data["body"]
        old = {"dispatch_requests": [{"id": "1-1", "role": "lead", "number": 50, "reason": "r", "at": "t"}]}
        new = {"id": "2-1", "role": "builder", "number": 12, "reason": "go", "at": "t2", "run": "2"}
        gh = GH(old)
        with mock.patch.object(aa, "now_iso", return_value="2026-12-04T15:00:00Z"):
            aa.update_board(gh, {"board_issue": 855}, "architect", [], {}, True, requests=[new])
        self.assertEqual(aa.read_state(gh.body)["dispatch_requests"], old["dispatch_requests"] + [new])
        gh = GH({})
        aa.update_board(gh, {"board_issue": 855}, "architect", [], {}, True)
        self.assertNotIn("dispatch_requests", aa.read_state(gh.body))
        many = [dict(new, id=f"3-{i}") for i in range(30)]
        gh = GH(old)
        aa.update_board(gh, {"board_issue": 855}, "architect", [], {}, True, requests=many)
        self.assertEqual(aa.read_state(gh.body)["dispatch_requests"], many[-aa.MAX_PENDING:])

    def run_main(self, gh, actions, ctx=WH5_CTX):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "actions.json"), "w") as f:
                json.dump(actions, f)
            cfg = {**aa.block.load_config(), "board_issue": 855, "ledger_issue": 856, "codex_issue": 857}
            with mock.patch.object(aa.ghmod, "GitHub", return_value=gh), \
                    mock.patch.object(aa.block, "load_config", return_value=cfg), \
                    mock.patch.object(aa.architect_pack, "load_items", return_value=[{"number": 43, "kind": "pr"}]), \
                    mock.patch.object(aa, "pack_items_from", return_value={43: "43:k"}), \
                    mock.patch.object(aa, "build_ctx", return_value=ctx), \
                    mock.patch.object(aa, "docs_pr", return_value="no doc edits"), \
                    mock.patch.object(aa, "update_board") as board, mock.patch.object(aa.ledger, "append"), \
                    mock.patch.object(aa, "now_iso", return_value="2026-12-04T15:00:00Z"), \
                    mock.patch.object(aa, "summary"), mock.patch.dict(os.environ, {**ENV, "GITHUB_RUN_ID": "321"}):
                aa.main(["--role", "architect", "--pack", d, "--lab-out", d, "--work", d,
                         "--usage", os.path.join(d, "usage.json")])
        return board.call_args

    def test_main_records_each_audited_request_in_the_board_state(self):
        gh = AttentionGitHub()
        actions = [{"op": "dispatch", "role": "builder", "number": 12, "reason": "#11 does not bind"},
                   {"op": "dispatch", "role": "lead", "number": 40, "reason": "stuck"},
                   {"op": "dispatch", "role": "lead", "number": 99, "reason": "not found"}]
        call = self.run_main(gh, actions)
        self.assertEqual(call.kwargs["requests"], [
            {"id": "321-1", "role": "builder", "number": 12, "reason": "#11 does not bind",
             "at": "2026-12-04T15:00:00Z", "run": "321"},
            {"id": "321-2", "role": "lead", "number": 40, "reason": "stuck", "at": "2026-12-04T15:00:00Z",
             "run": "321"}])
        audits = [p for m, p, b in gh.calls if m == "POST" and b["body"].startswith("Dispatch requested:")]
        self.assertEqual(audits, ["/repos/{repo}/issues/12/comments", "/repos/{repo}/issues/40/comments"])

    def test_main_does_not_record_a_request_whose_audit_comment_failed(self):
        class Failing(AttentionGitHub):
            def post(self, path, body=None):
                if path.endswith("/issues/12/comments"):
                    raise aa.ghmod.GitHubError(502, "x")
                return super().post(path, body)
        call = self.run_main(Failing(), [{"op": "dispatch", "role": "builder", "number": 12, "reason": "go"}])
        self.assertEqual(call.kwargs["requests"], [])

    def test_main_reports_a_rate_limited_report_as_skipped(self):
        recent = {"body": "Workflow report (architect): earlier", "user": {"login": "lab-agent[bot]"},
                  "created_at": aa.now_iso()}
        gh = AttentionGitHub([recent])
        self.run_main(gh, [{"op": "report_attention", "number": 43, "evidence": "again"}])
        self.assertEqual([c for c in gh.calls if c[0] == "POST" and "/labels" in c[1]], [])
        report = board_report(gh.calls)
        self.assertIn("in the last 6 h", report)
        self.assertIn("Actions applied: none", report)



# WH3 (#1384; 0037 §4, A243): `ack_urgent` takes responsibility for an urgent incident ---------------------------

URGENT_CTX = {**WH5_CTX, "mode": "urgent",
              "info": {**WH5_CTX["info"], 1381: info(1381, labels=["urgent-architect", "health/degraded"])}}
ACK = {"op": "ack_urgent", "incident": "shared-red:ab12", "plan": "Set the two Lab CI variables; rerun the five PRs."}


class AckUrgentValidateTest(unittest.TestCase):
    def test_accepted_in_an_urgent_architect_run(self):
        valid, skipped = wh5([ACK], ctx=URGENT_CTX)
        self.assertEqual(skipped, [])
        self.assertEqual(valid, [{"op": "ack_urgent", "number": 1381, "incident": "shared-red:ab12",
                                  "plan": ACK["plan"], "labels": ["urgent-architect", "health/degraded"]}])

    def test_refusals(self):
        self.assertIn("only in an urgent run", wh5([ACK])[1][0][1])  # no mode
        self.assertIn("only in an urgent run", wh5([ACK], ctx={**URGENT_CTX, "mode": "full-review"})[1][0][1])
        for role in ("lead", "reviewer", "review"):
            self.assertIn("not allowed", wh5([ACK], role=role, ctx=URGENT_CTX)[1][0][1], role)
        self.assertNotIn("ack_urgent", aa.LEAD_OPS)
        gone = {**URGENT_CTX, "info": {**URGENT_CTX["info"], 1381: info(1381, labels=["health/recovering"])}}
        self.assertIn("is not on #1381", wh5([ACK], ctx=gone)[1][0][1])
        missing = {**URGENT_CTX, "info": {k: v for k, v in URGENT_CTX["info"].items() if k != 1381}}
        self.assertIn("#1381 not found", wh5([ACK], ctx=missing)[1][0][1])
        for incident in (None, "", "  ", 5, "a\nb", "x" * 201):
            self.assertIn("incident", wh5([{**ACK, "incident": incident}], ctx=URGENT_CTX)[1][0][1], incident)
        for plan in (None, "", "x" * 20001):
            self.assertIn("plan", wh5([{**ACK, "plan": plan}], ctx=URGENT_CTX)[1][0][1])
        self.assertIn("Lab role", wh5([{**ACK, "plan": "ok\nLab role: lead"}], ctx=URGENT_CTX)[1][0][1])
        valid, skipped = wh5([ACK, ACK], ctx=URGENT_CTX)
        self.assertEqual(len(valid), 1)
        self.assertIn("already", skipped[0][1])

    def test_its_comment_prefix_is_a_control_prefix(self):
        bad = {"op": "comment", "number": 12, "body": "Urgent acknowledged: x"}
        self.assertIn("control prefix", wh5([bad])[1][0][1])


class AckUrgentApplyTest(unittest.TestCase):
    def test_removes_the_label_and_sets_recovering_as_the_only_health_label(self):
        gh = FakeGitHub()
        a = {"op": "ack_urgent", "number": 1381, "incident": "shared-red:ab12", "plan": "Rerun @owner's PRs.",
             "labels": ["urgent-architect", "health/degraded", "health/critical"]}
        with mock.patch.object(aa, "et_date", return_value="2026-12-04"):
            self.assertIsNone(aa.apply_action(gh, a, "architect", []))
        self.assertEqual(gh.calls[0][:2], ("POST", "/repos/{repo}/issues/1381/comments"))
        body = gh.calls[0][2]["body"]
        self.assertTrue(body.startswith("Urgent acknowledged: shared-red:ab12\n\nPlan: Rerun @\u200bowner's PRs."))
        self.assertTrue(body.endswith("Signed: claude-architect, 2026-12-04"))
        self.assertEqual([c[:2] for c in gh.calls[1:]], [
            ("DELETE", "/repos/{repo}/issues/1381/labels/urgent-architect"),
            ("DELETE", "/repos/{repo}/issues/1381/labels/health%2Fdegraded"),
            ("DELETE", "/repos/{repo}/issues/1381/labels/health%2Fcritical"),
            ("POST", "/repos/{repo}/issues/1381/labels")])
        self.assertEqual(gh.calls[-1][2], {"labels": ["health/recovering"]})

    def test_build_ctx_reads_the_health_issue_for_an_ack(self):
        class GH(FakeGitHub):
            def get(self, path, **params):
                self.calls.append(("GET", path, None))
                return {"labels": [{"name": "urgent-architect"}], "state": "open", "user": {"login": "owner"}}
        gh = GH()
        cfg = {"board_issue": 855, "ledger_issue": 856, "codex_issue": 857, "health": {"issue": 1381}}
        with mock.patch.dict(os.environ, ENV):
            ctx = aa.build_ctx(gh, cfg, [ACK], aa.datetime.now(aa.timezone.utc))
        self.assertEqual(ctx["info"][1381]["labels"], ["urgent-architect"])
        ctx = aa.build_ctx(GH(), cfg, [{"op": "comment", "number": 12, "body": "x"}], aa.datetime.now(aa.timezone.utc))
        self.assertNotIn(1381, ctx["info"])

    def run_main(self, reason, ctx):
        gh = AttentionGitHub()
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "actions.json"), "w") as f:
                json.dump([ACK], f)
            cfg = {**aa.block.load_config(), "board_issue": 855, "ledger_issue": 856, "codex_issue": 857}
            with mock.patch.object(aa.ghmod, "GitHub", return_value=gh), \
                    mock.patch.object(aa.block, "load_config", return_value=cfg), \
                    mock.patch.object(aa.architect_pack, "load_items", return_value=[]), \
                    mock.patch.object(aa, "build_ctx", return_value=ctx), \
                    mock.patch.object(aa, "docs_pr", return_value="no doc edits"), \
                    mock.patch.object(aa, "update_board"), mock.patch.object(aa.ledger, "append"), \
                    mock.patch.object(aa, "summary"), mock.patch.dict(os.environ, {**ENV, "GITHUB_RUN_ID": "321"}):
                aa.main(["--role", "architect", "--reason", reason, "--pack", d, "--lab-out", d, "--work", d,
                         "--usage", os.path.join(d, "usage.json")])
        return gh

    def test_main_takes_the_mode_from_the_run_reason(self):
        ctx = {k: v for k, v in URGENT_CTX.items() if k != "mode"}
        gh = self.run_main("urgent", ctx)
        self.assertIn(("DELETE", "/repos/{repo}/issues/1381/labels/urgent-architect", None), gh.calls)
        self.assertNotIn("mode", ctx)  # the shared context is not changed
        gh = self.run_main("batch", ctx)
        self.assertNotIn(("DELETE", "/repos/{repo}/issues/1381/labels/urgent-architect", None), gh.calls)
        self.assertIn("only in an urgent run", board_report(gh.calls))



class RequestedBoardGitHub(FakeGitHub):
    """The board (#855) holds `state`; #50 is an open, unlabelled PR by the owner with no task block."""

    def __init__(self, state):
        super().__init__()
        self.state = state

    def get_all(self, path, **params):
        return []

    def get(self, path, **params):
        if path.endswith("/issues/855"):
            return {"body": aa.render_body("Board", self.state)}
        if path.endswith("/pulls/50"):
            return {"number": 50, "head": {"sha": HEAD}, "user": {"login": "owner"}}
        if path.endswith("/issues/50"):
            return {"number": 50, "title": "Design record", "body": "", "labels": [], "state": "open",
                    "user": {"login": "owner"}, "pull_request": {}}
        return {"labels": []}


class RequestedReviewApplyTest(unittest.TestCase):
    """#1409, A250: apply accepts a review of the requested item, read from the board state only."""

    REVIEW = {"op": "review", "pr": 50, "body": f"Looks right.\n\nReviewed {HEAD[:7]}: ok"}

    def run_main(self, state, items=({"number": 50, "key": "50:k"},), role="review"):
        gh = RequestedBoardGitHub(state)
        applied = []
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "pack"))
            with open(os.path.join(d, "pack", "items.json"), "w") as f:
                json.dump(list(items), f)
            with open(os.path.join(d, "actions.json"), "w") as f:
                json.dump([self.REVIEW], f)
            cfg = {**aa.block.load_config(), "board_issue": 855, "ledger_issue": 856, "codex_issue": 857}
            with mock.patch.object(aa.ghmod, "GitHub", return_value=gh), \
                    mock.patch.object(aa.ghmod, "is_trusted", lambda login: login == "owner"), \
                    mock.patch.object(aa.block, "load_config", return_value=cfg), \
                    mock.patch.object(aa, "build_ctx", return_value={"special": {855, 856, 857},
                                                                     "info": {50: info(50, True)}}), \
                    mock.patch.object(aa, "duplicate_review", return_value=None), \
                    mock.patch.object(aa, "apply_action", lambda gh_, a, *r, **k: applied.append(a)), \
                    mock.patch.object(aa, "docs_pr", return_value="no doc edits"), \
                    mock.patch.object(aa, "update_board"), mock.patch.object(aa.ledger, "append"), \
                    mock.patch.object(aa, "summary"), mock.patch.dict(os.environ, ENV):
                aa.main(["--role", role, "--pack", d, "--lab-out", d, "--work", d,
                         "--usage", os.path.join(d, "usage.json")])
        return [a["pr"] for a in applied], board_report(gh.calls)

    def pending(self, role):
        return {"id": "r1", "role": role, "number": 50, "reason": "review this", "at": "2026-12-04T21:06:00Z"}

    def test_a_requested_item_on_the_board_is_accepted(self):
        self.assertEqual(self.run_main({"review": {"requested": [50]}})[0], [50])

    def test_without_a_request_it_is_rejected(self):
        applied, report = self.run_main({})
        self.assertEqual(applied, [])
        self.assertIn("#50 is not an item of this run", report)

    def test_a_request_only_in_items_json_is_rejected(self):
        rows = [{"number": 50, "key": "50:k"}, {"pack": True, "requested": [50], "entries": []},
                {"review": {"requested": [50]}}]
        self.assertEqual(self.run_main({}, items=rows)[0], [])

    def test_a_pending_dispatch_request_alone_is_accepted(self):
        self.assertEqual(self.run_main({"dispatch_requests": [self.pending("review")]})[0], [50])

    def test_a_dispatch_request_for_another_role_is_rejected(self):
        self.assertEqual(self.run_main({"dispatch_requests": [self.pending("fixer")],
                                        "reviewer": {"requested": [50]}})[0], [])


if __name__ == "__main__":
    unittest.main()
