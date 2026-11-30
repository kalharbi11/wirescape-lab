# SPDX-License-Identifier: GPL-3.0-only
"""Codex worker (task W-6): the pure plan(), the output parsers, and loops with fake GitHub and Codex."""
import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import urllib.error
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import codex_worker as cw  # noqa: E402
import tick  # noqa: E402

NOW = datetime(2026, 11, 25, 15, 0, tzinfo=timezone.utc)  # Wednesday 10:00 ET
OWNER = "owner"
BOARD, LEDGER, CODEX = 855, 856, 857


def cfg(**over) -> dict:
    return cw.make_config({"owner_login": OWNER, "app_slug": "lab-app", **over}, tempfile.gettempdir())


def t(minutes_ago: float) -> str:
    return cw.iso(NOW - timedelta(minutes=minutes_ago))


def body(effort="standard", merge="lead", runner="local", paths="engine/a/**", order=None) -> str:
    lines = [f"paths: {paths}", f"effort: {effort}", f"merge: {merge}", "depends: none", "release: auto",
             f"runner: {runner}"] + ([f"order: {order}"] if order is not None else [])
    return "Do it.\n\n## Task block\n```\n" + "\n".join(lines) + "\n```\n"


def task(n, labels=("status/ready",), author=OWNER, comments=(), **kw) -> dict:
    return {"number": n, "title": f"Task {n}", "labels": list(labels), "author": author, "body": body(**kw),
            "comments": list(comments)}


def board(labels=(), comments=()) -> dict:
    return {"labels": list(labels), "comments": list(comments)}


def run(kind="build", issue=7, claimed=10, renewed=None, expires_in=80, alive=True, **kw) -> dict:
    r = {"id": f"{kind}-{issue}", "kind": kind, "issue": issue if kind == "build" else None,
         "branch": f"task/{issue}-task-{issue}", "paths": ["engine/a/**"], "started_at": t(claimed),
         "claimed_at": t(claimed), "renewed_at": t(renewed if renewed is not None else claimed),
         "claim_expires": t(-expires_in), "pid": 42, "alive": alive}
    r.update(kw)
    return r


def plan(b=None, tasks=(), state=None, codex=None, **cfg_over):
    return cw.plan(b or board(), codex or {"body": ""}, list(tasks), state or {}, cfg(**cfg_over), NOW)


class PlanTest(unittest.TestCase):
    def test_nothing_to_do(self):
        self.assertEqual(plan()["op"], "idle")
        # a runner: any task while Claude is healthy is not Codex's
        self.assertEqual(plan(tasks=[task(5, runner="any")])["op"], "idle")
        self.assertEqual(plan(tasks=[task(5, runner="cloud")])["op"], "idle")
        self.assertEqual(plan(tasks=[task(5, labels=("status/queued",))])["op"], "idle")
        self.assertEqual(plan(tasks=[task(5, author="stranger")])["op"], "idle")

    def test_lead_run_claimed(self):
        a = plan(board(["lead-ready"]), tasks=[task(5)])
        self.assertEqual(a["op"], "lead")
        self.assertTrue(a["body"].startswith(f"Lead claim: codex; {cw.iso(NOW)}; expires {t(-60)}"))
        self.assertIn("Signed: gpt-lead, 2026-11-25", a["body"])

    def test_lead_cap_one_per_hour(self):
        st = {"last_lead_at": t(50)}  # A162: lead_gap_minutes default 60 (was 120)
        a = plan(board(["lead-ready"]), state=st)
        self.assertEqual((a["op"], a["reason"]), ("idle", "lead cap (one per 60 min)"))
        # a task can still go while the lead cap holds
        self.assertEqual(plan(board(["lead-ready"]), tasks=[task(5)], state=st)["op"], "build")
        self.assertEqual(plan(board(["lead-ready"]), state={"last_lead_at": t(121)})["op"], "lead")
        # a live lead claim by someone else is left alone
        other = {"author": OWNER, "body": f"Lead claim: codex; {t(5)}; expires {t(-55)}", "created_at": t(5)}
        self.assertEqual(plan(board(["lead-ready"], [other]))["reason"], "lead claimed elsewhere")

    def test_local_task_claimed(self):
        a = plan(tasks=[task(9, order=300), task(5, order=200), task(4, order=200)])
        self.assertEqual((a["op"], a["issue"]), ("build", 4))
        self.assertEqual(a["branch"], "task/4-task-4")
        m = tick._CLAIM.match(a["body"])  # Tick reads the claim back
        self.assertEqual((m.group(1), m.group(2), m.group(3), m.group(4)),
                         ("codex", cw.iso(NOW), t(-90), "task/4-task-4"))
        self.assertEqual(tick.ts(m.group(3).strip()), NOW + timedelta(minutes=90))

    def test_overflow_only_in_cooldown(self):
        tasks = [task(5, runner="any", effort="light"), task(6, runner="any", effort="standard", paths="x/**")]
        self.assertEqual(plan(tasks=tasks)["op"], "idle")
        a = plan(board(["agents/cooldown"]), tasks=tasks)
        self.assertEqual((a["op"], a["issue"]), ("build", 5))

    def test_heavy_and_architect_never_taken(self):
        tasks = [task(5, effort="heavy"), task(6, merge="architect", paths="tools/lab/**"),
                 task(7, merge="architect"), task(8, runner="any", effort="heavy")]
        self.assertEqual(plan(board(["agents/cooldown"]), tasks=tasks)["op"], "idle")
        self.assertEqual(plan(board(["agents/cooldown", "lead-ready"]), tasks=tasks)["op"], "lead")
        for tk in tasks:
            self.assertIsNone(cw.eligible(tk, ["agents/cooldown"], cfg())[0])

    def test_run_caps(self):
        five = {"history": [t(10), t(100), t(200)]}
        self.assertEqual(plan(tasks=[task(5)], state=five, runs_per_5h=3)["reason"], "5-hour run cap")
        self.assertEqual(plan(tasks=[task(5)], state={"history": [t(10), t(100), t(400)]}, runs_per_5h=3)["op"],
                         "build")
        week = {"history": [t(400 + i) for i in range(5)]}  # all since Monday 00:00 ET
        self.assertEqual(plan(tasks=[task(5)], state=week, runs_per_5h=0, runs_per_week=5)["reason"],
                         "weekly run cap")
        self.assertEqual(plan(tasks=[task(5)], state={"history": [t(60 * 24 * 4)] * 5}, runs_per_week=5)["op"],
                         "build")  # last week's runs do not count
        self.assertEqual(plan(tasks=[task(5)], state={"runs": [run()]})["reason"], "slots full")
        self.assertEqual(plan(board(["agents/paused"]), tasks=[task(5)])["reason"], "agents/paused")

    def test_lapsed_claim_kills_local_run(self):
        a = plan(state={"runs": [run(claimed=100, renewed=20, expires_in=-1)]})
        self.assertEqual(a, {"op": "kill", "run": "build-7", "reason": "claim lapsed"})
        lead = run("lead", claimed=61, expires_in=-1)
        self.assertEqual(plan(state={"runs": [lead]})["op"], "kill")
        released = {"author": OWNER, "body": "Released: Codex claim expired.", "created_at": t(1)}
        a = plan(tasks=[task(7, labels=("status/ready",), comments=[released])], state={"runs": [run()]})
        self.assertEqual(a["reason"], "claim released on GitHub")
        # a live, freshly renewed run is left to work
        self.assertEqual(plan(state={"runs": [run(renewed=5)]})["reason"], "slots full")

    def test_renew_every_15_minutes(self):
        a = plan(state={"runs": [run(claimed=40, renewed=15, expires_in=75)]})
        self.assertEqual((a["op"], a["issue"], a["expires"]), ("renew", 7, t(-90)))
        self.assertTrue(tick._CLAIM.match(a["body"]))
        self.assertEqual(plan(state={"runs": [run(claimed=40, renewed=14)]})["op"], "wait")

    def test_run_time_cap(self):
        # a hung build is stopped once it has run max_run_minutes (default 120), however fresh its claim
        a = plan(state={"runs": [run(claimed=120, renewed=5, expires_in=85)]})
        self.assertEqual(a, {"op": "kill", "run": "build-7", "reason": "run time cap"})
        self.assertEqual(plan(state={"runs": [run(claimed=119, renewed=5, expires_in=85)]})["op"], "wait")
        # no renewal once the claim already reaches the cap
        self.assertEqual(plan(state={"runs": [run(claimed=50, renewed=20, expires_in=70)]})["op"], "wait")
        self.assertEqual(plan(state={"runs": [run(claimed=50, renewed=20, expires_in=69)]})["op"], "renew")
        # 0 turns the cap off
        a = plan(state={"runs": [run(claimed=300, renewed=16, expires_in=74)]}, max_run_minutes=0)
        self.assertEqual(a["op"], "renew")
        # lead runs are bounded by their own claim, not by this cap
        self.assertEqual(plan(state={"runs": [run("lead", claimed=130, expires_in=5)]})["op"], "wait")

    def test_limit_text_sets_cooldown(self):
        out = "\n".join([
            json.dumps({"type": "item.completed", "item": {"type": "agent_message", "text": "rate limit docs"}}),
            json.dumps({"type": "turn.completed", "usage": {"input_tokens": 100, "cached_input_tokens": 40,
                                                            "output_tokens": 7}}),
            "ERROR: You've hit your usage limit. Try again in 2 hours 30 minutes.",
        ])
        a = plan(state={"runs": [run(claimed=30, alive=False, output=out)]})
        self.assertEqual(a["op"], "finish")
        self.assertEqual(a["cooldown_until"], cw.iso(NOW + timedelta(hours=2, minutes=30)))
        line = a["ledger"]
        self.assertEqual((line["kind"], line["role"], line["engine"], line["issue"], line["minutes"]),
                         ("manual", "builder", "codex", 7, 30))
        self.assertEqual(line["tokens"], {"input": 100, "output": 7, "cached": 40})
        # no reset time in the text: now + 5 h
        a = plan(state={"runs": [run(alive=False, output="stderr: rate limit reached")]})
        self.assertEqual(a["cooldown_until"], cw.iso(NOW + timedelta(hours=5)))
        # an agent message that mentions a limit is not a limit
        a = plan(state={"runs": [run(alive=False, output=out.rsplit("\n", 1)[0])]})
        self.assertIsNone(a["cooldown_until"])
        self.assertEqual(a["ledger"]["outcome"], "ended")
        # in cooldown nothing new starts, from local state or the presence line
        self.assertTrue(plan(tasks=[task(5)], state={"cooldown_until": t(-30)})["reason"].startswith("cooldown"))
        codex = {"body": f"last_seen: {t(1)}   state: cooldown until {t(-30)}   slots: 1\nrest"}
        self.assertTrue(plan(tasks=[task(5)], codex=codex)["reason"].startswith("cooldown"))
        self.assertEqual(plan(tasks=[task(5)], state={"cooldown_until": t(1)})["op"], "build")


class ParseTest(unittest.TestCase):
    def test_reset_times(self):
        self.assertEqual(cw.parse_reset("try again in 45m", NOW), NOW + timedelta(minutes=45))
        self.assertEqual(cw.parse_reset("Try again in 1 day, 2 hours", NOW), NOW + timedelta(hours=26))
        self.assertEqual(cw.parse_reset("resets at 2026-11-25T18:00:00Z", NOW),
                         datetime(2026, 11, 25, 18, 0, tzinfo=timezone.utc))
        if cw.ET:  # a time without a zone is New York time
            self.assertEqual(cw.parse_reset("try again at 3:05 PM", NOW),
                             datetime(2026, 11, 25, 20, 5, tzinfo=timezone.utc))
            self.assertEqual(cw.parse_reset("try again at 9 am", NOW),
                             datetime(2026, 11, 26, 14, 0, tzinfo=timezone.utc))
        self.assertIsNone(cw.parse_reset("usage limit", NOW))

    def test_limit_only_in_final_lines(self):
        rx = cfg()["limit_regex"]
        early = "WARN: rate limit, retrying in 2s\n" + "\n".join(f"step {i}" for i in range(25))
        self.assertIsNone(cw.find_limit(early, rx))
        self.assertTrue(cw.find_limit(early + "\nERROR: usage limit; try again in 1h", rx))

    def test_tokens(self):
        self.assertIsNone(cw.parse_tokens("plain text\n"))
        legacy = json.dumps({"msg": {"type": "token_count", "info": {"total_token_usage": {
            "input_tokens": 5, "cached_input_tokens": 1, "output_tokens": 2}}}})
        self.assertEqual(cw.parse_tokens(legacy), {"input": 5, "output": 2, "cached": 1})

    def test_presence_line_read_by_tick(self):
        c = cfg()
        line = cw.presence_line({"runs": [run()]}, c, NOW)
        self.assertRegex(line, r"^last_seen: \S+   state: building #7   slots: 1$")
        self.assertTrue(tick.codex_online(line, NOW, tick.block.load_config()))
        idle = cw.presence_line({}, c, NOW)
        self.assertIn("state: idle", idle)
        cool = cw.presence_line({"cooldown_until": t(-60)}, c, NOW)
        self.assertIn("state: cooldown until", cool)
        self.assertFalse(tick.codex_online(cool, NOW, tick.block.load_config()))

    def test_config_refuses_secrets(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "c.json")
            with open(p, "w") as f:
                json.dump({"token": "x"}, f)
            with self.assertRaises(ValueError):
                cw.load_config(p)


class LoopTest(unittest.TestCase):
    def setUp(self):
        self.cfg = cfg()
        self.now = NOW
        self.gh = cw.FakeGitHub()
        self.gh.add_issue(BOARD, "Board", "board")
        self.gh.add_issue(CODEX, "Codex", "last_seen: x   state: offline   slots: 1\nnotes below")
        self.gh.add_issue(LEDGER, "Ledger")
        self.gh.add_issue(7, "Task 7", body(), ["status/ready"])
        self.runner, self.store, self.logs = cw.FakeRunner(), cw.MemoryStore(), []
        self.w = cw.Worker(self.cfg, lambda: self.gh, self.runner, self.store, clock=lambda: self.now,
                           out=self.logs.append)

    def comments(self, n):
        return [c["body"] for c in self.gh.comments[n]]

    def test_claim_start_renew_finish(self):
        acts = self.w.loop_once()
        self.assertEqual([a["op"] for a in acts], ["build", "wait"])
        self.assertTrue(self.comments(7)[0].startswith("Claimed: builder/codex;"))
        self.assertEqual(self.gh.labels(7), ["status/in-progress"])
        self.assertEqual(self.runner.started[0]["branch"], "task/7-task-7")
        first = self.gh.issues[CODEX]["body"].split("\n")
        self.assertIn("state: building #7", first[0])
        self.assertEqual(first[1], "notes below")
        self.now = NOW + timedelta(minutes=16)
        self.assertEqual([a["op"] for a in self.w.loop_once()], ["renew", "wait"])
        self.assertEqual(len([c for c in self.comments(7) if c.startswith("Claimed:")]), 2)
        self.now = NOW + timedelta(minutes=20)
        rid = self.store.state["runs"][0]["id"]
        self.runner.ended.add(rid)
        self.runner.outputs[rid] = "Error: usage limit reached; try again in 3 hours"
        self.assertEqual([a["op"] for a in self.w.loop_once()], ["finish", "wait"])
        line = json.loads(self.comments(LEDGER)[0].split("\n")[1])
        self.assertEqual((line["issue"], line["minutes"], line["tokens"]), (7, 20, None))
        self.assertEqual(self.store.state["cooldown_until"], cw.iso(self.now + timedelta(hours=3)))
        self.assertIn("state: cooldown until", self.gh.issues[CODEX]["body"])
        self.assertEqual(self.store.state["runs"], [])
        self.assertEqual(self.runner.cleaned, [rid])

    def test_lead_run(self):
        self.gh.issues[BOARD]["labels"] = [{"name": "lead-ready"}]
        acts = self.w.loop_once()
        self.assertEqual(acts[0]["op"], "lead")
        self.assertTrue(self.comments(BOARD)[0].startswith("Lead claim: codex;"))
        self.assertEqual(self.gh.labels(BOARD), [])
        self.assertEqual(self.runner.started[0]["kind"], "lead")
        self.assertIn("state: lead", self.gh.issues[CODEX]["body"])

    def test_startup_kills_lapsed_run(self):
        self.store.save({"runs": [run(claimed=200, renewed=100, expires_in=-10, alive=None)]})
        self.w.startup()
        self.assertEqual(self.runner.killed, ["build-7"])
        acts = self.w.loop_once()
        self.assertEqual(acts[0]["op"], "finish")
        self.assertIn("stopped: claim lapsed", self.comments(LEDGER)[0])

    def test_network_backoff(self):
        self.gh.fail = urllib.error.URLError("offline")
        steps = []
        for _ in range(6):
            steps.append(self.w.loop_once()[0]["minutes"])
        self.assertEqual(steps, [1, 2, 4, 8, 15, 15])
        self.gh.fail = None
        self.now = NOW + timedelta(minutes=20)
        self.assertEqual(self.w.loop_once()[0]["op"], "build")
        self.assertEqual(self.store.state["backoff_step"], 0)
        self.assertFalse(any("Released" in c for c in self.comments(7)))

    def test_start_failure_releases_task(self):
        self.runner.fail_start = "git worktree add failed"
        acts = self.w.loop_once()
        self.assertEqual([a["op"] for a in acts], ["build", "wait"])
        self.assertEqual(acts[1]["reason"], "last start failed")
        self.assertTrue(self.comments(7)[-1].startswith("Released: Codex worker could not start"))
        self.assertEqual(self.gh.labels(7), ["status/ready"])
        self.assertEqual(self.store.state.get("history"), None)

    def test_ledger_waits_for_network(self):
        self.store.save({"runs": [run(alive=None)]})
        self.runner.ended.add("build-7")
        calls = {"n": 0}
        real_post = self.gh.post

        def flaky(path, b=None):
            if path.endswith(f"/{LEDGER}/comments") and calls["n"] == 0:
                calls["n"] += 1
                raise urllib.error.URLError("down")
            return real_post(path, b)
        self.gh.post = flaky
        self.assertEqual(self.w.loop_once()[-1]["op"], "backoff")
        self.assertEqual(len(self.store.state["ledger_queue"]), 1)
        self.now = NOW + timedelta(minutes=2)
        self.w.loop_once()
        self.assertEqual(len(self.comments(LEDGER)), 1)
        self.assertEqual(self.store.state["ledger_queue"], [])


@unittest.skipUnless(shutil.which("git"), "git not installed")
class WorktreeTest(unittest.TestCase):
    """ProcessRunner against a local repo whose origin is a bare repo on disk (no network)."""

    def git(self, *args, cwd=None):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                        "-c", "commit.gpgsign=false", *args], cwd=cwd, check=True, capture_output=True)

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        d = self.tmp.name
        self.origin, self.clone = os.path.join(d, "origin.git"), os.path.join(d, "clone")
        self.git("init", "--bare", "-b", "main", self.origin)
        self.git("init", "-b", "main", self.clone)
        with open(os.path.join(self.clone, "README"), "w") as f:
            f.write("x\n")
        self.git("add", "README", cwd=self.clone)
        self.git("commit", "-m", "init", cwd=self.clone)
        self.git("remote", "add", "origin", self.origin, cwd=self.clone)
        self.git("push", "origin", "main", cwd=self.clone)
        self.cfg = cfg(repo_dir=self.clone, work_dir=os.path.join(d, "work"),
                       codex_command=[sys.executable, "-c", "pass"])
        self.runner = cw.ProcessRunner(self.cfg)

    def tearDown(self):
        self.tmp.cleanup()

    def start(self, minute):
        r = run(alive=None, started_at=t(-minute), branch="task/7-task-7")
        self.runner.start(r)
        self.runner._procs[r["pid"]].wait(timeout=60)
        self.assertFalse(self.runner.alive(r))
        return r

    def worktrees(self):
        out = subprocess.run(["git", "-C", self.clone, "worktree", "list", "--porcelain"],
                             capture_output=True, text=True, check=True).stdout
        return [ln.split(" ", 1)[1] for ln in out.splitlines() if ln.startswith("worktree ")]

    def test_same_branch_twice(self):
        first = self.start(0)
        self.assertTrue(os.path.isdir(first["cwd"]))
        # a stale worktree of the same branch (never cleaned up) does not block the next start
        second = self.start(1)
        self.assertFalse(os.path.exists(first["cwd"]))
        self.assertTrue(os.path.isdir(second["cwd"]))
        # after finish the worktree is gone, and the branch can be built again
        self.runner.cleanup(second)
        self.assertFalse(os.path.exists(second["cwd"]))
        self.assertEqual(len(self.worktrees()), 1)
        third = self.start(2)
        self.runner.cleanup(third)
        self.assertEqual(len(self.worktrees()), 1)


class MainTest(unittest.TestCase):
    def test_once_dry_run(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "c.json")
            with open(p, "w") as f:
                json.dump({}, f)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(cw.main(["--config", p, "--once", "--dry-run"]), 0)
            text = out.getvalue()
            self.assertIn("build #1", text)
            self.assertIn("Claimed: builder/codex", text)
            self.assertFalse(os.path.exists(os.path.join(d, "codex_worker_state.json")))


if __name__ == "__main__":
    unittest.main()
