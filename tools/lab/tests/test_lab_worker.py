# SPDX-License-Identifier: GPL-3.0-only
"""Lab worker core (V3-17, 0034 §6.5): claims, adapters, outcomes, the token-free model env, plan and CLI."""
import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.error
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import codex_worker as cw  # noqa: E402
import lab_worker as lw  # noqa: E402

NOW = datetime(2026, 12, 2, 15, 0, tzinfo=timezone.utc)
APP = "lab-app[bot]"
BOARD = 855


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
    def make(self, comments, fail=None):
        c = cfg(slots=2)
        fake = lw.dry_github(c)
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
            with contextlib.redirect_stdout(out):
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
