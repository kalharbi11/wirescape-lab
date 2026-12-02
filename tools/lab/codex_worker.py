# SPDX-License-Identifier: GPL-3.0-only
"""Codex worker for the owner's laptop (proposal 0027 §6-7, task W-6). Python 3.12 stdlib only.

It polls GitHub, keeps the presence line on the Codex issue fresh, claims lead runs and tasks in the
formats of docs/roles/LEAD.md, starts `codex exec` for each, renews build claims, stops runs whose claim
lapsed, and appends one ledger line per run. The decision is the pure `plan(...)`; everything else is I/O.

    python tools/lab/codex_worker.py --config <file outside the clone> [--once] [--dry-run]

The token lives in memory only. It is never printed, logged or written to disk, and the config file may
not hold it (use `token_command`, or `app_id` + `private_key_path`, a key file the owner keeps).
Heavy and `merge: architect` tasks are never taken.
"""
import argparse
import base64
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.parse
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import ledger  # noqa: E402

try:
    from zoneinfo import ZoneInfo
    ET = ZoneInfo("America/New_York")
except Exception:  # Windows without the tzdata package: times are shown in UTC instead
    ET = None

DEFAULTS = {
    "slots": 1, "runs_per_5h": 3, "runs_per_week": 30,  # a cap of 0 is off
    "poll_seconds": 120, "heartbeat_seconds": 300, "claim_minutes": 90,
    "lead_claim_minutes": 60, "lead_gap_minutes": 60, "renew_minutes": 15,
    "start_retry_minutes": 15, "default_cooldown_hours": 5,
    "max_run_minutes": 120,  # builds only; lead runs end with their 60-minute claim. 0 is off
    "limit_tail_lines": 20,  # a limit counts only in the last lines of the output (the final error)
    "codex_command": "codex exec --json",
    "limit_regex": r"(?i)try again in|usage limit|rate limit",
    "repo_dir": ".", "work_dir": None, "state_path": None,
    "owner_login": None, "app_slug": "", "model": None,
    "app_id": None, "private_key_path": None, "installation_id": None, "token_command": None,
}
# Keys that would put a secret in the config file. The worker refuses to start with any of them.
SECRET_KEYS = {"token", "github_token", "gh_token", "private_key", "pem", "jwt", "password", "secret"}
BACKOFF_MINUTES = (1, 2, 4, 8, 15)
SIGN = "gpt-lead"
_CLAIM = re.compile(r"^Claimed:\s*builder/(\w+);\s*([^;]+);\s*expires\s+([^;\s]+)")
_LEAD_CLAIM = re.compile(r"^Lead claim:\s*(\w+);\s*([^;]+);\s*expires\s+(\S+)")


# ---------- time ----------

def iso(dt: datetime) -> str:
    return dt.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def ts(value) -> datetime | None:
    if not value or not isinstance(value, str):
        return None
    try:
        dt = datetime.fromisoformat(value.strip().replace("Z", "+00:00"))
    except ValueError:
        return None
    return dt if dt.tzinfo else dt.replace(tzinfo=timezone.utc)


def local(dt: datetime) -> datetime:
    return dt.astimezone(ET) if ET else dt.astimezone(timezone.utc)


def local_iso(dt: datetime) -> str:
    """ISO time with offset, New York time when the zone data is there."""
    return local(dt).replace(microsecond=0).isoformat()


def et_date(dt: datetime) -> str:
    return (dt.astimezone(ET) if ET else dt.astimezone(timezone.utc) - timedelta(hours=5)).date().isoformat()


def week_start(now: datetime) -> datetime:
    d = local(now)
    return (d - timedelta(days=d.weekday())).replace(hour=0, minute=0, second=0, microsecond=0)


def slug(title: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", (title or "").lower())[:40].strip("-") or "task"


def signed(body: str, now: datetime) -> str:
    return f"{body}\n\nSigned: {SIGN}, {et_date(now)}"


# ---------- config ----------

def load_config(path: str) -> dict:
    with open(path, encoding="utf-8") as f:
        raw = json.load(f)
    if not isinstance(raw, dict):
        raise ValueError("config must be a JSON object")
    bad = sorted(k for k in raw if k.lower() in SECRET_KEYS)
    if bad:
        raise ValueError(f"config holds secret keys {bad}: use token_command or private_key_path instead")
    return make_config(raw, os.path.dirname(os.path.abspath(path)))


def make_config(raw: dict, base_dir: str) -> dict:
    lab = block.load_config()
    cfg = dict(DEFAULTS)
    cfg.update({"repo": lab["repo"], "board_issue": lab["board_issue"], "ledger_issue": lab["ledger_issue"],
                "codex_issue": lab["codex_issue"], "never_dispatch_paths": lab["never_dispatch_paths"]})
    cfg.update({k: v for k, v in raw.items() if v is not None})
    cfg["work_dir"] = cfg["work_dir"] or os.path.join(base_dir, "codex-worktrees")
    cfg["state_path"] = cfg["state_path"] or os.path.join(base_dir, "codex_worker_state.json")
    owner = cfg["owner_login"] or cfg["repo"].split("/")[0]
    cfg["trusted_logins"] = sorted({x.lower() for x in (owner, cfg["app_slug"] + "[bot]" if cfg["app_slug"] else "")
                                    if x})
    return cfg


# ---------- reading Codex output ----------

def _events(output: str):
    for line in (output or "").splitlines():
        s = line.strip()
        if not s:
            continue
        try:
            ev = json.loads(s)
        except ValueError:
            yield None, s
            continue
        yield (ev, s) if isinstance(ev, dict) else (None, s)


def _strings(obj) -> list[str]:
    if isinstance(obj, str):
        return [obj]
    if isinstance(obj, dict):
        return [s for v in obj.values() for s in _strings(v)]
    if isinstance(obj, list):
        return [s for v in obj for s in _strings(v)]
    return []


def _is_error_event(ev: dict) -> bool:
    kinds = [ev.get("type"), (ev.get("msg") or {}).get("type") if isinstance(ev.get("msg"), dict) else None]
    return any(isinstance(k, str) and ("error" in k.lower() or "fail" in k.lower()) for k in kinds)


def find_limit(output: str, regex: str, tail: int = 20) -> str | None:
    """The limit text, read from plain (stderr) lines and from JSON error/failure events only, so an agent
    message that merely talks about a rate limit is not taken for one. Only the last `tail` lines count,
    so a transient "rate limit, retrying" warning earlier in a run that went on does not start a cooldown."""
    rx = re.compile(regex)
    events = list(_events(output))
    for ev, line in events[-tail:] if tail else events:
        text = line if ev is None else (" ".join(_strings(ev)) if _is_error_event(ev) else "")
        if text and rx.search(text):
            return text[:300]
    return None


_UNITS = {"d": 86400, "h": 3600, "m": 60, "s": 1}
_IN = re.compile(r"(?i)\b(?:try again|resets?|available)\s+in\s+((?:[\d.]+\s*[a-z]+[\s,]*(?:and\s+)?)+)")
_PART = re.compile(r"(?i)([\d.]+)\s*(days?|d|hours?|hrs?|h|minutes?|mins?|m|seconds?|secs?|s)\b")
_ISO = re.compile(r"\d{4}-\d{2}-\d{2}[T ]\d{2}:\d{2}(?::\d{2})?(?:\.\d+)?(?:Z|[+-]\d{2}:?\d{2})?")
_AT = re.compile(r"(?i)\b(?:try again|resets?|available)\s+at\s+(\d{1,2})(?::(\d{2}))?\s*([ap])?\.?m?\b")


def parse_reset(text: str, now: datetime) -> datetime | None:
    """The reset time in a limit text, or None. A time without a zone is New York time (0027 §8)."""
    text = text or ""
    m = _ISO.search(text)
    if m:
        dt = ts(m.group(0).replace(" ", "T"))
        if dt and not re.search(r"(Z|[+-]\d{2}:?\d{2})$", m.group(0)) and ET:
            dt = dt.replace(tzinfo=ET)
        if dt and dt > now:
            return dt
    m = _IN.search(text)
    if m:
        secs = sum(float(n) * _UNITS[u[0].lower()] for n, u in _PART.findall(m.group(1)))
        if secs > 0:
            return now + timedelta(seconds=secs)
    m = _AT.search(text)
    if m:
        hour, minute, ampm = int(m.group(1)), int(m.group(2) or 0), (m.group(3) or "").lower()
        if ampm == "p" and hour < 12:
            hour += 12
        elif ampm == "a" and hour == 12:
            hour = 0
        if hour < 24 and minute < 60:
            base = local(now)
            dt = base.replace(hour=hour, minute=minute, second=0, microsecond=0)
            if dt <= base:
                dt += timedelta(days=1)
            return dt
    return None


def parse_tokens(output: str) -> dict | None:
    """Token use from `codex exec --json`: the sum of `turn.completed` usage, else the last
    `total_token_usage`, else None."""
    summed, seen, total = {"input": 0, "output": 0, "cached": 0}, False, None

    def conv(u: dict) -> dict:
        n = lambda k: int(u.get(k) or 0) if isinstance(u.get(k), (int, float)) else 0  # noqa: E731
        return {"input": n("input_tokens"), "output": n("output_tokens"), "cached": n("cached_input_tokens")}

    def find(obj, key):
        if isinstance(obj, dict):
            if isinstance(obj.get(key), dict):
                return obj[key]
            for v in obj.values():
                r = find(v, key)
                if r is not None:
                    return r
        return None

    for ev, _ in _events(output):
        if ev is None:
            continue
        if ev.get("type") == "turn.completed" and isinstance(ev.get("usage"), dict):
            for k, v in conv(ev["usage"]).items():
                summed[k] += v
            seen = True
            continue
        tu = find(ev, "total_token_usage")
        if tu is not None:
            total = conv(tu)
    return summed if seen else total


# ---------- the decision (pure) ----------

def _trusted(login, cfg) -> bool:
    return bool(login) and login.lower() in cfg["trusted_logins"]


def presence_state(local_state: dict, now: datetime) -> str:
    cd = ts(local_state.get("cooldown_until"))
    if cd and cd > now:
        return f"cooldown until {local_iso(cd)}"
    runs = [r for r in local_state.get("runs", []) if r.get("alive")]
    builds = [r for r in runs if r["kind"] == "build"]
    if builds:
        return "building " + ", ".join(f"#{r['issue']}" for r in builds)
    return "lead" if runs else "idle"


def presence_line(local_state: dict, cfg: dict, now: datetime, state: str | None = None) -> str:
    return (f"last_seen: {local_iso(now)}   state: {state or presence_state(local_state, now)}"
            f"   slots: {cfg['slots']}")


def claim_body(n: int, branch: str, now: datetime, cfg: dict) -> tuple[str, str]:
    expires = iso(now + timedelta(minutes=cfg["claim_minutes"]))
    return signed(f"Claimed: builder/codex; {iso(now)}; expires {expires}; branch: {branch}", now), expires


def eligible(task: dict, board_labels, cfg: dict) -> tuple[block.Block | None, str]:
    """(block, "") when Codex may build the task (0027 §6 table), else (None, reason)."""
    if not _trusted(task.get("author"), cfg):
        return None, "untrusted author"
    if "status/ready" not in task.get("labels", []):
        return None, "not ready"
    b, errors = block.parse_block(task.get("body") or "")
    if b is None:
        return None, "bad block: " + "; ".join(errors)[:80]
    if b.effort == "heavy":
        return None, "heavy"
    if b.merge == "architect":
        return None, "merge: architect"
    if block.touches(b.paths, cfg["never_dispatch_paths"]):
        return None, "workflow files"
    if b.runner == "local":
        return b, ""
    if b.runner == "any":
        return (b, "") if "agents/cooldown" in board_labels else (None, "runner any: Claude is healthy")
    return None, "runner cloud"


def _starts(local_state: dict, since: datetime) -> int:
    return sum(1 for t in local_state.get("history", []) if (x := ts(t)) and x >= since)


def _released_after(task: dict | None, since: str | None, cfg: dict) -> bool:
    t0 = ts(since)
    return bool(task and t0) and any(
        _trusted(c.get("author"), cfg) and (c.get("body") or "").startswith("Released:")
        and (ts(c.get("created_at")) or t0) > t0 for c in task.get("comments", []))


def finish_action(run: dict, cfg: dict, now: datetime) -> dict:
    output = run.get("output") or ""
    limit = find_limit(output, cfg["limit_regex"], cfg["limit_tail_lines"])
    until = None
    if limit:
        until = parse_reset(limit, now) or now + timedelta(hours=cfg["default_cooldown_hours"])
    started = ts(run.get("started_at")) or now
    if run.get("killed"):
        outcome = f"stopped: {run['killed']}"
    elif limit:
        outcome = f"Codex limit; cooldown until {iso(until)}"
    else:
        code = run.get("exit_code")
        outcome = "ended" if code is None else f"exit {code}"
    line = {"t": iso(now), "kind": "manual", "run": str(run["id"]),
            "role": "lead" if run["kind"] == "lead" else "builder",
            "engine": "codex", "model": cfg.get("model"), "issue": run.get("issue"), "pr": None,
            "minutes": round((now - started).total_seconds() / 60), "tokens": parse_tokens(output),
            "limits": None, "outcome": outcome}
    return {"op": "finish", "run": run["id"], "ledger": line, "cooldown_until": iso(until) if until else None,
            "limit_text": limit}


def plan(board: dict, codex_issue: dict, tasks: list[dict], local_state: dict, cfg: dict, now: datetime) -> dict:
    """One next action. `board` = {"labels", "comments"}; `codex_issue` = {"body"}; `tasks` = open task
    issues {"number", "title", "labels", "author", "body", "comments"}; `local_state` = the worker's state,
    each run carrying `alive` (and `output` once ended). Order: finish, stop, renew, wait, lead, build."""
    runs = local_state.get("runs", [])
    by_n = {t["number"]: t for t in tasks}
    for r in runs:
        if not r.get("alive"):
            return finish_action(r, cfg, now)
    for r in runs:
        exp = ts(r.get("claim_expires"))
        if exp is None or now >= exp:
            return {"op": "kill", "run": r["id"], "reason": "claim lapsed"}
        if r["kind"] == "build" and _released_after(by_n.get(r.get("issue")), r.get("claimed_at"), cfg):
            return {"op": "kill", "run": r["id"], "reason": "claim released on GitHub"}
    cap = timedelta(minutes=cfg["max_run_minutes"]) if cfg["max_run_minutes"] else None
    for r in runs:
        started = ts(r.get("started_at")) or ts(r.get("claimed_at"))
        if r["kind"] == "build" and cap and started and now - started >= cap:
            return {"op": "kill", "run": r["id"], "reason": "run time cap"}
    for r in runs:
        renewed = ts(r.get("renewed_at")) or ts(r.get("claimed_at")) or now
        started, exp = ts(r.get("started_at")) or ts(r.get("claimed_at")), ts(r.get("claim_expires"))
        if cap and started and exp and exp >= started + cap:
            continue  # the claim already lasts until the run time cap: no more renewals
        if r["kind"] == "build" and now - renewed >= timedelta(minutes=cfg["renew_minutes"]):
            body, expires = claim_body(r["issue"], r["branch"], now, cfg)
            return {"op": "renew", "run": r["id"], "issue": r["issue"], "body": body, "expires": expires}
    labels = set(board.get("labels", []))

    def wait(reason):
        return {"op": "wait", "reason": reason}

    if len(runs) >= cfg["slots"]:
        return wait("slots full")
    if "agents/paused" in labels:
        return wait("agents/paused")
    cd = ts(local_state.get("cooldown_until"))
    if cd and cd > now:
        return wait(f"cooldown until {iso(cd)}")
    m = re.search(r"cooldown until\s+(\S+)", ((codex_issue or {}).get("body") or "").split("\n", 1)[0])
    if m and (t := ts(m.group(1))) and t > now:
        return wait(f"cooldown until {iso(t)} (presence line)")
    bo = ts(local_state.get("backoff_until"))
    if bo and bo > now:
        return wait(f"network back-off until {iso(bo)}")
    sf = ts(local_state.get("start_failed_at"))
    if sf and now - sf < timedelta(minutes=cfg["start_retry_minutes"]):
        return wait("last start failed")
    if cfg["runs_per_5h"] and _starts(local_state, now - timedelta(hours=5)) >= cfg["runs_per_5h"]:
        return wait("5-hour run cap")
    if cfg["runs_per_week"] and _starts(local_state, week_start(now)) >= cfg["runs_per_week"]:
        return wait("weekly run cap")
    note = ""
    if "lead-ready" in labels:
        last = ts(local_state.get("last_lead_at"))
        live = any(_trusted(c.get("author"), cfg) and (mm := _LEAD_CLAIM.match(c.get("body") or ""))
                   and (t := ts(mm.group(3))) and t > now for c in board.get("comments", []))
        if live:
            note = "lead claimed elsewhere"
        elif last and now - last < timedelta(minutes=cfg["lead_gap_minutes"]):
            note = f"lead cap (one per {cfg['lead_gap_minutes']} min)"
        else:
            expires = iso(now + timedelta(minutes=cfg["lead_claim_minutes"]))
            return {"op": "lead", "body": signed(f"Lead claim: codex; {iso(now)}; expires {expires}", now),
                    "expires": expires}
    busy = [r.get("paths") or [] for r in runs]
    cands = []
    for t in tasks:
        if any(r.get("issue") == t["number"] for r in runs):
            continue
        b, _ = eligible(t, labels, cfg)
        if b and not any(block.paths_overlap(b.paths, p) for p in busy):
            cands.append((b.order, t["number"], t, b))
    if cands:
        _, n, t, b = min(cands, key=lambda c: (c[0], c[1]))
        branch = f"task/{n}-{slug(t.get('title', ''))}"
        body, expires = claim_body(n, branch, now, cfg)
        return {"op": "build", "issue": n, "branch": branch, "paths": b.paths, "body": body, "expires": expires}
    return {"op": "idle", "reason": note or "nothing to do"}


# ---------- processes ----------

def codex_argv(cfg: dict, prompt: str) -> list[str]:
    cmd = cfg["codex_command"]
    argv = list(cmd) if isinstance(cmd, list) else shlex.split(cmd, posix=os.name != "nt")
    if argv:
        argv[0] = shutil.which(argv[0]) or argv[0]  # finds codex.cmd on Windows
    return argv + [prompt]


def _git(cfg, *args) -> subprocess.CompletedProcess:
    return subprocess.run(["git", "-C", cfg["repo_dir"], *args], capture_output=True, text=True, timeout=300)


class ProcessRunner:
    """Starts `codex exec` (each build in a fresh git worktree) and tracks it by pid."""

    def __init__(self, cfg: dict):
        self.cfg, self._procs = cfg, {}

    def _ours(self, path: str) -> bool:
        """True when `path` lies under work_dir (only the worker's own worktrees are ever removed)."""
        norm = lambda p: os.path.normcase(os.path.realpath(p))  # noqa: E731
        try:
            return os.path.commonpath([norm(path), norm(self.cfg["work_dir"])]) == norm(self.cfg["work_dir"])
        except ValueError:  # different drives on Windows
            return False

    def _free_branch(self, branch: str) -> None:
        """Prune lost worktrees and remove any of ours that still has `branch` checked out. The remote
        branch is the source of truth, as for a Claude builder."""
        _git(self.cfg, "worktree", "prune")
        out = _git(self.cfg, "worktree", "list", "--porcelain").stdout or ""
        for entry in out.split("\n\n"):
            fields = dict(ln.split(" ", 1) for ln in entry.splitlines() if " " in ln)
            if fields.get("branch") == f"refs/heads/{branch}" and self._ours(fields.get("worktree", "")):
                _git(self.cfg, "worktree", "remove", "--force", fields["worktree"])
        _git(self.cfg, "worktree", "prune")

    def cleanup(self, run: dict) -> None:
        """Remove a build's worktree once the run has ended and its output was read."""
        cwd = run.get("cwd")
        if run.get("kind") == "build" and cwd and self._ours(cwd):
            _git(self.cfg, "worktree", "remove", "--force", cwd)
            _git(self.cfg, "worktree", "prune")

    def start(self, run: dict) -> None:
        cfg = self.cfg
        os.makedirs(cfg["work_dir"], exist_ok=True)
        stamp = run["started_at"].replace(":", "").replace("-", "")
        if run["kind"] == "build":
            cwd = os.path.join(cfg["work_dir"], f"{run['issue']}-{stamp}")
            _git(cfg, "fetch", "origin", "main")
            branch = run["branch"]
            self._free_branch(branch)
            has_remote = _git(cfg, "fetch", "origin", f"{branch}:refs/remotes/origin/{branch}").returncode == 0
            r = _git(cfg, "worktree", "add", "-B", branch, cwd, f"origin/{branch}" if has_remote else "origin/main")
            if r.returncode != 0:
                raise RuntimeError("git worktree add failed: " + (r.stderr or "").strip()[:200])
            prompt = f"build: #{run['issue']}"
        else:
            cwd, prompt = cfg["repo_dir"], "lead:run"
        run["cwd"] = cwd
        run["log"] = os.path.join(cfg["work_dir"], f"{run['kind']}-{run.get('issue') or 'board'}-{stamp}.log")
        kw = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt"
              else {"start_new_session": True})
        with open(run["log"], "ab") as log:
            p = subprocess.Popen(codex_argv(cfg, prompt), cwd=cwd, stdout=log, stderr=subprocess.STDOUT,
                                 stdin=subprocess.DEVNULL, **kw)
        self._procs[p.pid] = p
        run["pid"] = p.pid

    def alive(self, run: dict) -> bool:
        pid = run.get("pid")
        p = self._procs.get(pid)
        if p is not None:
            if p.poll() is None:
                return True
            run["exit_code"] = p.returncode
            return False
        if not pid:
            return False
        if os.name == "nt":
            out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH"], capture_output=True, text=True)
            return str(pid) in out.stdout
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return False
        except PermissionError:
            return True
        return True

    def kill(self, run: dict) -> None:
        pid = run.get("pid")
        if not pid:
            return
        if os.name == "nt":
            subprocess.run(["taskkill", "/PID", str(pid), "/T", "/F"], capture_output=True)
        else:
            import signal
            try:
                os.killpg(pid, signal.SIGTERM)
            except (ProcessLookupError, PermissionError):
                try:
                    os.kill(pid, signal.SIGTERM)
                except (ProcessLookupError, PermissionError):
                    pass
        p = self._procs.get(pid)
        if p is not None:
            try:
                p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                p.kill()

    def output(self, run: dict) -> str:
        try:
            with open(run.get("log") or "", "rb") as f:
                f.seek(0, os.SEEK_END)
                f.seek(max(0, f.tell() - 4_000_000))
                return f.read().decode("utf-8", "replace")
        except OSError:
            return ""


class FakeRunner:
    """Starts nothing. Tests set `ended[run_id]` (and `outputs`) to end a run."""

    def __init__(self):
        self.started, self.killed, self.ended, self.outputs, self.cleaned = [], [], set(), {}, []
        self.fail_start = None

    def cleanup(self, run: dict) -> None:
        self.cleaned.append(run["id"])

    def start(self, run: dict) -> None:
        if self.fail_start:
            raise RuntimeError(self.fail_start)
        run["pid"] = 1000 + len(self.started)
        self.started.append(dict(run))

    def alive(self, run: dict) -> bool:
        return run["id"] not in self.ended and run["id"] not in self.killed

    def kill(self, run: dict) -> None:
        self.killed.append(run["id"])

    def output(self, run: dict) -> str:
        return self.outputs.get(run["id"], "")


# ---------- GitHub token ----------

def _b64(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


class TokenSource:
    """An installation token from `token_command`, or from the App key signed with `openssl`. In memory only."""

    def __init__(self, cfg: dict, run=subprocess.run, clock=time.time):
        self.cfg, self._run, self._clock = cfg, run, clock
        self._token, self._until = None, 0.0

    def __repr__(self) -> str:
        return "TokenSource()"

    def get(self) -> str:
        if self._token and self._clock() < self._until:
            return self._token
        if self.cfg.get("token_command"):
            cmd = self.cfg["token_command"]
            argv = list(cmd) if isinstance(cmd, list) else shlex.split(cmd, posix=os.name != "nt")
            r = self._run(argv, capture_output=True, text=True, timeout=60)
            if r.returncode != 0 or not (r.stdout or "").strip():
                raise RuntimeError(f"token_command failed (exit {r.returncode})")  # never echo its output
            self._token, self._until = r.stdout.strip(), self._clock() + 30 * 60
            return self._token
        if not (self.cfg.get("app_id") and self.cfg.get("private_key_path")):
            raise RuntimeError("config needs token_command, or app_id and private_key_path")
        jwt = self._jwt()
        app = ghmod.GitHub(token=jwt, repo=self.cfg["repo"])
        inst = self.cfg.get("installation_id") or app.get("/repos/{repo}/installation")["id"]
        self._token = app.post(f"/app/installations/{inst}/access_tokens")["token"]
        self._until = self._clock() + 50 * 60
        return self._token

    def _jwt(self) -> str:
        now = int(self._clock())
        head = _b64(json.dumps({"alg": "RS256", "typ": "JWT"}).encode())
        body = _b64(json.dumps({"iat": now - 60, "exp": now + 540, "iss": str(self.cfg["app_id"])}).encode())
        signing = f"{head}.{body}".encode()
        r = self._run(["openssl", "dgst", "-sha256", "-sign", self.cfg["private_key_path"]],
                      input=signing, capture_output=True, timeout=60)
        if r.returncode != 0 or not r.stdout:
            raise RuntimeError("openssl could not sign the App JWT")
        return f"{head}.{body}.{_b64(r.stdout)}"


# ---------- fakes for --dry-run and tests ----------

class FakeGitHub:
    """In-memory GitHub with the few endpoints the worker uses. `fail` raises a network error."""

    def __init__(self, repo: str = "owner/repo"):
        self.repo, self.issues, self.comments, self.calls, self.fail = repo, {}, {}, [], None
        self._id = 0

    def add_issue(self, n, title="", body="", labels=(), author="owner", comments=()):
        self.issues[n] = {"number": n, "title": title, "body": body, "user": {"login": author},
                          "labels": [{"name": lb} for lb in labels]}
        self.comments[n] = []
        for c in comments:
            self.add_comment(n, c["body"], c.get("author", author), c.get("created_at"))

    def add_comment(self, n, body, author="owner", created_at=None):
        self._id += 1
        self.comments.setdefault(n, []).append({"id": self._id, "body": body, "user": {"login": author},
                                                "created_at": created_at or iso(datetime.now(timezone.utc))})

    def labels(self, n) -> list[str]:
        return [lb["name"] for lb in self.issues[n]["labels"]]

    def _n(self, path):
        m = re.match(r"^/repos/\{repo\}/issues/(\d+)", path)
        return int(m.group(1)) if m else None

    def _check(self, method, path, body=None):
        self.calls.append((method, path, body))
        if self.fail:
            raise self.fail

    def get(self, path, **params):
        self._check("GET", path)
        n = self._n(path)
        if n is not None and path.endswith(f"/issues/{n}"):
            return json.loads(json.dumps(self.issues[n]))
        raise ghmod.GitHubError(404, "not found", "GET", path)

    def get_all(self, path, max_items=1000, **params):
        self._check("GET", path)
        n = self._n(path)
        if n is not None and path.endswith("/comments"):
            return json.loads(json.dumps(self.comments.get(n, [])))
        if path == "/repos/{repo}/issues":
            want = [x for x in (params.get("labels") or "").split(",") if x]
            return [json.loads(json.dumps(i)) for i in self.issues.values()
                    if all(w in [lb["name"] for lb in i["labels"]] for w in want)]
        raise ghmod.GitHubError(404, "not found", "GET", path)

    def post(self, path, body=None):
        self._check("POST", path, body)
        n = self._n(path)
        if path.endswith("/comments"):
            self.add_comment(n, body["body"], "worker")
        elif path.endswith("/labels"):
            for lb in body["labels"]:
                if lb not in self.labels(n):
                    self.issues[n]["labels"].append({"name": lb})
        return {}

    def patch(self, path, body=None):
        self._check("PATCH", path, body)
        self.issues[self._n(path)].update(body)
        return {}

    def delete(self, path):
        self._check("DELETE", path)
        n, name = self._n(path), urllib.parse.unquote(path.rsplit("/", 1)[1])
        if name not in self.labels(n):
            raise ghmod.GitHubError(404, "label not found", "DELETE", path)
        self.issues[n]["labels"] = [lb for lb in self.issues[n]["labels"] if lb["name"] != name]


class MemoryStore:
    def __init__(self, state=None):
        self.state = state or {}

    def load(self) -> dict:
        return json.loads(json.dumps(self.state))

    def save(self, state: dict) -> None:
        self.state = json.loads(json.dumps(state))


class FileStore:
    """The worker's state as JSON next to the config. It never holds a token."""

    def __init__(self, path: str):
        self.path = path

    def load(self) -> dict:
        try:
            with open(self.path, encoding="utf-8") as f:
                st = json.load(f)
            return st if isinstance(st, dict) else {}
        except (OSError, ValueError):
            return {}

    def save(self, state: dict) -> None:
        clean = {**state, "runs": [{k: v for k, v in r.items() if k not in ("output", "alive")}
                                   for r in state.get("runs", [])]}
        tmp = self.path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(clean, f, indent=1, sort_keys=True)
        os.replace(tmp, self.path)


# ---------- the loop ----------

NETWORK_ERRORS = (urllib.error.URLError, OSError, TimeoutError)


def _network_error(e: Exception) -> bool:
    if isinstance(e, ghmod.GitHubError):
        return e.status in (403, 429) or e.status >= 500
    return isinstance(e, NETWORK_ERRORS)


class Worker:
    def __init__(self, cfg: dict, gh_factory, runner, store, clock=None, out=None):
        self.cfg, self.gh_factory, self.runner, self.store = cfg, gh_factory, runner, store
        self.clock = clock or (lambda: datetime.now(timezone.utc))
        self.out = out or (lambda text: print(text, flush=True))

    def log(self, text: str) -> None:
        self.out(f"{iso(self.clock())} {text}")

    def _refresh(self, st: dict) -> None:
        for r in st.setdefault("runs", []):
            r["alive"] = bool(r.get("pid")) and self.runner.alive(r)
            if not r["alive"] and "output" not in r:
                r["output"] = self.runner.output(r)

    def startup(self) -> None:
        """Stop any local run whose claim has lapsed (the laptop slept, or the worker was down)."""
        st, now = self.store.load(), self.clock()
        self._refresh(st)
        for r in st["runs"]:
            exp = ts(r.get("claim_expires"))
            if r["alive"] and (exp is None or now >= exp):
                self._kill(r, "claim lapsed")
        self.store.save(st)

    def _kill(self, r: dict, reason: str) -> None:
        self.runner.kill(r)
        r.update(alive=False, killed=reason, output=self.runner.output(r))
        self.log(f"stopped run {r['id']} ({reason})")

    def _read(self, gh, st: dict, now: datetime):
        c, repo = self.cfg, "/repos/{repo}/issues"
        codex = gh.get(f"{repo}/{c['codex_issue']}")
        self._heartbeat(gh, codex, st, now)
        board = gh.get(f"{repo}/{c['board_issue']}")
        since = iso(now - timedelta(hours=6))
        bcomments = [_comment(x) for x in gh.get_all(f"{repo}/{c['board_issue']}/comments", since=since)]
        special = {c["board_issue"], c["ledger_issue"], c["codex_issue"]}
        tasks = {}
        for raw in gh.get_all(repo, state="open", labels="status/ready"):
            if "pull_request" not in raw and raw["number"] not in special:
                tasks[raw["number"]] = _task(raw, [])
        for r in st["runs"]:
            n = r.get("issue")
            if n:
                tasks[n] = _task(gh.get(f"{repo}/{n}"),
                                 [_comment(x) for x in gh.get_all(f"{repo}/{n}/comments", since=r.get("claimed_at"))])
        board = {"labels": [lb["name"] for lb in board.get("labels", [])], "comments": bcomments}
        return board, codex, list(tasks.values())

    def _heartbeat(self, gh, codex: dict, st: dict, now: datetime, force: bool = False, state: str | None = None):
        text = state or presence_state(st, now)
        last = ts(st.get("heartbeat_at"))
        if (not force and text == st.get("heartbeat_state") and last
                and (now - last).total_seconds() < self.cfg["heartbeat_seconds"]):
            return
        lines = (codex.get("body") or "").split("\n")
        body = "\n".join([presence_line(st, self.cfg, now, text)] + lines[1:])
        gh.patch(f"/repos/{{repo}}/issues/{self.cfg['codex_issue']}", {"body": body})
        codex["body"] = body
        st.update(heartbeat_at=iso(now), heartbeat_state=text)

    def _flush_ledger(self, gh, st: dict) -> None:
        while st.get("ledger_queue"):
            ledger.append(gh, {"dispatched_by": "codex", **st["ledger_queue"][0]})
            st["ledger_queue"].pop(0)

    def _swap(self, gh, n: int, frm: str, to: str) -> None:
        gh.post(f"/repos/{{repo}}/issues/{n}/labels", {"labels": [to]})
        try:
            gh.delete(f"/repos/{{repo}}/issues/{n}/labels/{urllib.parse.quote(frm, safe='')}")
        except ghmod.GitHubError as e:
            if e.status != 404:
                raise

    def _start(self, gh, st: dict, a: dict, now: datetime) -> None:
        run = {"id": f"{a['op']}-{a.get('issue') or 'board'}-{iso(now)}", "kind": a["op"], "issue": a.get("issue"),
               "branch": a.get("branch"), "paths": a.get("paths") or [], "started_at": iso(now),
               "claimed_at": iso(now), "renewed_at": iso(now), "claim_expires": a["expires"]}
        repo = "/repos/{repo}/issues"
        if a["op"] == "lead":
            gh.post(f"{repo}/{self.cfg['board_issue']}/comments", {"body": a["body"]})
            try:
                gh.delete(f"{repo}/{self.cfg['board_issue']}/labels/lead-ready")
            except ghmod.GitHubError as e:
                if e.status != 404:
                    raise
            st["last_lead_at"] = iso(now)
        else:
            gh.post(f"{repo}/{a['issue']}/comments", {"body": a["body"]})
            self._swap(gh, a["issue"], "status/ready", "status/in-progress")
        try:
            self.runner.start(run)
        except Exception as e:  # noqa: BLE001 - any start failure releases the claim
            reason = f"{type(e).__name__}: {str(e)[:150]}"
            self.log(f"could not start {run['id']}: {reason}")
            st["start_failed_at"] = iso(now)
            if a["op"] == "build":
                gh.post(f"{repo}/{a['issue']}/comments",
                        {"body": signed(f"Released: Codex worker could not start the run ({reason}).", now)})
                self._swap(gh, a["issue"], "status/in-progress", "status/ready")
            return
        run["alive"] = True
        st["runs"].append(run)
        st.setdefault("history", []).append(iso(now))
        st["history"] = [t for t in st["history"] if (ts(t) or now) > now - timedelta(days=8)]
        self.log(f"started {run['id']}")

    def execute(self, gh, a: dict, st: dict, now: datetime) -> None:
        runs = {r["id"]: r for r in st["runs"]}
        op = a["op"]
        if op == "finish":
            try:
                self.runner.cleanup(runs[a["run"]])
            except Exception as e:  # noqa: BLE001 - a worktree left behind is freed by the next start
                self.log(f"could not remove the worktree of {a['run']} ({type(e).__name__})")
            st.setdefault("ledger_queue", []).append(a["ledger"])
            st["runs"] = [r for r in st["runs"] if r["id"] != a["run"]]
            if a["cooldown_until"]:
                st["cooldown_until"] = a["cooldown_until"]
                self.log(f"Codex limit; cooldown until {a['cooldown_until']}")
            self.log(f"run {a['run']} finished: {a['ledger']['outcome']}")
            self._flush_ledger(gh, st)
        elif op == "kill":
            self._kill(runs[a["run"]], a["reason"])
        elif op == "renew":
            gh.post(f"/repos/{{repo}}/issues/{a['issue']}/comments", {"body": a["body"]})
            runs[a["run"]].update(renewed_at=iso(now), claim_expires=a["expires"])
            self.log(f"renewed claim on #{a['issue']} until {a['expires']}")
        elif op in ("lead", "build"):
            self._start(gh, st, a, now)
        else:
            raise ValueError(f"unknown op {op}")

    def loop_once(self) -> list[dict]:
        now, st = self.clock(), self.store.load()
        self._refresh(st)
        actions = []
        try:
            gh = self.gh_factory()
            board, codex, tasks = self._read(gh, st, now)
            self._flush_ledger(gh, st)
            st.pop("backoff_until", None)
            st["backoff_step"] = 0
            for _ in range(20):
                a = plan(board, codex, tasks, st, self.cfg, now)
                actions.append(a)
                if a["op"] in ("wait", "idle"):
                    break
                self.execute(gh, a, st, now)
                if a["op"] == "lead":
                    board["labels"] = [lb for lb in board["labels"] if lb != "lead-ready"]
                for t in tasks:
                    if a["op"] == "build" and t["number"] == a["issue"]:
                        t["labels"] = [lb for lb in t["labels"] if lb != "status/ready"] + ["status/in-progress"]
            self._heartbeat(gh, codex, st, now)
            self.log("; ".join(_describe(a) for a in actions))
        except Exception as e:  # noqa: BLE001
            if not _network_error(e):
                raise
            step = int(st.get("backoff_step") or 0)
            wait = BACKOFF_MINUTES[min(step, len(BACKOFF_MINUTES) - 1)]
            st.update(backoff_step=step + 1, backoff_until=iso(now + timedelta(minutes=wait)))
            # A GitHubError carries the response body, never the token; show only the kind.
            kind = f"HTTP {e.status}" if isinstance(e, ghmod.GitHubError) else type(e).__name__
            self.log(f"network error ({kind}); backing off {wait} min")
            actions.append({"op": "backoff", "minutes": wait})
        finally:
            self.store.save(st)
        return actions

    def next_sleep(self) -> float:
        st, now = self.store.load(), self.clock()
        bo = ts(st.get("backoff_until"))
        if bo and bo > now:
            return max(5.0, (bo - now).total_seconds())
        return float(self.cfg["poll_seconds"])

    def go_offline(self) -> None:
        try:
            gh = self.gh_factory()
            st = self.store.load()
            codex = gh.get(f"/repos/{{repo}}/issues/{self.cfg['codex_issue']}")
            self._heartbeat(gh, codex, st, self.clock(), force=True, state="offline")
            self.store.save(st)
        except Exception as e:  # noqa: BLE001
            self.log(f"could not write state: offline ({type(e).__name__})")


def _comment(c: dict) -> dict:
    return {"author": (c.get("user") or {}).get("login", ""), "body": c.get("body") or "",
            "created_at": c.get("created_at")}


def _task(raw: dict, comments: list[dict]) -> dict:
    return {"number": raw["number"], "title": raw.get("title") or "", "body": raw.get("body") or "",
            "labels": [lb["name"] for lb in raw.get("labels", [])], "author": (raw.get("user") or {}).get("login", ""),
            "comments": comments}


def _describe(a: dict) -> str:
    op = a["op"]
    if op in ("wait", "idle"):
        return f"{op}: {a['reason']}"
    if op in ("build", "renew"):
        return f"{op} #{a['issue']}"
    if op in ("kill", "finish"):
        return f"{op} {a['run']}"
    return op


def dry_run_fakes(cfg: dict, now: datetime) -> tuple[FakeGitHub, FakeRunner]:
    """A board with one ready `runner: local` task: the loop claims it and 'starts' a run that starts nothing."""
    fake = FakeGitHub(cfg["repo"])
    owner = cfg["trusted_logins"][0]
    fake.add_issue(cfg["board_issue"], "Board", "board", [], owner)
    fake.add_issue(cfg["codex_issue"], "Codex", f"last_seen: {local_iso(now)}   state: offline   slots: 1\n", [], owner)
    fake.add_issue(cfg["ledger_issue"], "Ledger", "", [], owner)
    body = ("Dry-run sample.\n\n## Task block\n```\npaths: docs/example.md\neffort: light\nmerge: lead\n"
            "depends: none\nrelease: auto\nrunner: local\n```\n")
    fake.add_issue(1, "Sample local task", body, ["status/ready"], owner)
    return fake, FakeRunner()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Codex worker for the owner's laptop (0027 §6, W-6).")
    ap.add_argument("--config", required=True, help="JSON config file outside the clone")
    ap.add_argument("--once", action="store_true", help="run one loop and exit")
    ap.add_argument("--dry-run", action="store_true", help="fake GitHub and Codex: no network, nothing started")
    args = ap.parse_args(argv)
    try:
        cfg = load_config(args.config)
    except (OSError, ValueError) as e:
        print(f"config: {e}", file=sys.stderr)
        return 2
    if args.dry_run:
        fake, runner = dry_run_fakes(cfg, datetime.now(timezone.utc))
        worker = Worker(cfg, lambda: fake, runner, MemoryStore())
    else:
        tokens = TokenSource(cfg)
        worker = Worker(cfg, lambda: ghmod.GitHub(token=tokens.get(), repo=cfg["repo"]),
                        ProcessRunner(cfg), FileStore(cfg["state_path"]))
    worker.startup()
    if args.once:
        worker.loop_once()
        if args.dry_run:
            for method, path, body in fake.calls:
                if method != "GET":
                    print(f"  dry-run {method} {path} {json.dumps(body) if body else ''}".rstrip())
        return 0
    try:
        while True:
            worker.loop_once()
            time.sleep(worker.next_sleep())
    except KeyboardInterrupt:
        worker.go_offline()
    return 0


if __name__ == "__main__":
    sys.exit(main())
