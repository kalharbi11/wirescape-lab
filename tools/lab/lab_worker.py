# SPDX-License-Identifier: GPL-3.0-only
"""Lab worker core for the Pi and the Windows laptop (0034 §6.5, task V3-17). Python 3.12 stdlib only.

It runs only the assignments Tick wrote. An assignment is the latest claim record on the board,
`Claim: #<n> epoch:<e> holder:<role>/<provider>/<venue> expires:<ISO>`, posted by the lab App (§6.1).
For each one for this venue it starts the provider's CLI (Claude on, Codex off unless enabled) with no
GitHub token in its environment, and records a typed outcome: offline, launch, auth, limit or ok.
There are no run caps (F3, B4): a provider limit is reported as `limit`, nothing more.
`classify` returns `ok` for exit 0 before it reads the tail for auth or limit text (ruling A203).

    python tools/lab/lab_worker.py --venue {pi,windows} --config <file outside the clone> [--once] [--dry-run]

This core writes nothing to GitHub. Outcomes go to the local state file and the log; W4 adds Tick's
side (writing claims, fencing, presence lines) and posts them. `codex_worker.py` is unchanged.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from datetime import datetime, timedelta, timezone
from enum import Enum

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import codex_worker  # noqa: E402
import gh as ghmod  # noqa: E402
import snapshot  # noqa: E402

VENUES = ("pi", "windows")
CLAIM_READ_MAX = 1000
# Failure text of a CLI that is not signed in. Read only from the last lines of a failed run.
AUTH_REGEX = (r"(?i)invalid api key|not logged in|please run /login|authentication[_ ](?:error|failed)"
              r"|unauthori[sz]ed|\b401\b|oauth token (?:has )?expired|credentials? (?:not found|missing|expired)")
SNAPSHOT_KEYS = ("verdict_stuck_minutes", "claim_grace_minutes", "max_fix_rounds", "codex_online_minutes",
                 "design_record_paths")
PROMPTS = {"builder": "build: #{n}", "fixer": "fix: #{n}", "lead": "lead: #{n}", "architect": "architect: #{n}"}
BUILD_ROLES = ("builder", "fixer")  # these run in their own git worktree
_CLAIM = re.compile(r"^Claim:\s*#(\d+)\s+epoch:(\d+)\s+holder:(\S+)(?:\s+expires:(\S+))?\s*$")
_TOKEN_NAMES = ("GH_TOKEN", "GITHUB_TOKEN")
_TOKEN_PREFIXES = ("GH_", "GITHUB_")

iso, ts, slug = codex_worker.iso, codex_worker.ts, codex_worker.slug


class LaunchError(RuntimeError):
    """The model process was not started (provider off, no branch, no worktree)."""


# A strict read reached its cap. The canonical one from gh.py (status 0), so that a cut claim list from
# `gh.get_all` and from this module's own check are handled the same way.
TruncatedRead = ghmod.TruncatedRead
# Sections of a snapshot scan (#1192) that a task or PR identity comes from.
IDENTITY_SECTIONS = ("issues", "prs")


# ---------- config ----------

def make_config(raw: dict, base_dir: str) -> dict:
    lab = block.load_config()
    cfg = {"repo": lab["repo"], "board_issue": lab["board_issue"], "ledger_issue": lab["ledger_issue"],
           "codex_issue": lab["codex_issue"], "never_dispatch_paths": lab["never_dispatch_paths"],
           "poll_seconds": 120, "limit_tail_lines": 20, "repo_dir": ".", "work_dir": None, "state_path": None,
           "app_slug": "", "worker": {}}
    # The keys `snapshot.build` reads from the lab config; a key absent there stays absent here.
    cfg.update({k: lab[k] for k in SNAPSHOT_KEYS if k in lab})
    cfg.update({k: v for k, v in raw.items() if v is not None})
    cfg["work_dir"] = cfg["work_dir"] or os.path.join(base_dir, "lab-worktrees")
    cfg["state_path"] = cfg["state_path"] or os.path.join(base_dir, "lab_worker_state.json")
    cfg["app_login"] = cfg.get("app_login") or (cfg["app_slug"] + "[bot]" if cfg["app_slug"] else None)
    return cfg


def load_config(path: str) -> dict:
    with open(path, encoding="utf-8") as f:
        raw = json.load(f)
    if not isinstance(raw, dict):
        raise ValueError("config must be a JSON object")
    nested = [k for v in raw.values() if isinstance(v, dict) for k in v]
    bad = sorted(k for k in list(raw) + nested if k.lower() in codex_worker.SECRET_KEYS)
    if bad:
        raise ValueError(f"config holds secret keys {bad}: use token_command or private_key_path instead")
    return make_config(raw, os.path.dirname(os.path.abspath(path)))


def _wcfg(cfg: dict) -> dict:
    return cfg.get("worker", {}) or {}


# ---------- assignments ----------

def parse_claim(body: str) -> dict | None:
    """A claim record from the first line of a comment, or None. `holder:none` is a release."""
    m = _CLAIM.match(((body or "").strip().splitlines() or [""])[0].strip())
    if not m:
        return None
    n, epoch, holder, expires = int(m.group(1)), int(m.group(2)), m.group(3), m.group(4)
    if holder == "none":
        return {"item": n, "epoch": epoch, "holder": "none", "role": None, "provider": None, "venue": None,
                "expires": ts(expires), "released": True}
    parts = holder.split("/")
    exp = ts(expires)
    if len(parts) != 3 or not all(parts) or exp is None:
        return None
    role, provider, venue = parts
    return {"item": n, "epoch": epoch, "holder": holder, "role": role, "provider": provider, "venue": venue,
            "expires": exp, "released": False}


def _author(c: dict) -> str:
    return (c.get("user") or {}).get("login") or c.get("author") or ""


def current_claims(comments: list[dict], app_login: str | None) -> tuple[dict[int, dict], list[int]]:
    """({item: latest claim}, [conflicting items]). Only the App's comments count: only Tick writes claims.
    Two records at an item's highest epoch make it a conflict; it is left out and reported."""
    if not app_login:
        return {}, []
    top: dict[int, list[dict]] = {}
    for c in comments:
        if _author(c).lower() != app_login.lower():
            continue
        cl = parse_claim(c.get("body") or "")
        if cl is None:
            continue
        cur = top.get(cl["item"])
        if not cur or cl["epoch"] > cur[0]["epoch"]:
            top[cl["item"]] = [cl]
        elif cl["epoch"] == cur[0]["epoch"]:
            cur.append(cl)
    claims = {n: v[0] for n, v in top.items() if len(v) == 1}
    return claims, sorted(n for n, v in top.items() if len(v) > 1)


def my_assignments(claims: dict[int, dict], venue: str, now: datetime) -> list[dict]:
    return [c for _, c in sorted(claims.items())
            if not c["released"] and c["venue"] == venue and c["expires"] and c["expires"] > now]


def read_claims(gh, cfg: dict, max_items: int = CLAIM_READ_MAX) -> tuple[dict[int, dict], list[int]]:
    """One strict read of the board comments: a read that reaches the cap raises `gh.TruncatedRead`
    instead of truncating (`gh.get_all` raises it itself; the length check covers other clients)."""
    path = f"/repos/{{repo}}/issues/{cfg['board_issue']}/comments"
    items = gh.get_all(path, max_items=max_items + 1)
    if len(items) > max_items:
        raise TruncatedRead(path, max_items)
    return current_claims(items, cfg.get("app_login"))


# ---------- task identity ----------

def scan_failures(snap: dict) -> list[str]:
    """Identity sections that `snapshot.build` reports as failed (`scan`, #1192). Empty when it has none."""
    scan = snap.get("scan") or {}
    return sorted(k for k in scan if k in IDENTITY_SECTIONS)


def find_pr(item: int, snap: dict) -> int | None:
    """The one open trusted PR for an item: the item itself if it is a PR, else the PR that closes it."""
    prs = snap.get("prs", [])
    if any(p["number"] == item for p in prs):
        return item
    hits = [p["number"] for p in prs if p.get("task_issue") == item]
    return hits[0] if len(hits) == 1 else None


def pr_branch(gh, cfg: dict, pr: int) -> str | None:
    """The head branch of an open PR in this repository, or None (closed, from a fork, no ref)."""
    p = gh.get(f"/repos/{{repo}}/pulls/{pr}")
    head = p.get("head") or {}
    if p.get("state") != "open" or (head.get("repo") or {}).get("full_name", "").lower() != cfg["repo"].lower():
        return None
    return head.get("ref") or None


def resolve(gh, cfg: dict, a: dict, snap: dict) -> dict:
    """The assignment with what a start needs: `title` and `branch` for a builder, `pr` and the PR's own
    `branch` for a fixer. One it cannot identify gets `unresolved` (a reason); no branch is ever guessed."""
    n, role = a["item"], a["role"]
    tasks = {t["number"]: t for t in snap.get("tasks", [])}
    out = {**a, "title": tasks[n]["title"]} if n in tasks else dict(a)
    if role == "builder":
        if n not in tasks:
            out["unresolved"] = f"no open task #{n}"
        else:
            out["branch"] = f"task/{n}-{slug(tasks[n]['title'])}"
    elif role == "fixer":
        pr = find_pr(n, snap)
        if pr is None:
            out["unresolved"] = f"no open PR for #{n}"
            return out
        try:
            branch = pr_branch(gh, cfg, pr)
        except ghmod.GitHubError as e:
            if e.status not in (404, 410, 422):
                raise
            branch = None
        if not branch:
            out["unresolved"] = f"PR #{pr} has no branch in {cfg['repo']}"
        else:
            out.update(pr=pr, branch=branch)
    return out


# ---------- adapters ----------

def _split(cmd) -> list[str]:
    argv = list(cmd) if isinstance(cmd, list) else shlex.split(cmd, posix=os.name != "nt")
    if argv:
        argv[0] = shutil.which(argv[0]) or argv[0]  # finds claude.cmd on Windows
    return argv


class ClaudeAdapter:
    name = "claude"

    def __init__(self, cfg: dict):
        self.cfg = cfg
        self.enabled = bool((cfg.get("claude") or {}).get("enabled", True))

    def argv(self, prompt: str, model: str | None) -> list[str]:
        return _split(self.cfg.get("claude_command", "claude -p")) + (["--model", model] if model else []) + [prompt]


class CodexAdapter:
    name = "codex"

    def __init__(self, cfg: dict):
        self.cfg = cfg
        self.enabled = bool((cfg.get("codex") or {}).get("enabled", False))

    def argv(self, prompt: str, model: str | None) -> list[str]:
        cmd = self.cfg.get("codex_command", codex_worker.DEFAULTS["codex_command"])
        argv = codex_worker.codex_argv({"codex_command": cmd}, prompt)
        return argv[:-1] + ["-m", model, prompt] if model else argv


ADAPTERS = {"claude": ClaudeAdapter, "codex": CodexAdapter}


def adapters(cfg: dict) -> dict:
    return {name: cls(cfg) for name, cls in ADAPTERS.items()}


def provider_enabled(provider: str | None, cfg: dict) -> bool:
    cls = ADAPTERS.get(provider or "")
    return bool(cls and cls(cfg).enabled)


# ---------- outcomes ----------

class Outcome(str, Enum):
    OFFLINE = "offline"
    LAUNCH = "launch"
    AUTH = "auth"
    LIMIT = "limit"
    OK = "ok"


def classify(started: bool, exit_code, tail: str, reachable: bool, cfg: dict | None = None,
             enabled: bool = True) -> Outcome:
    """The typed outcome of one assignment (0034 §6.5, A3). Auth and limit text count only in the last
    lines of a run that failed. Any other failure (a non-zero exit with no known text, a run that left
    no exit code) is `launch`: the run produced no result. The exit code goes into the record beside it."""
    cfg = cfg or {}
    if not reachable:
        return Outcome.OFFLINE
    if not started or not enabled:
        return Outcome.LAUNCH
    if exit_code == 0:
        return Outcome.OK
    n = int(cfg.get("limit_tail_lines", 20))
    last = "\n".join((tail or "").splitlines()[-n:])
    if re.search(cfg.get("auth_regex", AUTH_REGEX), last):
        return Outcome.AUTH
    if codex_worker.find_limit(last, cfg.get("limit_regex", codex_worker.DEFAULTS["limit_regex"]), n):
        return Outcome.LIMIT
    return Outcome.LAUNCH


# ---------- the model process ----------

def model_env(environ, cfg: dict) -> dict:
    """The environment for a model process: no GitHub token or any GH_*/GITHUB_* name, and none of the
    names in `worker.strip_env`. Names compare without case (Windows)."""
    strip = {s.upper() for s in _wcfg(cfg).get("strip_env", [])}
    return {k: v for k, v in environ.items()
            if k.upper() not in _TOKEN_NAMES and not k.upper().startswith(_TOKEN_PREFIXES) and k.upper() not in strip}


class Runner(codex_worker.ProcessRunner):
    """`ProcessRunner` with the adapter's argv and a token-free environment. Only `start` differs."""

    def __init__(self, cfg: dict, adapters_by_name: dict | None = None, environ=None):
        super().__init__(cfg)
        self.adapters = adapters_by_name if adapters_by_name is not None else adapters(cfg)
        self.environ = os.environ if environ is None else environ

    def start(self, run: dict) -> None:
        cfg = self.cfg
        ad = self.adapters.get(run.get("provider"))
        if ad is None or not ad.enabled:
            raise LaunchError(f"provider {run.get('provider')} is off")
        os.makedirs(cfg["work_dir"], exist_ok=True)
        stamp = run["started_at"].replace(":", "").replace("-", "")
        if run["kind"] == "build":
            branch = run.get("branch")
            if not branch:
                raise LaunchError(f"no branch for #{run['item']}")
            cwd = os.path.join(cfg["work_dir"], f"{run['item']}-{stamp}")
            codex_worker._git(cfg, "fetch", "origin", "main")
            self._free_branch(branch)
            has_remote = codex_worker._git(cfg, "fetch", "origin", f"{branch}:refs/remotes/origin/{branch}").returncode == 0
            if run.get("role") == "fixer" and not has_remote:
                raise LaunchError(f"branch {branch} of #{run['item']} is not on origin")
            r = codex_worker._git(cfg, "worktree", "add", "-B", branch, cwd,
                                  f"origin/{branch}" if has_remote else "origin/main")
            if r.returncode != 0:
                raise LaunchError("git worktree add failed: " + (r.stderr or "").strip()[:200])
        else:
            cwd = cfg["repo_dir"]
        prompt = run.get("prompt") or PROMPTS.get(run.get("role"), "{n}").format(n=run["item"])
        run["cwd"] = cwd
        run["log"] = os.path.join(cfg["work_dir"], f"{run.get('role') or run['kind']}-{run['item']}-{stamp}.log")
        kw = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt"
              else {"start_new_session": True})
        with open(run["log"], "ab") as log:
            p = subprocess.Popen(ad.argv(prompt, run.get("model")), cwd=cwd, stdout=log, stderr=subprocess.STDOUT,
                                 stdin=subprocess.DEVNULL, env=model_env(self.environ, cfg), **kw)
        self._procs[p.pid] = p
        run["pid"] = p.pid


# ---------- the decision (pure) ----------

def _key(item, epoch) -> str:
    return f"{item}:{epoch}"


def run_record(a: dict, now: datetime, cfg: dict) -> dict:
    role, provider, n = a["role"], a["provider"], a["item"]
    w = _wcfg(cfg)
    model = (w.get("models") or {}).get(role) or (cfg.get(provider) or {}).get("model")
    branch = a.get("branch")  # set by `resolve`: a fixer's comes from its PR, never from a title
    if branch is None and role == "builder" and a.get("title"):
        branch = f"task/{n}-{slug(a['title'])}"
    return {"pr": a.get("pr"), "id": f"{n}-e{a['epoch']}", "item": n, "epoch": a["epoch"], "role": role, "provider": provider,
            "venue": a["venue"], "kind": "build" if role in BUILD_ROLES else role, "model": model,
            "prompt": (w.get("prompts") or PROMPTS).get(role, "{n}").format(n=n), "branch": branch,
            "started_at": iso(now), "claim_expires": iso(a["expires"])}


def plan(state: dict, assignments: list[dict], now: datetime, cfg: dict) -> list[dict]:
    """The actions for one pass. Pure: `state` is not changed. Ended runs finish with a typed outcome;
    a run whose claim is gone (released, expired, another venue) or superseded (a newer epoch) stops;
    then assignments start while slots are free. There is no 5-hour or weekly cap (F3, B4).
    An assignment with `unresolved` never starts: with `hold` (a failed scan) it waits for the next pass,
    otherwise it ends as a `launch` outcome."""
    by_item = {a["item"]: a for a in assignments if a.get("expires") and a["expires"] > now}
    acts, live, done = [], set(), set(state.get("done", []))
    for r in state.get("runs", []):
        key = _key(r["item"], r["epoch"])
        if not r.get("alive"):
            out = classify(bool(r.get("pid", True)), r.get("exit_code"), r.get("tail") or "", True, cfg)
            acts.append({"op": "finish", "run": r["id"], "item": r["item"], "key": key, "outcome": out})
            done.add(key)
            continue
        a = by_item.get(r["item"])
        if a is None:
            acts.append({"op": "stop", "run": r["id"], "item": r["item"], "reason": "claim gone"})
        elif a["epoch"] != r["epoch"]:
            acts.append({"op": "stop", "run": r["id"], "item": r["item"], "reason": "claim superseded"})
        else:
            live.add(r["item"])
    free = int(_wcfg(cfg).get("slots", 1)) - len(live)
    for n, a in sorted(by_item.items()):
        key = _key(n, a["epoch"])
        if n in live or key in done:
            continue
        if a.get("unresolved"):
            if a.get("hold"):
                acts.append({"op": "hold", "item": n, "reason": a["unresolved"]})
            else:
                acts.append({"op": "skip", "item": n, "key": key, "outcome": Outcome.LAUNCH, "reason": a["unresolved"]})
            continue
        if not provider_enabled(a["provider"], cfg):
            acts.append({"op": "skip", "item": n, "key": key, "outcome": Outcome.LAUNCH,
                         "reason": f"provider {a['provider']} is off"})
            continue
        if free <= 0:
            continue
        acts.append({"op": "start", "item": n, "key": key, "run": run_record(a, now, cfg)})
        free -= 1
    return acts


# ---------- state and the loop ----------

def _claim_json(a: dict) -> dict:
    return {**a, "expires": iso(a["expires"]) if a.get("expires") else None}


def _claim_load(a: dict) -> dict:
    return {**a, "expires": ts(a.get("expires"))}


def _describe(a: dict) -> str:
    op = a["op"]
    if op == "finish":
        return f"finish #{a['item']}: {Outcome(a['outcome']).value}"
    if op in ("stop", "skip", "hold"):
        return f"{op} #{a['item']} ({a['reason']})"
    if op == "start":
        return f"start #{a['item']} ({a['run']['role']}/{a['run']['provider']})"
    return op


class Worker:
    """One venue's loop. It reads claims and tasks, plans, runs, and records outcomes locally."""

    def __init__(self, cfg: dict, venue: str, gh_factory, runner, store, clock=None, out=None):
        if venue not in VENUES:
            raise ValueError(f"venue must be one of {VENUES}")
        self.cfg, self.venue, self.gh_factory, self.runner, self.store = cfg, venue, gh_factory, runner, store
        self.clock = clock or (lambda: datetime.now(timezone.utc))
        self.out = out or (lambda text: print(text, flush=True))

    def log(self, text: str) -> None:
        self.out(f"{iso(self.clock())} [{self.venue}] {text}")

    def _refresh(self, st: dict) -> None:
        n = int(self.cfg.get("limit_tail_lines", 20))
        for r in st.setdefault("runs", []):
            r["alive"] = bool(r.get("pid")) and self.runner.alive(r)
            if not r["alive"] and "tail" not in r:
                r["tail"] = "\n".join(self.runner.output(r).splitlines()[-n:])

    def _record(self, st: dict, item, epoch, outcome: Outcome, now: datetime, **extra) -> None:
        line = {"t": iso(now), "venue": self.venue, "item": item, "epoch": epoch,
                "outcome": Outcome(outcome).value, **extra}
        st["outcomes"] = (st.get("outcomes", []) + [line])[-200:]
        self.log(f"outcome #{item}: {line['outcome']}" if item is not None else f"outcome: {line['outcome']}")

    def _read(self, now: datetime) -> tuple[list[dict], list[int]]:
        gh = self.gh_factory()
        claims, conflicts = read_claims(gh, self.cfg)
        for n in conflicts:
            self.log(f"conflict #{n}: two claim records share the latest epoch; skipped")
        mine = my_assignments(claims, self.venue, now)
        if not mine:
            return [], conflicts
        # The task scan is authoritative only when it read every identity section. Otherwise nothing new
        # starts (each assignment is held), and runs still stop by the fresh claims above.
        try:
            snap = snapshot.build(gh, self.cfg, now)
            failed = ", ".join(scan_failures(snap))
            resolved = [resolve(gh, self.cfg, a, snap) for a in mine] if not failed else []
        except Exception as e:  # noqa: BLE001
            # A missing config key or a malformed record (KeyError, TypeError) is a failed scan too.
            if not (isinstance(e, (ghmod.GitHubError, KeyError, TypeError)) or codex_worker._network_error(e)):
                raise
            failed = "truncated read" if isinstance(e, TruncatedRead) else (
                f"HTTP {e.status}" if isinstance(e, ghmod.GitHubError) else type(e).__name__)
        if failed:
            self.log(f"task scan failed ({failed}); no new runs")
            return [{**a, "unresolved": f"task scan failed: {failed}", "hold": True} for a in mine], conflicts
        return resolved, conflicts

    def execute(self, st: dict, a: dict, now: datetime) -> None:
        runs = {r["id"]: r for r in st["runs"]}
        op = a["op"]
        done = st.setdefault("done", [])
        if op == "finish":
            r = runs[a["run"]]
            try:
                self.runner.cleanup(r)
            except Exception as e:  # noqa: BLE001 - a worktree left behind is freed by the next start
                self.log(f"could not remove the worktree of {r['id']} ({type(e).__name__})")
            self._record(st, r["item"], r["epoch"], a["outcome"], now, role=r.get("role"),
                         provider=r.get("provider"), exit_code=r.get("exit_code"))
            st["runs"] = [x for x in st["runs"] if x["id"] != r["id"]]
            done.append(a["key"])
        elif op == "stop":
            r = runs[a["run"]]
            self.runner.kill(r)
            try:
                self.runner.cleanup(r)
            except Exception:  # noqa: BLE001
                pass
            st["runs"] = [x for x in st["runs"] if x["id"] != r["id"]]
            self.log(f"stopped run {r['id']} ({a['reason']})")
        elif op == "skip":
            self._record(st, a["item"], int(a["key"].split(":")[1]), a["outcome"], now, detail=a["reason"])
            done.append(a["key"])
        elif op == "hold":
            pass
        elif op == "start":
            run = dict(a["run"])
            try:
                self.runner.start(run)
            except Exception as e:  # noqa: BLE001 - any start failure is a `launch` outcome
                self._record(st, run["item"], run["epoch"], Outcome.LAUNCH, now, role=run["role"],
                             provider=run["provider"], detail=f"{type(e).__name__}: {str(e)[:150]}")
                done.append(a["key"])
                return
            run["alive"] = True
            st["runs"].append(run)
            self.log(f"started {run['id']}")
        else:
            raise ValueError(f"unknown op {op}")
        st["done"] = done[-500:]

    def loop_once(self) -> list[dict]:
        now, st = self.clock(), self.store.load()
        self._refresh(st)
        cfg = self.cfg
        try:
            assigns, conflicts = self._read(now)
            st["assignments"] = [_claim_json({k: v for k, v in a.items() if k not in ("unresolved", "hold")})
                                 for a in assigns]
            st["conflicts"] = conflicts
            st.pop("offline_since", None)
        except Exception as e:  # noqa: BLE001
            truncated = isinstance(e, TruncatedRead)  # gh.TruncatedRead: GitHub answered, the list is cut
            if not (truncated or codex_worker._network_error(e)):
                raise
            kind = "truncated read" if truncated else (
                f"HTTP {e.status}" if isinstance(e, ghmod.GitHubError) else type(e).__name__)
            self.log(f"could not read claims ({kind}); no new runs")
            if not truncated and not st.get("offline_since"):
                st["offline_since"] = iso(now)
                self._record(st, None, None, Outcome.OFFLINE, now, detail=kind)
            # Keep the last known claims so a run still stops when its claim lapses; start nothing.
            assigns = [_claim_load(a) for a in st.get("assignments", [])]
            cfg = {**cfg, "worker": {**_wcfg(cfg), "slots": 0}}
        acts = plan(st, assigns, now, cfg)
        for a in acts:
            self.execute(st, a, now)
        self.log("; ".join(_describe(a) for a in acts) or "idle")
        self.store.save(st)
        return acts

    def next_sleep(self) -> float:
        return float(self.cfg.get("poll_seconds", 120))


# ---------- dry run ----------

class DryGitHub(codex_worker.FakeGitHub):
    """`FakeGitHub` plus the endpoints `snapshot.fetch` reads, and open PRs."""

    def __init__(self, repo: str = "owner/repo"):
        super().__init__(repo)
        self.prs: dict[int, dict] = {}
        self.statuses: dict[str, list] = {}  # head sha -> commit statuses
        self.pushed: dict[str, str] = {}  # head sha -> committer date
        self.timeline: dict[int, list] = {}  # issue -> timeline events

    def add_pr(self, n, title, body, branch, author="owner", sha=None, fork=False, verdict=None, pushed_at=None):
        sha = sha or f"{n:040x}"
        if verdict:
            self.statuses[sha] = [{"context": "lab/verdict", "state": verdict}]
        if pushed_at:
            self.pushed[sha] = pushed_at
        head_repo = "someone/fork" if fork else self.repo
        self.prs[n] = {"number": n, "title": title, "body": body, "user": {"login": author}, "state": "open",
                       "draft": False, "labels": [], "head": {"ref": branch, "sha": sha, "repo": {"full_name": head_repo}}}

    def add_issue(self, n, title="", body="", labels=(), author="owner", comments=()):
        super().add_issue(n, title, body, labels, author, comments)
        self.issues[n]["updated_at"] = iso(datetime.now(timezone.utc))

    def get(self, path, **params):
        m = re.match(r"^/repos/\{repo\}/pulls/(\d+)$", path)
        if m and int(m.group(1)) in self.prs:
            self._check("GET", path)
            return json.loads(json.dumps(self.prs[int(m.group(1))]))
        if "/git/commits/" in path:
            self._check("GET", path)
            return {"committer": {"date": self.pushed.get(path.rsplit("/", 1)[1]) or iso(datetime.now(timezone.utc))}}
        m = re.match(r"^/repos/\{repo\}/commits/([0-9a-f]+)/status$", path)
        if m:
            self._check("GET", path)
            return {"statuses": json.loads(json.dumps(self.statuses.get(m.group(1), [])))}
        if "/actions/workflows/" in path or "/commits/" in path:
            self._check("GET", path)
            return {"workflow_runs": [], "statuses": []}
        return super().get(path, **params)

    def get_all(self, path, max_items=1000, **params):
        if path == "/repos/{repo}/pulls":
            self._check("GET", path)
            return json.loads(json.dumps(list(self.prs.values())))
        if path.endswith("/timeline"):
            self._check("GET", path)
            return json.loads(json.dumps(self.timeline.get(int(path.split("/")[-2]), [])))
        if re.match(r"^/repos/\{repo\}/pulls/\d+/files$", path):
            self._check("GET", path)
            return []
        return super().get_all(path, max_items=max_items, **params)


def dry_github(cfg: dict) -> DryGitHub:
    fake = DryGitHub(cfg["repo"])
    owner = cfg.get("owner_login") or cfg["repo"].split("/")[0]
    fake.add_issue(cfg["board_issue"], "Board", "board", [], owner)
    fake.add_issue(cfg["codex_issue"], "Codex", "Codex: off", [], owner)
    fake.add_issue(cfg["ledger_issue"], "Ledger", "", [], owner)
    return fake


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Lab worker for the Pi and the Windows laptop (0034 §6.5).")
    ap.add_argument("--venue", required=True, choices=VENUES)
    ap.add_argument("--config", required=True, help="JSON config file outside the clone")
    ap.add_argument("--once", action="store_true", help="run one pass and exit")
    ap.add_argument("--dry-run", action="store_true", help="fake GitHub and runner: no network, nothing started")
    args = ap.parse_args(argv)
    try:
        cfg = load_config(args.config)
    except (OSError, ValueError) as e:
        print(f"config: {e}", file=sys.stderr)
        return 2
    # snapshot.py trusts the owner and the App through these names (not GH_*/GITHUB_*, so the model keeps them).
    owner = cfg.get("owner_login") or cfg["repo"].split("/")[0]
    os.environ.setdefault("OWNER_LOGIN", owner)
    if cfg.get("app_slug"):
        os.environ.setdefault("APP_SLUG", cfg["app_slug"])
    if args.dry_run:
        now = datetime.now(timezone.utc)
        cfg["app_login"] = cfg.get("app_login") or "dry-run[bot]"
        fake = dry_github(cfg)
        fake.add_issue(1, "Dry-run task", "", ["status/in-progress"], os.environ["OWNER_LOGIN"])
        fake.add_comment(cfg["board_issue"], f"Claim: #1 epoch:1 holder:builder/claude/{args.venue} "
                                             f"expires:{iso(now + timedelta(minutes=60))}", cfg["app_login"])
        worker = Worker(cfg, args.venue, lambda: fake, codex_worker.FakeRunner(), codex_worker.MemoryStore())
    else:
        tokens = codex_worker.TokenSource(cfg)
        worker = Worker(cfg, args.venue, lambda: ghmod.GitHub(token=tokens.get(), repo=cfg["repo"]),
                        Runner(cfg), codex_worker.FileStore(cfg["state_path"]))
    if args.once or args.dry_run:
        worker.loop_once()
        if args.dry_run:
            writes = [f"{m} {p}" for m, p, _ in fake.calls if m != "GET"]
            print("  dry-run GitHub writes: " + ("; ".join(writes) if writes else "none"))
        return 0
    try:
        while True:
            worker.loop_once()
            time.sleep(worker.next_sleep())
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
