# SPDX-License-Identifier: GPL-3.0-only
import os
import subprocess
import sys
import tempfile
import unittest
from datetime import datetime, timedelta, timezone
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import publish  # noqa: E402
import safeio  # noqa: E402

BUILD = {"mode": "build", "issue": 12, "pr": None, "paths": ["engine/**", "docs/x.md"], "branch": "task/12-x",
         "title": "Do x", "model": "haiku", "attempt": 1, "tier": "light", "reason": "build"}
FIX = {**BUILD, "mode": "fix", "pr": 40, "reason": "red"}
OK = {"limit": {"hit": False}}
LIMIT = {"limit": {"hit": True, "text": "You've hit your limit"}}


class FakeGitHub:
    repo = "o/r"

    def __init__(self, gets=None):
        self.calls, self.gets = [], gets or {}

    def get(self, path, **params):
        self.calls.append(("GET", path, params))
        return self.gets.get(path, {"labels": []})

    def post(self, path, body=None):
        self.calls.append(("POST", path, body))
        return {"number": 41} if path.endswith("/pulls") else {}

    def delete(self, path):
        self.calls.append(("DELETE", path, None))

    def ops(self):
        return [(m, p) for m, p, _ in self.calls]


class DecideOutcomeTest(unittest.TestCase):
    def d(self, task, usage, n, files, handoff="", touched=()):
        return publish.decide_outcome(task, usage, n, files, handoff, touched)

    def test_outcomes(self):
        self.assertEqual(self.d(BUILD, OK, 2, ["engine/a.cpp"])["outcome"], "pr_opened")
        self.assertEqual(self.d(FIX, OK, 1, ["engine/a.cpp"])["outcome"], "fix_pushed")
        self.assertEqual(self.d(BUILD, OK, 0, [])["outcome"], "no_commit")
        self.assertEqual(self.d(FIX, OK, 0, [], "  INFRA: runner lost")["outcome"], "infra")
        self.assertEqual(self.d(FIX, OK, 0, [], "UNRELATED: flaky golden")["outcome"], "unrelated")
        self.assertEqual(self.d(BUILD, OK, 0, [], "INFRA: x")["outcome"], "no_commit")  # fixers only
        self.assertEqual(self.d(FIX, OK, 0, [], "fine")["outcome"], "no_commit")

    def test_out_of_path(self):
        d = self.d(BUILD, OK, 1, ["engine/a.cpp", "host/b.cpp", "./docs/x.md", "engine/../host/c"])
        self.assertEqual(d, {"outcome": "out_of_path", "push": False, "bad_files": ["host/b.cpp", "engine/../host/c"]})
        d = self.d({**BUILD, "paths": ["**"]}, OK, 1, [".github/workflows/a.yml", "x"])
        self.assertEqual(d["bad_files"], [".github/workflows/a.yml"])
        # 0034 Stage 0 (F6): the tree's Claude settings, hooks and MCP servers are never pushed either.
        d = self.d({**BUILD, "paths": ["**"]}, OK, 1, [".claude/settings.json", "./.claude/x.md", ".mcp.json",
                                                     "a/.mcp.json", "docs/.claude.md"])
        self.assertEqual(d["bad_files"], [".claude/settings.json", "./.claude/x.md", ".mcp.json"])
        # A file or symlink named exactly `.claude` or `.github`, and a name that does not normalise (review of f938076).
        d = self.d({**BUILD, "paths": ["**"]}, OK, 1, [".claude", ".github", "docs/a"], "", [".claude", " ", "docs/a"])
        self.assertEqual((d["outcome"], d["bad_files"]), ("out_of_path", [".claude", ".github", " "]))
        # Old commits on the branch were checked when they were pushed.
        self.assertEqual(self.d(BUILD, OK, 0, ["host/b.cpp"])["outcome"], "no_commit")

    def test_limit(self):
        self.assertEqual(self.d(BUILD, LIMIT, 0, []), {"outcome": "limited", "push": False, "bad_files": []})
        self.assertEqual(self.d(BUILD, LIMIT, 3, ["engine/a"])["push"], True)
        self.assertEqual(self.d(BUILD, LIMIT, 3, ["host/a"])["outcome"], "out_of_path")

    def test_blocked(self):
        self.assertEqual(self.d(BUILD, OK, 0, [], "\n\nBlocked: needs a ruling\nmore"),
                         {"outcome": "blocked", "push": False, "bad_files": []})
        self.assertEqual(self.d(BUILD, OK, 2, ["engine/a"], "blocked: half done")["push"], True)
        self.assertEqual(self.d(BUILD, OK, 2, ["engine/a"], "**Status:** blocked\nBlocked: x")["outcome"], "pr_opened")
        self.assertEqual(self.d(BUILD, LIMIT, 0, [], "Blocked: x")["outcome"], "limited")
        self.assertEqual(self.d(BUILD, OK, 1, ["host/a"], "Blocked: x")["outcome"], "out_of_path")
        self.assertEqual(self.d(FIX, OK, 1, ["engine/a"], "Blocked: x")["outcome"], "fix_pushed")


class TextTest(unittest.TestCase):
    def test_pr_body_text(self):
        out = publish.pr_body_text("Fixes #3 and closes #4; ping @someone; resolved")
        self.assertNotRegex(out, r"(?i)\b(fixes|closes|resolved)\b")
        self.assertNotIn("@someone", out)

    def test_sanitise_usage(self):
        u = publish.sanitise_usage({"model": 5, "num_turns": True, "tokens": {"input": "9", "output": 3},
                                    "limit": {"hit": "yes", "kind": "evil"}, "extra": "x",
                                    "tools": {"Bash": 2, "X": "y"}, "result_missing": False})
        self.assertIsNone(u["model"])
        self.assertIsNone(u["num_turns"])
        self.assertEqual(u["tokens"], {"input": 0, "output": 3, "cache_write": 0, "cache_read": 0})
        self.assertEqual(u["limit"], {"hit": False, "text": None, "resets_at": None, "kind": None})
        self.assertNotIn("extra", u)
        self.assertEqual(u["tools"], {"Bash": 2})
        self.assertFalse(u["result_missing"])
        self.assertTrue(publish.sanitise_usage(None)["result_missing"])

    def test_sanitise_usage_new_fields(self):
        last = {"type": "rate_limit_event", "rate_limit_info": {"unifiedWindows": {"seven_day": {"utilization": 0.5}}}}
        u = publish.sanitise_usage({"cache_write_tier": {"5m": 3, "1h": 4, "x": 9}, "rate_limit_last": last})
        self.assertEqual((u["cache_write_tier"], u["rate_limit_last"]), ({"5m": 3, "1h": 4}, last))
        line = publish.ledger_line({"mode": "build", "issue": 3}, u, "ok", None, None)
        self.assertEqual((line["cache_write_tier"], line["rate_limit_last"]), ({"5m": 3, "1h": 4}, last))
        for raw in ({}, {"cache_write_tier": None, "rate_limit_last": None}, None, {"cache_write_tier": "x"}):
            u = publish.sanitise_usage(raw)
            self.assertEqual((u["cache_write_tier"], u["rate_limit_last"]), (None, None))
        self.assertIsNone(publish.sanitise_usage({"rate_limit_last": {"x": "y" * 2000}})["rate_limit_last"])

    def test_run_name(self):
        self.assertEqual(publish.run_name({"mode": "fix", "issue": 3, "pr": 4, "attempt": 2, "reason": "conflict"})
                         ["reason"], "conflict")
        for bad in [None, {"mode": "evil"}, {"mode": "build"}, {"mode": "fix", "issue": 3}]:
            with self.assertRaises(ValueError):
                publish.run_name(bad)


class ExecuteTest(unittest.TestCase):
    usage = publish.sanitise_usage({"model": "haiku", "num_turns": 4, "tokens": {"input": 1}, "cost_usd": 0.1})

    def run_exec(self, task, decision, gets=None, handoff="done"):
        gh = FakeGitHub(gets)
        with mock.patch.object(publish, "push_head", return_value="ok") as push:
            outcome, pr = publish.execute(gh, task, self.usage, decision, handoff, "/w", "TOKEN", "b" * 40)
        return gh, outcome, pr, push

    def test_pr_opened(self):
        gets = {"/repos/{repo}/pulls": [], "/repos/{repo}/issues/12": {"labels": [{"name": "status/in-progress"}]}}
        gh, outcome, pr, push = self.run_exec(BUILD, {"outcome": "pr_opened", "push": True, "bad_files": []}, gets,
                                              "**Status:** done\nFixes #9")
        self.assertEqual((outcome, pr), ("pr_opened", 41))
        push.assert_called_once()
        create = next(b for m, p, b in gh.calls if p == "/repos/{repo}/pulls" and m == "POST")
        self.assertTrue(create["body"].startswith("Closes #12\n\n"))
        self.assertNotIn("Fixes #9", create["body"])
        self.assertFalse(create["draft"])
        handoff = next(b for m, p, b in gh.calls if p == "/repos/{repo}/issues/41/comments")
        self.assertTrue(handoff["body"].startswith("**Handoff** (head bbbbbbb, haiku, attempt 1)"))
        self.assertIn("Usage: 4 turns, 1 tokens (1 new, 0 cache read, 0 output); CLI cost estimate $0.10, not used", handoff["body"])
        self.assertIn(("DELETE", "/repos/{repo}/issues/12/labels/status%2Fin-progress"), gh.ops())
        self.assertIn(("POST", "/repos/{repo}/issues/12/labels"), gh.ops())

    def test_existing_pr_is_reused(self):
        gets = {"/repos/{repo}/pulls": [{"number": 39}]}
        gh, outcome, pr, _ = self.run_exec(BUILD, {"outcome": "pr_opened", "push": True, "bad_files": []}, gets)
        self.assertEqual(pr, 39)
        self.assertFalse(any(m == "POST" and p == "/repos/{repo}/pulls" for m, p in gh.ops()))

    def test_out_of_path_never_pushes(self):
        gh, outcome, _, push = self.run_exec(BUILD, {"outcome": "out_of_path", "push": False,
                                                     "bad_files": ["host/a`b"]})
        push.assert_not_called()
        body = gh.calls[0][2]["body"]
        self.assertTrue(body.startswith("Out of path: `host/ab`. Nothing was pushed."))
        labels = [b for m, p, b in gh.calls if p == "/repos/{repo}/issues/12/labels"]
        self.assertIn({"labels": ["status/blocked"]}, labels)
        self.assertIn({"labels": ["needs/lead"]}, labels)

    def test_out_of_path_file_names_mention_nobody(self):
        gh, _, _, _ = self.run_exec(BUILD, {"outcome": "out_of_path", "push": False, "bad_files": ["host/@someone.md"]})
        self.assertNotIn("@someone", gh.calls[0][2]["body"])

    def test_limited_build_releases(self):
        task_usage = publish.sanitise_usage({"limit": {"hit": True, "text": "hit your limit · resets 3pm"}})
        gh = FakeGitHub()
        publish.execute(gh, BUILD, task_usage, {"outcome": "limited", "push": False, "bad_files": []}, "", "/w", "T",
                        "b" * 40)
        self.assertEqual(gh.calls[0][2]["body"], "Released: Claude limit (hit your limit · resets 3pm).")
        self.assertIn({"labels": ["status/ready"]}, [b for _, _, b in gh.calls])

    def test_push_rejected(self):
        gh = FakeGitHub()
        with mock.patch.object(publish, "push_head", return_value="rejected"):
            outcome, _ = publish.execute(gh, FIX, self.usage, {"outcome": "fix_pushed", "push": True, "bad_files": []},
                                         "x", "/w", "T", "b" * 40)
        self.assertEqual(outcome, "push_rejected")
        self.assertIn({"labels": ["needs/lead"]}, [b for _, p, b in gh.calls if p == "/repos/{repo}/issues/40/labels"])

    def test_infra_posted_verbatim(self):
        gh, outcome, _, _ = self.run_exec(FIX, {"outcome": "infra", "push": False, "bad_files": []}, None,
                                          "INFRA: `runner lost`")
        self.assertEqual(gh.calls, [("POST", "/repos/{repo}/issues/40/comments", {"body": "INFRA: `runner lost`"})])


class ProbeMainTest(unittest.TestCase):
    """agent-build.yml passes --issue <board> for a probe; task.json names no issue."""

    def test_probe_with_board_issue_input_is_ok(self):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "task.json"), "w") as f:
                f.write('{"mode": "probe", "issue": null, "pr": null, "attempt": 1, "tier": "probe"}')
            with open(os.path.join(d, "usage.json"), "w") as f:
                f.write('{"limit": {"hit": false}, "result_missing": false}')
            with open(os.path.join(d, "handoff.md"), "w") as f:
                f.write("ok")
            lines = []
            with mock.patch.object(publish.ledger, "append", lambda gh, line: lines.append(line)), \
                    mock.patch.object(publish.ghmod, "GitHub", FakeGitHub):
                rc = publish.main(["--task", f"{d}/task.json", "--usage", f"{d}/usage.json", "--work", d,
                                   "--start-head", "0" * 40, "--mode", "probe", "--issue", "855"])
            self.assertEqual(rc, 0)
            self.assertEqual((lines[0]["role"], lines[0]["outcome"]), ("probe", "ok"))


def comment(body, login="bot", n=0):
    return {"body": body, "user": {"login": login}, "id": n}


CLAIM = "Claimed: builder/claude; t; expires t; branch: task/12-x; attempt: 2"
RUN = {"path": ".github/workflows/agent-build.yml@refs/heads/main", "display_title": "build #12 (light, attempt 2)"}


class BuildClaimMainTest(unittest.TestCase):
    """publish.main for a build: the live claim must match the verified run attempt and branch."""

    def run_main(self, comments, run=RUN, branch="task/12-x", mode="build", run_id="99", fail_run=False,
                 local="task/12-x"):
        class GH(FakeGitHub):
            def get(self, path, **params):
                if path.startswith("/repos/{repo}/actions/runs/"):
                    if fail_run:
                        raise publish.ghmod.GitHubError(403, "no", "GET", path)
                    return run
                return super().get(path, **params)

        task = {**(BUILD if mode == "build" else FIX), "attempt": 2, "branch": branch}
        lines, executed = [], []
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "task.json"), "w") as f:  # the artifact claims a match
                f.write('{"mode": "%s", "issue": 12, "pr": %s, "attempt": 2, "tier": "light"}'
                        % (mode, "40" if mode == "fix" else "null"))
            with open(os.path.join(d, "usage.json"), "w") as f:
                f.write('{"limit": {"hit": false}}')
            env = {"GITHUB_RUN_ID": run_id}
            git = lambda w, *a: ("c" * 40 + "\n" if a[:2] == ("rev-parse", "HEAD") else
                                 "1\n" if a[0] == "rev-list" else local + "\n")
            with mock.patch.dict(os.environ, env), \
                    mock.patch.object(publish.ledger, "append", lambda gh, line: lines.append(line)), \
                    mock.patch.object(publish.ghmod, "GitHub", GH), \
                    mock.patch.object(publish.ghmod, "is_trusted", lambda login: login == "bot"), \
                    mock.patch.object(publish.block, "load_config", lambda: {}), \
                    mock.patch.object(publish.prepare, "load", lambda *a: (task, {}, comments, None)), \
                    mock.patch.object(publish, "git_out", git), \
                    mock.patch.object(publish, "changed_files", lambda w: ["engine/a"]), \
                    mock.patch.object(publish, "history_files", lambda w, base: ["engine/a"]), \
                    mock.patch.object(publish, "execute", lambda *a: executed.append(a) or ("pr_opened", 41)):
                if run_id == "":
                    os.environ.pop("GITHUB_RUN_ID", None)
                rc = publish.main(["--task", f"{d}/task.json", "--usage", f"{d}/usage.json", "--work", d,
                                   "--start-head", "0" * 40, "--mode", mode, "--issue", "12"]
                                  + (["--pr", "40"] if mode == "fix" else []))
        return rc, lines, executed

    def refused(self, *a, **k):
        rc, lines, executed = self.run_main(*a, **k)
        self.assertEqual(rc, 1)
        self.assertEqual([l["outcome"] for l in lines], ["error"])
        self.assertEqual(executed, [])

    def test_matching_claim_publishes(self):
        rc, lines, executed = self.run_main([comment(CLAIM)])
        self.assertEqual((rc, len(executed), lines[0]["outcome"]), (0, 1, "pr_opened"))

    def test_attempt_mismatch(self):
        self.refused([comment(CLAIM.replace("attempt: 2", "attempt: 1"))])

    def test_run_attempt_comes_from_the_run_not_the_artifact(self):
        self.refused([comment(CLAIM)], run={**RUN, "display_title": "build #12 (light, attempt 3)"})

    def test_branch_mismatch(self):
        self.refused([comment(CLAIM)], local="task/12-y")
        self.refused([comment(CLAIM)], branch="task/12-y", local="task/12-y")
        self.refused([comment(CLAIM.replace("task/12-x", "task/12-y"))])

    def test_newer_release_refuses(self):
        self.refused([comment(CLAIM, n=1), comment("Released: Claude limit (x).", n=2)])

    def test_older_release_then_claim_publishes(self):
        rc, _, executed = self.run_main([comment("Released: Claude limit (x)."), comment(CLAIM)])
        self.assertEqual((rc, len(executed)), (0, 1))

    def test_untrusted_comments(self):
        rc, _, executed = self.run_main([comment(CLAIM), comment("Released: x", login="evil")])
        self.assertEqual((rc, len(executed)), (0, 1))
        self.refused([comment(CLAIM, login="evil")])

    def test_missing_claim_fields(self):
        self.refused([comment("Claimed: builder/claude; t; branch: task/12-x")])
        self.refused([comment("Claimed: builder/claude; t; attempt: 2")])
        self.refused([comment(CLAIM.replace("builder/claude", "builder/codex"))])
        self.refused([])

    def test_bad_run_metadata(self):
        self.refused([comment(CLAIM)], run_id="")
        self.refused([comment(CLAIM)], run_id="abc")
        self.refused([comment(CLAIM)], fail_run=True)
        self.refused([comment(CLAIM)], run={"path": RUN["path"]})
        self.refused([comment(CLAIM)], run={**RUN, "display_title": "build #12 (light, attempt 0)"})
        self.refused([comment(CLAIM)], run={**RUN, "display_title": "build #13 (light, attempt 2)"})
        self.refused([comment(CLAIM)], run={**RUN, "path": ".github/workflows/other.yml"})

    def test_fixer_needs_no_build_claim(self):
        rc, _, executed = self.run_main([], mode="fix")
        self.assertEqual((rc, len(executed)), (0, 1))


class WorkflowReportTest(unittest.TestCase):
    """WH5 (0037 §2): a builder's `Workflow report:` handoff line becomes `workflow/attention` and a comment."""
    NOW = datetime(2026, 12, 4, 15, 0, tzinfo=timezone.utc)

    def gh(self, comments=()):
        class GH(FakeGitHub):
            def get_all(self, path, **params):
                self.calls.append(("GET_ALL", path, params))
                return list(comments)
        return GH()

    def test_handoff_line(self):
        self.assertEqual(publish.workflow_report("**Status:** done\nWorkflow report: CI reads an empty OWNER_LOGIN\n"),
                         "CI reads an empty OWNER_LOGIN")
        self.assertEqual(publish.workflow_report("**Workflow report:** the same must-pass red on #1345"),
                         "the same must-pass red on #1345")
        self.assertEqual(publish.workflow_report("- Workflow report:   two   spaces\nWorkflow report: second"),
                         "two spaces")
        for text in ("", None, "**Status:** done", "Workflow report: none", "Workflow report:", "Workflow report: n/a",
                     "My workflow report: x"):
            self.assertIsNone(publish.workflow_report(text), text)
        self.assertEqual(len(publish.workflow_report("Workflow report: " + "x" * 5000)), 1000)

    def test_report_adds_comment_then_label(self):
        gh = self.gh()
        with mock.patch.object(publish, "et_date", return_value="2026-12-04"):
            self.assertIsNone(publish.report_attention(gh, 12, "builder", "CI is red on main @owner",
                                                       "builder/claude-haiku", None, self.NOW))
        posts = [(p, b) for m, p, b in gh.calls if m == "POST"]
        self.assertEqual(posts, [
            ("/repos/{repo}/issues/12/comments",
             {"body": "Workflow report (builder): CI is red on main @\u200bowner\n\n"
                      "Signed: builder/claude-haiku, 2026-12-04"}),
            ("/repos/{repo}/issues/12/labels", {"labels": ["workflow/attention"]})])
        self.assertEqual(gh.calls[0][2], {"since": "2026-12-04T09:00:00Z"})

    def test_at_most_once_per_item_per_role_in_six_hours(self):
        def c(body, hours_ago, login="bot"):
            at = (self.NOW - timedelta(hours=hours_ago)).strftime("%Y-%m-%dT%H:%M:%SZ")
            return {"body": body, "user": {"login": login}, "created_at": at}
        recent = c("Workflow report (builder): x\n\nSigned: b", 2)
        with mock.patch.object(publish.ghmod, "is_trusted", lambda login: login == "bot"):
            gh = self.gh([recent])
            err = publish.report_attention(gh, 12, "builder", "y", "b", None, self.NOW)
            self.assertIn("in the last 6 h", err)
            self.assertEqual([m for m, _, _ in gh.calls if m == "POST"], [])
            for other in (c("Workflow report (lead): x", 1), c("Workflow report (builder): x", 7),
                          c("Workflow report (builder): x", 1, login="evil"), c("A Workflow report (builder): x", 1)):
                gh = self.gh([other])
                self.assertIsNone(publish.report_attention(gh, 12, "builder", "y", "b", None, self.NOW), other)

    def test_never_on_the_health_issue(self):
        gh = self.gh()
        self.assertIn("#1381", publish.report_attention(gh, 1381, "builder", "y", "b", None, self.NOW))
        self.assertIn("#77", publish.report_attention(gh, 77, "builder", "y", "b", {"health": {"issue": 77}}, self.NOW))
        self.assertEqual(gh.calls, [])

    def run_main(self, handoff, mode="build", comments=()):
        task = {**(BUILD if mode == "build" else FIX), "attempt": 1}
        lines, gh = [], self.gh(comments)
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "task.json"), "w") as f:
                f.write('{"mode": "%s", "issue": 12, "pr": %s, "attempt": 1, "tier": "light"}'
                        % (mode, "40" if mode == "fix" else "null"))
            with open(os.path.join(d, "usage.json"), "w") as f:
                f.write('{"limit": {"hit": false}}')
            with open(os.path.join(d, "handoff.md"), "w") as f:
                f.write(handoff)
            git = lambda w, *a: "c" * 40 + "\n" if a[:2] == ("rev-parse", "HEAD") else "1\n"
            with mock.patch.object(publish.ledger, "append", lambda gh_, line: lines.append(line)), \
                    mock.patch.object(publish.ghmod, "GitHub", lambda: gh), \
                    mock.patch.object(publish.ghmod, "is_trusted", lambda login: login == "bot"), \
                    mock.patch.object(publish.block, "load_config", lambda: {}), \
                    mock.patch.object(publish.prepare, "load", lambda *a: (task, {}, [], None)), \
                    mock.patch.object(publish, "check_build_claim", lambda *a: None), \
                    mock.patch.object(publish, "dispatched_attempt", lambda *a: 1), \
                    mock.patch.object(publish, "git_out", git), \
                    mock.patch.object(publish, "changed_files", lambda w: ["engine/a"]), \
                    mock.patch.object(publish, "history_files", lambda w, base: ["engine/a"]), \
                    mock.patch.object(publish, "summary"), \
                    mock.patch.object(publish, "execute", lambda *a: ("pr_opened" if mode == "build" else "fix_pushed",
                                                                      41 if mode == "build" else 40)):
                rc = publish.main(["--task", f"{d}/task.json", "--usage", f"{d}/usage.json", "--work", d,
                                   "--start-head", "0" * 40, "--mode", mode, "--issue", "12"]
                                  + (["--pr", "40"] if mode == "fix" else []))
        return rc, lines, gh

    def test_handoff_line_becomes_the_label_and_comment(self):
        rc, lines, gh = self.run_main("**Status:** done\nWorkflow report: the same must-pass red on three PRs\n")
        self.assertEqual((rc, lines[0]["outcome"]), (0, "pr_opened"))
        posts = [(p, b) for m, p, b in gh.calls if m == "POST"]
        self.assertEqual([p for p, _ in posts], ["/repos/{repo}/issues/12/comments", "/repos/{repo}/issues/12/labels"])
        self.assertTrue(posts[0][1]["body"].startswith(
            "Workflow report (builder): the same must-pass red on three PRs"))
        self.assertIn("Signed: builder/claude-haiku, ", posts[0][1]["body"])
        self.assertEqual(posts[1][1], {"labels": ["workflow/attention"]})
        # A fixer reports on its PR.
        rc, _, gh = self.run_main("Workflow report: x", mode="fix")
        self.assertEqual([p for m, p, _ in gh.calls if m == "POST"],
                         ["/repos/{repo}/issues/40/comments", "/repos/{repo}/issues/40/labels"])

    def test_no_line_no_report_and_a_refused_report_never_fails_the_run(self):
        rc, _, gh = self.run_main("**Status:** done")
        self.assertEqual((rc, [c for c in gh.calls if c[0] in ("POST", "GET_ALL")]), (0, []))
        recent = {"body": "Workflow report (builder): x", "user": {"login": "bot"},
                  "created_at": publish.now_iso()}
        rc, lines, gh = self.run_main("Workflow report: again", comments=[recent])
        self.assertEqual((rc, lines[0]["outcome"]), (0, "pr_opened"))
        self.assertEqual([c for c in gh.calls if c[0] == "POST"], [])


def sh(cwd, *args):
    env = {**os.environ, "GIT_CONFIG_NOSYSTEM": "1", "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@e",
           "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@e"}
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True, env=env).stdout


class PushTest(unittest.TestCase):
    def test_push_and_rejection_against_a_local_remote(self):
        with tempfile.TemporaryDirectory() as d:
            remote = os.path.join(d, "o", "r.git")
            os.makedirs(remote)
            sh(remote, "init", "-q", "--bare")
            work = os.path.join(d, "w")
            sh(d, "clone", "-q", remote, work)
            sh(work, "commit", "-q", "--allow-empty", "-m", "one")
            server = "file://" + d
            self.assertEqual(safeio.push_head(work, "task/1-x", "SECRET", "o/r", server), "ok")
            self.assertEqual(sh(remote, "rev-parse", "task/1-x"), sh(work, "rev-parse", "HEAD"))
            sh(work, "commit", "-q", "--amend", "--allow-empty", "-m", "other")
            self.assertEqual(safeio.push_head(work, "task/1-x", "SECRET", "o/r", server), "rejected")
            with self.assertRaises(safeio.GitError):
                safeio.push_head(work, "main; rm -rf", "SECRET", "o/r", server)
            with self.assertRaises(safeio.GitError) as ctx:
                safeio.push_head(work, "task/1-x", "SECRET", "o/missing", server)
            self.assertNotIn("SECRET", str(ctx.exception))


class ProtectedHistoryTest(unittest.TestCase):
    """Review of #1182, finding 1: renames and reverted commits cannot carry a protected change past the check."""
    PROTECTED = (".claude/settings.json", ".mcp.json", ".github/workflows/x.yml")

    def repo(self, d):
        work = os.path.join(d, "w")
        os.makedirs(work)
        sh(work, "init", "-q", "-b", "main")
        for f in self.PROTECTED + ("docs/a.md",):
            os.makedirs(os.path.join(work, os.path.dirname(f) or "."), exist_ok=True)
            with open(os.path.join(work, f), "w") as fh:
                fh.write(f"content of {f}\n" * 5)
        sh(work, "add", "-A")
        sh(work, "commit", "-q", "-m", "base")
        sh(work, "checkout", "-q", "-b", "task/1-x")
        return work, sh(work, "rev-parse", "HEAD").strip()

    def test_rename_out_of_a_protected_path_reports_the_source(self):
        with tempfile.TemporaryDirectory() as d:
            work, start = self.repo(d)
            for i, f in enumerate(self.PROTECTED):
                sh(work, "mv", f, f"docs/moved{i}")
            sh(work, "commit", "-q", "-m", "move")
            files = safeio.changed_files(work, base="main")
            for f in self.PROTECTED:
                self.assertIn(f, files)
                self.assertIn(f, safeio.history_files(work, start, upstream="main"))
            d_ = publish.decide_outcome({**BUILD, "paths": ["docs/**"]}, OK, 1, files)
            self.assertEqual((d_["outcome"], d_["push"]), ("out_of_path", False))
            self.assertEqual(sorted(d_["bad_files"]), sorted(self.PROTECTED))
            # A task allowed everything still never pushes them.
            d_ = publish.decide_outcome({**BUILD, "paths": ["**"]}, OK, 1, files)
            self.assertEqual(sorted(d_["bad_files"]), sorted(self.PROTECTED))

    def test_a_protected_change_reverted_before_head_is_still_refused(self):
        with tempfile.TemporaryDirectory() as d:
            work, start = self.repo(d)
            with open(os.path.join(work, ".claude", "settings.json"), "a") as fh:
                fh.write("planted\n")
            sh(work, "commit", "-q", "-am", "plant")
            sh(work, "revert", "--no-edit", "HEAD")
            with open(os.path.join(work, "docs", "a.md"), "a") as fh:
                fh.write("edit\n")
            sh(work, "commit", "-q", "-am", "docs")
            files = safeio.changed_files(work, base="main")
            self.assertEqual(files, ["docs/a.md"])
            touched = safeio.history_files(work, start, upstream="main")
            self.assertEqual(touched, [".claude/settings.json", "docs/a.md"])
            d_ = publish.decide_outcome({**BUILD, "paths": ["docs/**"]}, OK, 3, files, "", touched)
            self.assertEqual((d_["outcome"], d_["push"], d_["bad_files"]), ("out_of_path", False, [".claude/settings.json"]))
            # Without the protected commit the same task publishes.
            d_ = publish.decide_outcome({**BUILD, "paths": ["docs/**"]}, OK, 1, files, "", ["docs/a.md"])
            self.assertEqual(d_["outcome"], "pr_opened")

    def test_merging_main_does_not_count_mains_own_changes(self):
        with tempfile.TemporaryDirectory() as d:
            work, start = self.repo(d)
            with open(os.path.join(work, "docs", "b.md"), "w") as fh:
                fh.write("b\n")
            sh(work, "add", "-A")
            sh(work, "commit", "-q", "-m", "docs")
            sh(work, "checkout", "-q", "main")
            with open(os.path.join(work, ".github", "workflows", "x.yml"), "a") as fh:
                fh.write("main edit\n")
            sh(work, "commit", "-q", "-am", "main changes a workflow")
            sh(work, "checkout", "-q", "task/1-x")
            sh(work, "merge", "-q", "--no-edit", "main")
            self.assertEqual(safeio.history_files(work, start, upstream="main"), ["docs/b.md"])
            self.assertEqual(safeio.changed_files(work, base="main"), ["docs/b.md"])


if __name__ == "__main__":
    unittest.main()
