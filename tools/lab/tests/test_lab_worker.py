# SPDX-License-Identifier: GPL-3.0-only
"""Lab worker core (V3-17, 0034 §6.5): claims, adapters, outcomes, the token-free model env, plan and CLI."""
import contextlib
import io
import json
import os
import sys
import tempfile
import time
import unittest
import urllib.error
from datetime import datetime, timedelta, timezone
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import codex_worker as cw  # noqa: E402
import gh as ghmod  # noqa: E402
import lab_worker as lw  # noqa: E402

NOW = datetime(2026, 12, 2, 15, 0, tzinfo=timezone.utc)
APP = "lab-app[bot]"
BOARD = 855
TRUST = {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}
TASK_BODY = "```\npaths: x\neffort: light\nmerge: auto\ndepends: none\n```\n"


def iso(dt):
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def claim(n, epoch, holder="builder/claude/pi", minutes=60, now=NOW):
    exp = "" if holder == "none" else f" expires:{iso(now + timedelta(minutes=minutes))}"
    return f"Claim: #{n} epoch:{epoch} holder:{holder}{exp}"


def comment(body, author=APP):
    return {"user": {"login": author}, "body": body, "created_at": iso(NOW)}


def cfg(**worker):
    c = lw.make_config({"owner_login": "owner", "app_slug": "lab-app"}, tempfile.gettempdir())
    c["worker"] = {**c.get("worker", {}), **worker}
    return c


class ClaimTest(unittest.TestCase):
    def test_claim_parse_and_latest_epoch_wins(self):
        c = lw.parse_claim(claim(7, 3, "fixer/codex/windows"))
        self.assertEqual((c["item"], c["epoch"], c["role"], c["provider"], c["venue"]), (7, 3, "fixer", "codex", "windows"))
        self.assertFalse(c["released"])
        self.assertEqual(c["expires"], NOW + timedelta(minutes=60))
        self.assertIsNone(lw.parse_claim("Claimed: builder/codex; x; expires y"))
        self.assertIsNone(lw.parse_claim("Claim: #7 epoch:x holder:a/b/c expires:2026-12-02T00:00:00Z"))
        claims, conflicts = lw.current_claims(
            [comment(claim(7, 1, "builder/claude/windows")), comment(claim(7, 3)), comment(claim(7, 2))], APP)
        self.assertEqual(conflicts, [])
        self.assertEqual((claims[7]["epoch"], claims[7]["venue"]), (3, "pi"))

    def test_same_epoch_is_conflict(self):
        claims, conflicts = lw.current_claims(
            [comment(claim(7, 2)), comment(claim(7, 2, "builder/claude/windows")), comment(claim(8, 1))], APP)
        self.assertEqual(conflicts, [7])
        self.assertNotIn(7, claims)
        self.assertIn(8, claims)
        # a newer epoch resolves an old conflict
        claims, conflicts = lw.current_claims(
            [comment(claim(7, 2)), comment(claim(7, 2, "lead/claude/pi")), comment(claim(7, 3))], APP)
        self.assertEqual((conflicts, claims[7]["epoch"]), ([], 3))

    def test_owner_written_claim_ignored(self):
        claims, _ = lw.current_claims([comment(claim(7, 1)), comment(claim(7, 9, "builder/claude/windows"), "owner"),
                                       {"author": "someone", "body": claim(8, 1)}], APP)
        self.assertEqual(claims[7]["epoch"], 1)
        self.assertNotIn(8, claims)
        self.assertEqual(lw.current_claims([comment(claim(7, 1))], None), ({}, []))

    def test_released_and_expired_not_assigned(self):
        claims, _ = lw.current_claims([comment(claim(7, 1)), comment(claim(7, 2, "none")),
                                       comment(claim(8, 1, minutes=-1)), comment(claim(9, 1))], APP)
        self.assertTrue(claims[7]["released"])
        self.assertEqual([a["item"] for a in lw.my_assignments(claims, "pi", NOW)], [9])

    def test_other_venue_not_assigned(self):
        claims, _ = lw.current_claims([comment(claim(7, 1, "builder/claude/windows")), comment(claim(8, 1))], APP)
        self.assertEqual([a["item"] for a in lw.my_assignments(claims, "pi", NOW)], [8])
        self.assertEqual([a["item"] for a in lw.my_assignments(claims, "windows", NOW)], [7])


def assignment(n, epoch=1, holder="builder/claude/pi", minutes=60, now=NOW):
    return lw.parse_claim(claim(n, epoch, holder, minutes, now))


class PlanTest(unittest.TestCase):
    def test_no_run_caps(self):
        c = cfg(slots=1)
        todo = [assignment(n, minutes=600) for n in range(1, 11)]
        st, started = {"runs": []}, []
        for k in range(20):
            now = NOW + timedelta(minutes=15 * k)  # 20 steps in five hours
            for r in st["runs"]:
                r["alive"], r["exit_code"] = False, 0  # each run ends by the next step
            acts = lw.plan(st, todo, now, c)
            self.assertFalse(any(a["op"] == "wait" for a in acts))
            for a in acts:
                if a["op"] == "finish":
                    st["runs"] = [r for r in st["runs"] if r["id"] != a["run"]]
                    st.setdefault("done", []).append(a["key"])
                elif a["op"] == "start":
                    started.append(a["item"])
                    st["runs"].append({**a["run"], "alive": True})
            self.assertLessEqual(sum(1 for r in st["runs"] if r.get("alive")), 1)
        self.assertEqual(sorted(started), list(range(1, 11)))
        # with three slots, three start at once
        acts = lw.plan({"runs": []}, todo, NOW, cfg(slots=3))
        self.assertEqual([a["item"] for a in acts if a["op"] == "start"], [1, 2, 3])

    def test_plan_drops_gone_or_superseded(self):
        st = {"runs": [{"id": "7-e1", "item": 7, "epoch": 1, "alive": True},
                       {"id": "8-e1", "item": 8, "epoch": 1, "alive": True},
                       {"id": "9-e1", "item": 9, "epoch": 1, "alive": True}]}
        acts = lw.plan(st, [assignment(7, 2), assignment(9)], NOW, cfg(slots=3))
        stops = {a["run"]: a["reason"] for a in acts if a["op"] == "stop"}
        self.assertEqual(stops, {"7-e1": "claim superseded", "8-e1": "claim gone"})
        self.assertEqual([a["item"] for a in acts if a["op"] == "start"], [7])

    def test_plan_is_pure(self):
        st = {"runs": [{"id": "7-e1", "item": 7, "epoch": 1, "alive": False, "exit_code": 0}]}
        before = json.dumps(st, sort_keys=True)
        lw.plan(st, [assignment(7)], NOW, cfg())
        self.assertEqual(json.dumps(st, sort_keys=True), before)


class EnvTest(unittest.TestCase):
    ENV = {"PATH": "/bin", "HOME": "/h", "GH_TOKEN": "s1", "GITHUB_TOKEN": "s2", "GH_HOST": "x",
           "GITHUB_REPOSITORY": "o/r", "gh_enterprise_token": "s3", "ANTHROPIC_API_KEY": "k", "MY_SECRET": "s4"}

    def test_model_env_has_no_github_token(self):
        env = lw.model_env(self.ENV, cfg(strip_env=["MY_SECRET"]))
        self.assertEqual(env, {"PATH": "/bin", "HOME": "/h", "ANTHROPIC_API_KEY": "k"})
        self.assertNotIn("s1", json.dumps(env))
        self.assertIn("GH_TOKEN", self.ENV)  # the input is not changed

    def test_runner_passes_stripped_env(self):
        with tempfile.TemporaryDirectory() as d:
            c = cfg(strip_env=["MY_SECRET"])
            script = "import json, os, sys; print(json.dumps({'env': dict(os.environ), 'argv': sys.argv[1:]}))"
            c.update(work_dir=d, repo_dir=d, claude_command=[sys.executable, "-c", script])
            env = {**os.environ, **self.ENV, "PATH": os.environ.get("PATH", "")}
            runner = lw.Runner(c, environ=env)
            run = {"id": "lead-1", "kind": "lead", "item": 1, "role": "lead", "provider": "claude", "model": "opus",
                   "prompt": "lead: #1", "started_at": iso(NOW)}
            runner.start(run)
            for _ in range(200):
                if not runner.alive(run):
                    break
                time.sleep(0.05)
            self.assertEqual(run["exit_code"], 0)
            out = json.loads(runner.output(run).strip().splitlines()[-1])
            for k in ("GH_TOKEN", "GITHUB_TOKEN", "GH_HOST", "GITHUB_REPOSITORY", "gh_enterprise_token", "MY_SECRET"):
                self.assertNotIn(k, out["env"])
            self.assertEqual(out["env"]["ANTHROPIC_API_KEY"], "k")
            self.assertEqual(out["argv"], ["--model", "opus", "lead: #1"])

    def test_runner_refuses_disabled_provider(self):
        with tempfile.TemporaryDirectory() as d:
            c = cfg()
            c.update(work_dir=d, repo_dir=d)
            run = {"id": "x", "kind": "lead", "item": 1, "role": "lead", "provider": "codex", "started_at": iso(NOW)}
            with self.assertRaises(lw.LaunchError):
                lw.Runner(c, environ={}).start(run)
            self.assertNotIn("pid", run)


class AdapterOutcomeTest(unittest.TestCase):
    def test_adapters(self):
        c = cfg()
        a = lw.ClaudeAdapter(c)
        self.assertTrue(a.enabled)
        self.assertEqual(a.argv("build: #3", "sonnet")[-3:], ["--model", "sonnet", "build: #3"])
        self.assertIn("-p", a.argv("x", None))
        self.assertFalse(lw.CodexAdapter(c).enabled)
        c["codex"] = {"enabled": True}
        co = lw.CodexAdapter(c)
        self.assertTrue(co.enabled)
        self.assertEqual(co.argv("build: #3", None), cw.codex_argv({"codex_command": cw.DEFAULTS["codex_command"]}, "build: #3"))

    def test_each_outcome(self):
        O, c = lw.Outcome, cfg()
        self.assertEqual(lw.classify(True, 0, "done", False, c), O.OFFLINE)
        self.assertEqual(lw.classify(False, None, "", True, c), O.LAUNCH)
        self.assertEqual(lw.classify(True, 1, "Error: Invalid API key · Please run /login", True, c), O.AUTH)
        self.assertEqual(lw.classify(True, 1, "Claude usage limit reached; try again in 2 hours", True, c), O.LIMIT)
        self.assertEqual(lw.classify(True, 0, "all good", True, c), O.OK)
        self.assertEqual(lw.classify(True, 0, "all good", True), O.OK)
        self.assertEqual(O.LIMIT, "limit")
        self.assertEqual({o.value for o in O}, {"offline", "launch", "auth", "limit", "ok"})

    def test_codex_off_is_launch(self):
        c = cfg(slots=2)
        acts = lw.plan({"runs": []}, [assignment(4, holder="builder/codex/pi"), assignment(5)], NOW, c)
        self.assertEqual([(a["op"], a["item"]) for a in acts], [("skip", 4), ("start", 5)])
        self.assertEqual(acts[0]["outcome"], lw.Outcome.LAUNCH)
        self.assertEqual(lw.classify(True, 0, "", True, c, enabled=False), lw.Outcome.LAUNCH)


class LoopTest(unittest.TestCase):
    def setUp(self):
        p = mock.patch.dict(os.environ, TRUST)
        p.start()
        self.addCleanup(p.stop)

    def make(self, comments, fail=None, tasks=(7,)):
        c = cfg(slots=2)
        fake = lw.dry_github(c)
        for n in tasks:
            fake.add_issue(n, f"Task {n}", TASK_BODY, ["status/in-progress"], "owner")
        for body, author in comments:
            fake.add_comment(BOARD, body, author, iso(NOW))
        fake.fail = fail
        runner, store, lines = cw.FakeRunner(), cw.MemoryStore({}), []
        w = lw.Worker(c, "pi", lambda: fake, runner, store, clock=lambda: NOW, out=lines.append)
        return w, fake, runner, store, lines

    def test_loop_starts_finishes_and_writes_nothing(self):
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP), (claim(8, 1, "builder/claude/windows"), APP),
                                                   (claim(9, 2), APP), (claim(9, 2, "lead/claude/pi"), APP)])
        w.loop_once()
        self.assertEqual([r["item"] for r in runner.started], [7])
        self.assertIn("conflict #9", "\n".join(lines))
        runner.ended.add(runner.started[0]["id"])
        store.state["runs"][0]["exit_code"] = 0  # FakeRunner sets no exit code; a real ProcessRunner does
        w.loop_once()
        st = store.load()
        self.assertEqual([(o["item"], o["outcome"]) for o in st["outcomes"]], [(7, "ok")])
        self.assertEqual(st["runs"], [])
        w.loop_once()
        self.assertEqual(len(runner.started), 1)  # a finished claim epoch is not run again
        self.assertEqual([m for m, _, _ in fake.calls if m != "GET"], [])

    def test_offline_outcome(self):
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP)], fail=urllib.error.URLError("down"))
        w.loop_once()
        self.assertEqual(runner.started, [])
        self.assertEqual(store.load()["outcomes"][-1]["outcome"], "offline")

    def test_builder_branch_from_task(self):
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP)])
        w.loop_once()
        self.assertEqual([(r["item"], r["branch"]) for r in runner.started], [(7, "task/7-task-7")])

    def test_fixer_uses_the_pr_branch(self):
        w, fake, runner, store, lines = self.make([(claim(7, 1, "fixer/claude/pi"), APP)])
        fake.add_pr(20, "Task 7", "Closes #7", "task/7-the-real-branch", author="lab-app[bot]")
        w.loop_once()
        self.assertEqual(len(runner.started), 1)
        r = runner.started[0]
        self.assertEqual((r["role"], r["kind"], r["pr"], r["branch"]), ("fixer", "build", 20, "task/7-the-real-branch"))
        self.assertEqual(r["prompt"], "fix: #7")
        # the claim may also name the PR itself
        w, fake, runner, store, lines = self.make([(claim(20, 1, "fixer/claude/pi"), APP)])
        fake.add_pr(20, "Task 7", "Closes #7", "task/7-the-real-branch", author="lab-app[bot]")
        w.loop_once()
        self.assertEqual([(r["pr"], r["branch"]) for r in runner.started], [(20, "task/7-the-real-branch")])

    def test_fixer_without_pr_is_refused(self):
        # a real-shaped fixer claim on a task with no open PR: never a guessed branch, never a launch
        w, fake, runner, store, lines = self.make([(claim(7, 1, "fixer/claude/pi"), APP)])
        w.loop_once()
        self.assertEqual(runner.started, [])
        out = store.load()["outcomes"]
        self.assertEqual([(o["item"], o["outcome"]) for o in out], [(7, "launch")])
        self.assertIn("no open PR", out[0]["detail"])
        # a PR from a fork or an untrusted author does not count
        w, fake, runner, store, lines = self.make([(claim(7, 1, "fixer/claude/pi"), APP)])
        fake.add_pr(21, "x", "Closes #7", "task/7-x", author="stranger")
        fake.add_pr(22, "y", "Closes #7", "task/7-y", author="owner", fork=True)
        w.loop_once()
        self.assertEqual(runner.started, [])
        self.assertEqual(store.load()["outcomes"][-1]["outcome"], "launch")
        # an unknown item is refused too
        w, fake, runner, store, lines = self.make([(claim(9, 1, "fixer/claude/pi"), APP)], tasks=())
        w.loop_once()
        self.assertEqual(runner.started, [])

    def test_runner_refuses_fixer_without_branch(self):
        with tempfile.TemporaryDirectory() as d:
            c = cfg()
            c.update(work_dir=d, repo_dir=d)
            run = {"id": "7-e1", "kind": "build", "item": 7, "role": "fixer", "provider": "claude",
                   "branch": None, "started_at": iso(NOW)}
            with self.assertRaises(lw.LaunchError):
                lw.Runner(c, environ={}).start(run)
            self.assertNotIn("pid", run)
        self.assertIsNone(lw.run_record({**assignment(7, holder="fixer/claude/pi"), "title": "Task 7"}, NOW, cfg())["branch"])

    def _expired_run_state(self, store):
        old = NOW - timedelta(minutes=5)
        store.state = {"runs": [{"id": "5-e1", "item": 5, "epoch": 1, "pid": 99, "role": "builder", "provider": "claude",
                                 "kind": "build", "started_at": iso(NOW)},
                                {"id": "6-e1", "item": 6, "epoch": 1, "pid": 98, "role": "builder", "provider": "claude",
                                 "kind": "build", "started_at": iso(NOW)}],
                       "assignments": [{**assignment(5, now=old - timedelta(minutes=55)), "expires": iso(old)},
                                       {**assignment(6), "expires": iso(NOW + timedelta(minutes=30))}]}

    def test_truncated_claim_read_holds_starts(self):
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP)])
        self._expired_run_state(store)
        real_get_all = fake.get_all

        def get_all(path, max_items=1000, **params):
            if path.endswith(f"/issues/{BOARD}/comments"):
                raise ghmod.TruncatedRead(path, max_items)
            return real_get_all(path, max_items=max_items, **params)
        fake.get_all = get_all
        acts = w.loop_once()  # does not raise
        self.assertEqual(runner.started, [])
        self.assertEqual({a["run"]: a["reason"] for a in acts if a["op"] == "stop"}, {"5-e1": "claim gone"})
        st = store.load()
        self.assertEqual([r["id"] for r in st["runs"]], ["6-e1"])
        self.assertNotIn("outcomes", st)  # GitHub answered: not offline
        self.assertIn("truncated", "\n".join(lines))
        w.loop_once()
        self.assertEqual(runner.started, [])

    def test_real_cap_raises_gh_truncated_read(self):
        def request(self, method, url):
            k = int(url.rsplit("page=", 1)[1]) if "page=" in url else 1
            body = [{"user": {"login": APP}, "body": claim(i, 1)} for i in range((k - 1) * 100, k * 100)]
            return body, {"Link": f'<https://api.github.com/x?page={k + 1}>; rel="next"'}
        with mock.patch.object(ghmod.GitHub, "_request", request):
            with self.assertRaises(ghmod.TruncatedRead):
                lw.read_claims(ghmod.GitHub(token="t", repo="o/r"), cfg(), max_items=250)
        self.assertIs(lw.TruncatedRead, ghmod.TruncatedRead)

    def test_failed_task_scan_starts_nothing(self):
        for scan in ({"issues": "failed: HTTP 502"}, {"prs": "failed: HTTP 500"}):
            w, fake, runner, store, lines = self.make([(claim(7, 1), APP), (claim(8, 1, "fixer/claude/pi"), APP),
                                                       (claim(6, 1), APP)])
            self._expired_run_state(store)
            snap = {"tasks": [{"number": 7, "title": "Task 7", "status": "status/in-progress"}],
                    "prs": [{"number": 20, "task_issue": 8}], "scan": scan}
            with mock.patch.object(lw.snapshot, "build", return_value=snap):
                acts = w.loop_once()
            self.assertEqual(runner.started, [])
            self.assertEqual({a["run"]: a["reason"] for a in acts if a["op"] == "stop"}, {"5-e1": "claim gone"})
            st = store.load()
            self.assertEqual([r["id"] for r in st["runs"]], ["6-e1"])
            self.assertNotIn("outcomes", st)  # held, not refused: the next good scan may start them
            self.assertEqual(st.get("done", []), [])
            self.assertIn("task scan failed", "\n".join(lines))
        # a scan that raises is held the same way
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP)])
        with mock.patch.object(lw.snapshot, "build", side_effect=ghmod.GitHubError(502, "bad", "GET", "/x")):
            w.loop_once()
        self.assertEqual(runner.started, [])
        # without a scan record (before #1192) a good snapshot still starts work
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP)])
        w.loop_once()
        self.assertEqual([r["item"] for r in runner.started], [7])

    def test_scan_with_lab_config_keys_does_not_raise(self):
        # #1192's snapshot reads cfg["verdict_stuck_minutes"] and cfg["claim_grace_minutes"]; make_config copies them
        c = cfg()
        for k in ("verdict_stuck_minutes", "claim_grace_minutes"):
            self.assertIn(k, c)
        w, fake, runner, store, lines = self.make([(claim(7, 1), APP), (claim(8, 1), APP)], tasks=(7,))
        old = NOW - timedelta(hours=6)
        fake.add_pr(20, "Other", "Closes #30", "task/30-other", author="lab-app[bot]", verdict="pending", pushed_at=iso(old))
        fake.add_issue(8, "Task 8", TASK_BODY, ["status/in-progress"], "owner")
        fake.timeline[8] = [{"event": "commented", "user": {"login": "lab-app[bot]"}, "created_at": iso(old),
                             "body": f"Claimed: builder/claude; run 1; expires {iso(old + timedelta(minutes=30))}"}]
        w.loop_once()  # does not raise
        self.assertEqual(sorted(r["item"] for r in runner.started), [7, 8])
        self.assertNotIn("task scan failed", "\n".join(lines))

    def test_scan_key_error_holds_starts(self):
        for err in (KeyError("verdict_stuck_minutes"), TypeError("bad")):
            w, fake, runner, store, lines = self.make([(claim(7, 1), APP), (claim(6, 1), APP)])
            self._expired_run_state(store)
            with mock.patch.object(lw.snapshot, "build", side_effect=err):
                acts = w.loop_once()  # does not raise
            self.assertEqual(runner.started, [])
            self.assertEqual({a["run"]: a["reason"] for a in acts if a["op"] == "stop"}, {"5-e1": "claim gone"})
            st = store.load()
            self.assertEqual([r["id"] for r in st["runs"]], ["6-e1"])
            self.assertEqual({a["item"]: a["expires"] for a in st["assignments"]},
                             {7: iso(NOW + timedelta(minutes=60)), 6: iso(NOW + timedelta(minutes=60))})
            self.assertNotIn("outcomes", st)
            self.assertEqual(st.get("done", []), [])
            self.assertIn(f"task scan failed ({type(err).__name__})", "\n".join(lines))

    def test_truncated_claim_read_raises(self):
        c = cfg()
        fake = lw.dry_github(c)
        for i in range(3):
            fake.add_comment(BOARD, claim(i + 1, 1), APP)
        with self.assertRaises(lw.TruncatedRead):
            lw.read_claims(fake, c, max_items=2)

    def test_dry_run_once(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "worker.json")
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"owner_login": "owner", "app_slug": "lab-app"}, f)
            out = io.StringIO()
            with contextlib.redirect_stdout(out), mock.patch.dict(os.environ, {}):
                code = lw.main(["--venue", "pi", "--config", path, "--once", "--dry-run"])
            self.assertEqual(code, 0)
            text = out.getvalue()
            self.assertIn("start #1", text)
            self.assertIn("GitHub writes: none", text)
            self.assertEqual(os.listdir(d), ["worker.json"])  # dry run writes no state file
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            lw.main(["--venue", "mac", "--config", "x", "--dry-run"])

    def test_secret_in_config_refused(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "worker.json")
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"token": "x"}, f)
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(lw.main(["--venue", "pi", "--config", path, "--once"]), 2)


if __name__ == "__main__":
    unittest.main()
