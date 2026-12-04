# SPDX-License-Identifier: GPL-3.0-only
"""Workflow health (WH1, #1382; A243, proposals/0037 §2): a 0-token observer that Tick runs on every pass.

It reads signs from Tick's snapshot and from what Tick decided this pass, groups them into incidents by
cause, tracks how long each incident has been seen, and suggests a state. It sets no label and dispatches
nothing. A read that failed is an `unknown` incident, never a healthy one, and nothing here raises into
Tick: `run` returns an `unknown` health instead.

Signs (thresholds in config.json `health`): idle, no-merge, shared-red, loop, stale-verdict, missed-dispatch,
review-wait, stuck, owner-wait, unknown. A sign counts once it was seen on two passes `persist_minutes`
apart (it must be seen on each pass in between); critical and unknown count at once. The suggested state is
critical (a critical incident, or `critical_moderate` moderate ones), degraded (a moderate incident, or
`degraded_weak` weak ones), else stable; stable with an unknown incident is `unknown`. An owner pause
(`agents/paused` on the board) suppresses idle and no-merge.

Stored in lab-state under `health`:
  state       stable | degraded | critical | unknown (a suggestion only)
  since       when the suggested state last changed
  incidents   [{key, sign, severity, items, detail, first_seen, last_seen, counted}], worst first
  watch       {"idle": when the builders were first seen idle}
  dispatches  [{key, at}]: dispatches Tick decided that no run has shown yet
  red_cache   {"<run id>:<attempt>": {job, line}}: the failing job and first error line of each red run read

Packs print `pack_lines(state["health"])`; `incidents(...)` gives the records.

CLI (WH6, #1387; 0037 §4, A247): `python tools/lab/health.py --check-urgent`, run by agent-health.yml (every 30 min
and when `urgent-architect` is added to the health issue) with GITHUB_TOKEN and no model. When `urgent-architect` is
on the health issue (`health.issue`, default #1381), no agent-architect.yml run with role architect is queued or in
progress, and none was created in the last 15 min, it dispatches agent-architect.yml on main (role architect,
reason urgent). It stops too when the health issue has `needs/owner` (Tick's urgent attempts ran out), and at
`urgent.max_per_day` (6) `architect urgent` runs created in 24 h. Otherwise it prints why not and exits 0. A failed,
odd or incomplete read exits 1 and dispatches nothing; the script does not retry (SR4).
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import sys
import urllib.error
import urllib.request
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import verdict  # noqa: E402
from publish import health_issue  # noqa: E402
from stuck import MARKER as STUCK_MARKER  # noqa: E402

DEFAULTS = {
    "persist_minutes": 20, "idle_minutes": 60, "no_merge_hours": 6, "no_merge_moderate_hours": 12,
    "shared_red_prs": 2, "shared_red_critical_prs": 3, "loop_runs": 3, "loop_hours": 3,
    "stale_verdict_minutes": 60, "missed_dispatch_minutes": 20, "review_wait_hours": 4,
    "owner_wait_moderate_hours": 12, "critical_moderate": 3, "degraded_weak": 3,
    "red_reads_per_pass": 6, "log_max_bytes": 4_000_000,
}
RANK = {"critical": 4, "moderate": 3, "unknown": 2, "weak": 1}
SOURCE = {"shared-red": "reds", "no-merge": "main"}  # the read a sign depends on (else the sign's own reader)
NO, PAUSED = "needs/owner", "agents/paused"
BUILD_WF, ARCH_WF = "agent-build.yml", "agent-architect.yml"
MAX_INCIDENTS, MAX_ITEMS, MAX_DETAIL, MAX_CACHE, MAX_DISPATCHES = 12, 12, 160, 40, 20
REFRESH_MINUTES = 10  # last_seen moves at most this often, so a steady incident does not rewrite the board
_STUCK_LINE = re.compile(r"^- #(\d+) (PR|task), (\d+) min: (.*?)(?: \(labelled needs/lead\))?$")


def settings(cfg: dict) -> dict:
    return {**DEFAULTS, **(cfg.get("health") or {})}


# ---------- small helpers ----------

def ts(value) -> datetime | None:
    if not value or not isinstance(value, str):
        return None
    try:
        dt = datetime.fromisoformat(value.strip().replace("Z", "+00:00"))
    except ValueError:
        return None
    return dt if dt.tzinfo else dt.replace(tzinfo=timezone.utc)


def iso(dt: datetime) -> str:
    return dt.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def minutes(now: datetime, value) -> float | None:
    t = ts(value)
    return None if t is None else (now - t).total_seconds() / 60


def _why(e: Exception) -> str:
    if isinstance(e, ghmod.GitHubError) and e.status:
        return f"HTTP {e.status}"
    return f"{type(e).__name__}: {str(e)[:80]}"


def _nums(items) -> str:
    return " ".join(f"#{n}" for n in items)


def _plain(text) -> str:
    """One line, safe on the board and in a pack: no mentions, no HTML, no code spans."""
    text = " ".join(str(text or "").split())
    return text.replace("@", "(at)").replace("<", "&lt;").replace(">", "&gt;").replace("`", "'")


# ---------- reading (network; Tick's load_snapshot) ----------

_TS = re.compile(r"^\ufeff?\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?Z ?")
_ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
_GENERIC = re.compile(r"^Process completed with exit code \d+\.?$")
_STRONG = re.compile(r"^(?:FAIL|FAILED|ERROR)\b|^[\w.]*(?:Error|Exception)\b|^(?:error|fatal|Error)\b|^npm ERR!")
_WEAK = re.compile(r"(?i)\b(?:fail(?:ed|ure|s)?|error|missing|not set|refused|denied|cannot|unable|invalid|"
                   r"not found|timed out)\b")


def _norm(line: str) -> str:
    """A first error line as a grouping key: run-specific ids and shas out, whitespace collapsed."""
    line = re.sub(r"\b[0-9a-f]{7,40}\b", "<sha>", " ".join(line.split()))
    line = re.sub(r"#\d+", "#N", line)
    return re.sub(r"\b\d{5,}\b", "N", line)[:MAX_DETAIL]


def first_error_line(text: str | None) -> str | None:
    """The first error line of a failed job's log: a specific `##[error]` message, else the first line of the
    failing step's output that reads like an error (FAIL:, SomethingError, error:), else one that mentions a
    failure (missing, not set, failed), else the step's last line. None when the log has no `##[error]`."""
    lines = [_ANSI.sub("", _TS.sub("", ln)).rstrip() for ln in (text or "").splitlines()]
    err = next((i for i, ln in enumerate(lines) if ln.startswith("##[error]")), None)
    if err is None:
        return None
    msg = lines[err][len("##[error]"):].strip()
    if msg and not _GENERIC.match(msg):
        return _norm(msg)
    start = max((i + 1 for i in range(err) if lines[i].startswith("##[endgroup]")), default=max(0, err - 200))
    region = [ln.strip() for ln in lines[start:err] if ln.strip() and not ln.startswith("##[")]
    for pattern in (_STRONG, _WEAK):
        hit = next((ln for ln in region if pattern.search(ln)), None)
        if hit:
            return _norm(hit)
    return _norm(region[-1]) if region else (_norm(msg) if msg else None)


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None  # urllib raises the redirect as an HTTPError, with its Location


def _fetch_log(gh, job_id: int, cap: int) -> str | None:
    """GitHub answers a job's log with a redirect to a signed URL. The token goes to the API only."""
    url = f"{ghmod.API}/repos/{gh.repo}/actions/jobs/{int(job_id)}/logs"
    headers = {"Accept": "application/vnd.github+json", "X-GitHub-Api-Version": "2022-11-28",
               "User-Agent": "wirescape-lab-agent"}
    token = getattr(gh, "_token", "") or os.environ.get("GH_TOKEN", "")
    if token:
        headers["Authorization"] = "Bearer " + token
    try:
        with urllib.request.build_opener(_NoRedirect).open(urllib.request.Request(url, headers=headers),
                                                            timeout=60) as resp:
            return resp.read(cap).decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        location = e.headers.get("Location") if e.code in (301, 302, 303, 307, 308) else None
        if not location:
            if e.code in (404, 410):  # logs expired or deleted: nothing to read, now or later
                return None
            raise ghmod.GitHubError(e.code, "", "GET", url.split("?")[0]) from None
    with urllib.request.urlopen(urllib.request.Request(location, headers={"User-Agent": "wirescape-lab-agent"}),
                                timeout=60) as resp:
        return resp.read(cap).decode("utf-8", "replace")


def _job_log(gh, job_id: int, cap: int) -> str | None:
    getter = getattr(gh, "get_text", None)
    if callable(getter):
        return getter(f"/repos/{{repo}}/actions/jobs/{int(job_id)}/logs", cap)
    return _fetch_log(gh, job_id, cap)


def _red_detail(gh, run_id: int, s: dict) -> dict:
    """{job, line} of a red run: its first failing job and that job's first error line (None when unreadable)."""
    jobs = (gh.get(f"/repos/{{repo}}/actions/runs/{int(run_id)}/jobs", per_page=100) or {}).get("jobs") or []
    failing = ([j for j in jobs if j.get("conclusion") in ("failure", "timed_out")]
               or [j for j in jobs if j.get("conclusion") in verdict.RED])
    if not failing:
        return {"job": None, "line": None}
    job = failing[0]
    return {"job": job.get("name"), "line": first_error_line(_job_log(gh, job["id"], s["log_max_bytes"]))}


def read(gh, cfg: dict, prs: list[dict], main: dict | None, cache: dict | None, now: datetime) -> dict:
    """What health needs beyond Tick's snapshot: main's head (unless Tick read it already) and, for each red
    run of an open PR, its failing job and first error line (cached by run and attempt; at most
    `red_reads_per_pass` new runs a pass). Never raises: a failed read goes to `failed` as `<source>: <why>`."""
    out = {"main": main, "reds": {}, "cache": {}, "failed": []}
    try:
        if not (isinstance(main, dict) and main.get("date")):
            try:
                head = gh.get("/repos/{repo}/commits/main")
                out["main"] = {"sha": head.get("sha"),
                               "date": ((head.get("commit") or {}).get("committer") or {}).get("date")}
            except Exception as e:  # noqa: BLE001 - any failure is a failed read
                out["main"] = None
                out["failed"].append(f"main: {_why(e)}")
        s = settings(cfg)  # inside the try: a malformed `health` config is a failed read, never a raise
        old, budget = (cache if isinstance(cache, dict) else {}), s["red_reads_per_pass"]
        for p in prs:
            for name, r in sorted(verdict.latest_runs(p.get("runs") or []).items()):
                if r.get("status") != "completed" or r.get("conclusion") not in verdict.RED or not r.get("id"):
                    continue
                key = f"{r['id']}:{r.get('run_attempt') or 1}"
                got = old.get(key)
                if not isinstance(got, dict):
                    if budget <= 0:
                        continue  # read on a later pass
                    budget -= 1
                    try:
                        got = _red_detail(gh, r["id"], s)
                    except Exception as e:  # noqa: BLE001
                        out["failed"].append(f"reds: #{p['number']} {name}: {_why(e)}")
                        continue
                out["cache"][key] = got
                out["reds"].setdefault(str(p["number"]), []).append({"workflow": name, "run": key, **got})
    except Exception as e:  # noqa: BLE001
        out["failed"].append(f"reads: {_why(e)}")
    return out


# ---------- signs (pure) ----------

def _sign(key: str, severity: str, items=(), detail: str = "", sign: str | None = None) -> dict:
    sign = sign or key.split(":")[0]
    return {"key": key, "sign": sign, "severity": severity, "items": sorted({int(n) for n in items})[:MAX_ITEMS],
            "detail": _plain(detail)[:MAX_DETAIL]}


def _work_open(snap: dict) -> bool:
    return (any(any(lb.startswith("status/") for lb in i.get("labels", [])) for i in snap.get("issues", []))
            or any((p.get("head_ref") or "").startswith("task/") for p in snap.get("prs", [])))


def _builders(snap: dict, decided: dict) -> int:
    running = [r for r in snap.get("runs_in_flight", []) if r.get("workflow") == BUILD_WF
               and not (r.get("display_title") or "").startswith("probe")]
    sent = [d for d in decided.get("dispatches") or [] if d.get("workflow") == BUILD_WF and d.get("mode") != "probe"]
    return len(running) + len(sent)


def _idle(ctx: dict) -> list[dict]:
    snap, decided, s, now, watch = ctx["snap"], ctx["decided"], ctx["s"], ctx["now"], ctx["watch"]
    if ctx["paused"] or _builders(snap, decided) or not _work_open(snap):
        watch.pop("idle", None)
        return []
    since = watch.get("idle") if ts(watch.get("idle")) else iso(now)
    watch["idle"] = since
    m = minutes(now, since) or 0
    if m < s["idle_minutes"]:
        return []
    why = "".join(f"; {w}" for w in ("cooldown", "budget hold") if decided.get(w.replace(" ", "_")))
    return [_sign("idle", "weak", detail=f"no build or fix job for {int(m)} min while work is open{why}")]


def _main(ctx: dict) -> dict | None:
    reads = ctx["snap"].get("health_reads") or {}
    main = reads.get("main") or ctx["snap"].get("main")
    return main if isinstance(main, dict) and ts(main.get("date")) else None


def _no_merge(ctx: dict) -> list[dict]:
    snap, s, now = ctx["snap"], ctx["s"], ctx["now"]
    main = _main(ctx)
    task_prs = [p["number"] for p in snap.get("prs", []) if (p.get("head_ref") or "").startswith("task/")]
    if ctx["paused"] or not main or not task_prs:
        return []
    h = (minutes(now, main["date"]) or 0) / 60
    if h < s["no_merge_hours"]:
        return []
    sev = "moderate" if h >= s["no_merge_moderate_hours"] else "weak"
    return [_sign("no-merge", sev, task_prs, f"no merge to main for {int(h)} h; {len(task_prs)} task PRs open")]


def _shared_red(ctx: dict) -> list[dict]:
    s, verdicts = ctx["s"], ctx["decided"].get("verdict")
    groups: dict[tuple, set] = {}
    for n, reds in ((ctx["snap"].get("health_reads") or {}).get("reds") or {}).items():
        if verdicts is not None and verdicts.get(str(n)) != "failure":
            continue
        for r in reds:
            if r.get("job") and r.get("line"):
                groups.setdefault((r.get("workflow") or "?", r["job"], r["line"]), set()).add(int(n))
    out = []
    for (wf, job, line), prs in sorted(groups.items(), key=lambda g: (-len(g[1]), g[0])):
        if len(prs) < s["shared_red_prs"]:
            continue
        sev = "critical" if len(prs) >= s["shared_red_critical_prs"] else "moderate"
        key = "shared-red:" + hashlib.sha1(f"{wf}\n{job}\n{line}".encode()).hexdigest()[:10]
        out.append(_sign(key, sev, prs, f"{wf} / {job}: {line}"))
    return out


def _loop(ctx: dict) -> list[dict]:
    s, now, keys = ctx["s"], ctx["now"], ctx["decided"].get("keys")
    runs: dict[str, set] = {}
    seen: dict[tuple, set] = {}
    for ln in ctx["snap"].get("ledger") or []:
        m = minutes(now, ln.get("t"))
        if ln.get("kind") != "architect" or m is None or m < 0 or m > s["loop_hours"] * 60:
            continue
        role, run = str(ln.get("role") or "?"), str(ln.get("run") or ln.get("t"))
        runs.setdefault(role, set()).add(run)
        for k in ln.get("seen") or []:
            if isinstance(k, str):
                seen.setdefault((role, k), set()).add(run)
    looping: dict[str, set] = {}
    for (role, k), rs in seen.items():
        n = k.split(":", 1)[0]
        if len(rs) < s["loop_runs"] or not n.isdigit():
            continue
        if keys is not None and keys.get(n) != k:  # the item changed since, or is gone
            continue
        looping.setdefault(role, set()).add(int(n))
    return [_sign(f"loop:{role}", "moderate", items, f"{role} ran {len(runs[role])} times in {s['loop_hours']} h; "
                  f"same item, head and labels: {_nums(sorted(items))}") for role, items in sorted(looping.items())]


def _stale_verdict(ctx: dict) -> list[dict]:
    snap, s, now, state = ctx["snap"], ctx["s"], ctx["now"], ctx["state"]
    verdicts, seen = ctx["decided"].get("verdict") or {}, state.get("pending_seen") or {}
    stale, oldest = [], 0.0
    for p in snap.get("prs", []):
        if verdicts.get(str(p["number"])) != "pending":
            continue
        cur = p.get("verdict") or {}
        times = [seen.get(p.get("head_sha"))] + ([cur.get("since")] if cur.get("state") == "pending" else [])
        ages = [m for m in (minutes(now, x) for x in times) if m is not None]
        running = any(r.get("status") != "completed" for r in verdict.latest_runs(p.get("runs") or []).values())
        if ages and not running and max(ages) >= s["stale_verdict_minutes"]:
            stale.append(p["number"])
            oldest = max(oldest, max(ages))
    return [_sign("stale-verdict", "weak", stale,
                  f"lab/verdict pending with no run in progress, up to {int(oldest)} min")] if stale else []


def _dispatch_key(d: dict) -> str | None:
    """`build:12`, `fix:12:40` or `<role>:<reason>` (a probe is not tracked)."""
    if d.get("workflow") == ARCH_WF:
        return f"{d.get('role')}:{d.get('reason')}" if d.get("role") else None
    if d.get("workflow") == BUILD_WF and d.get("mode") in ("build", "fix") and str(d.get("issue") or "").isdigit():
        return f"{d['mode']}:{d['issue']}" + (f":{d['pr']}" if d.get("mode") == "fix" and d.get("pr") else "")
    return None


def _run_title(key: str) -> tuple[str, str | None]:
    """(the run title a dispatch shows as, its task issue for a build or fix)."""
    p = key.split(":")
    if p[0] in ("build", "fix") and len(p) > 1 and p[1].isdigit():
        return f"{p[0]} #{p[1]}" + (f" pr {p[2]}" if len(p) > 2 else ""), p[1]
    return " ".join(p), None


def _started(ctx: dict, key: str, at: datetime) -> bool:
    """A run for this dispatch is in flight, or left a ledger line or a role record after it."""
    snap, state = ctx["snap"], ctx["state"]
    title, issue = _run_title(key)
    if any((r.get("display_title") or "") == title or (r.get("display_title") or "").startswith(title + " ")
           for r in snap.get("runs_in_flight", [])):
        return True
    role = None if issue else key.split(":", 1)[0]
    for ln in snap.get("ledger") or []:
        t = ts(ln.get("t")) or ts(ln.get("_created_at"))
        if not t or t < at:
            continue
        if issue and ln.get("kind") == "job" and str(ln.get("issue")) == issue:
            return True
        if role and ln.get("kind") == "architect" and ln.get("role") == role:
            return True
    last = ts((state.get(role) or {}).get("last_run_at")) if role else None
    return bool(last and last >= at)


def _missed_dispatch(ctx: dict) -> list[dict]:
    s, now = ctx["s"], ctx["now"]
    pending: dict[str, str] = {}
    for d in ctx["prev"].get("dispatches") or []:
        if isinstance(d, dict) and isinstance(d.get("key"), str) and ts(d.get("at")):
            pending.setdefault(d["key"], d["at"])
    for d in ctx["decided"].get("dispatches") or []:
        key = _dispatch_key(d)
        if key:
            pending.setdefault(key, iso(now))
    keep = []
    for key, at in sorted(pending.items(), key=lambda kv: kv[1]):
        age_m = minutes(now, at) or 0
        if age_m > 6 * 60 or _started(ctx, key, ts(at)):
            continue
        keep.append({"key": key, "at": at})
    ctx["dispatches"] = keep[-MAX_DISPATCHES:]
    missed = [d for d in keep if (minutes(now, d["at"]) or 0) > s["missed_dispatch_minutes"]]
    if not missed:
        return []
    items = [int(n) for d in missed if (n := _run_title(d["key"])[1])]
    shown = ", ".join(f"{_run_title(d['key'])[0]} ({int(minutes(now, d['at']) or 0)} min)" for d in missed[:4])
    return [_sign("missed-dispatch", "moderate", items, f"no run started for: {shown}")]


def _review_wait(ctx: dict) -> list[dict]:
    s, now, decided = ctx["s"], ctx["now"], ctx["decided"]
    verdicts, review = decided.get("verdict") or {}, decided.get("review") or {}
    waiting, oldest = [], 0.0
    for p in ctx["snap"].get("prs", []):
        n = str(p["number"])
        cur = p.get("verdict") or {}
        if (verdicts.get(n) != "success" or review.get(n) != "no review yet" or p.get("draft")
                or NO in p.get("labels", []) or cur.get("state") != "success"):
            continue
        m = minutes(now, cur.get("since"))
        if m is not None and m >= s["review_wait_hours"] * 60:
            waiting.append(p["number"])
            oldest = max(oldest, m)
    return [_sign("review-wait", "weak", waiting, f"green with no review for up to {int(oldest // 60)} h")] \
        if waiting else []


def _stuck(ctx: dict) -> list[dict]:
    found = [c for c in ctx["snap"].get("board_comments") or [] if (c.get("body") or "").startswith(STUCK_MARKER)]
    if not found:
        ctx["failed"].append("stuck: no stuck list on the board in the last 6 h")
        return []
    out = []
    for line in max(found, key=lambda c: c.get("created_at") or "")["body"].splitlines():
        m = _STUCK_LINE.match(line.strip())
        if m:
            out.append(_sign(f"stuck:#{m.group(1)}", "weak", [m.group(1)],
                             f"{m.group(2)} stuck {m.group(3)} min: {m.group(4)}"))
    return out


def _owner_wait(ctx: dict) -> list[dict]:
    snap, s, now = ctx["snap"], ctx["s"], ctx["now"]
    items, oldest = [], 0.0
    for it in list(snap.get("issues", [])) + list(snap.get("prs", [])):
        if NO in it.get("labels", []):
            items.append(it["number"])
            oldest = max(oldest, minutes(now, (it.get("label_since") or {}).get(NO)) or 0)
    if not items:
        return []
    sev = "moderate" if oldest >= s["owner_wait_moderate_hours"] * 60 else "weak"
    return [_sign("owner-wait", sev, items,
                  f"{len(items)} item(s) wait for the owner, the oldest {int(oldest // 60)} h")]


COLLECTORS = (("idle", "_idle"), ("no-merge", "_no_merge"), ("shared-red", "_shared_red"), ("loop", "_loop"),
              ("stale-verdict", "_stale_verdict"), ("missed-dispatch", "_missed_dispatch"),
              ("review-wait", "_review_wait"), ("stuck", "_stuck"), ("owner-wait", "_owner_wait"))


def collect(snap: dict, decided: dict, state: dict, prev: dict, cfg: dict, now: datetime) -> dict:
    """Pure. {signs, failed, failed_sources, watch, dispatches, red_cache}. Each sign reader runs on its own:
    one that fails is `unknown`, and so is a read load_snapshot could not make."""
    reads = snap.get("health_reads")
    failed = list(reads.get("failed") or []) if isinstance(reads, dict) else ["reads: not read this pass"]
    if decided.get("error"):
        failed.append(f"tick: {decided['error']}")
    ctx = {"snap": snap, "decided": decided, "state": state, "prev": prev, "s": settings(cfg), "now": now,
           "paused": bool(decided.get("paused")) or PAUSED in ((snap.get("board") or {}).get("labels") or []),
           "watch": dict(prev.get("watch") or {}), "dispatches": list(prev.get("dispatches") or []), "failed": failed}
    if _main(ctx) is None and not any(f.startswith("main:") for f in failed):
        failed.append("main: not read")
    signs = []
    for name, fn in COLLECTORS:
        try:
            signs += globals()[fn](ctx)
        except Exception as e:  # noqa: BLE001 - a broken reader is unknown, never healthy
            failed.append(f"{name}: {type(e).__name__}: {str(e)[:80]}")
    whats = sorted({f.split(":", 1)[0].strip() or "read" for f in failed})
    for what in whats:
        why = "; ".join(f for f in failed if (f.split(":", 1)[0].strip() or "read") == what)
        signs.append(_sign(f"unknown:{what}", "unknown", (), why, sign="unknown"))
    sources = set(whats) | (set(SOURCE.values()) if "reads" in whats else set())
    cache = ((reads or {}).get("cache") or {}).items()
    return {"signs": signs, "failed": failed, "failed_sources": sources, "watch": ctx["watch"],
            "dispatches": ctx["dispatches"], "red_cache": dict(list(cache)[-MAX_CACHE:])}


# ---------- incidents and the suggested state (pure) ----------

def suggest(incidents_: list[dict], cfg: dict) -> str:
    s = settings(cfg)
    counted = [i for i in incidents_ if i.get("counted")]
    sev = [i.get("severity") for i in counted]
    if "critical" in sev or sev.count("moderate") >= s["critical_moderate"]:
        return "critical"
    if "moderate" in sev or sev.count("weak") >= s["degraded_weak"]:
        return "degraded"
    return "unknown" if "unknown" in sev else "stable"


def assess(signs: list[dict], prev: dict, cfg: dict, now: datetime, failed_sources=(), watch=None,
           dispatches=None, red_cache=None) -> dict:
    """Pure. Group signs into incidents by key, keep first_seen across passes, count persistence, suggest a state."""
    s, nowiso = settings(cfg), iso(now)
    prev = prev if isinstance(prev, dict) else {}
    old = {i["key"]: i for i in prev.get("incidents") or []
           if isinstance(i, dict) and isinstance(i.get("key"), str)}
    covered = {n for x in signs if x["sign"] not in ("stuck", "unknown") for n in x["items"]}
    merged: dict[str, dict] = {}
    for x in signs:
        if x["sign"] == "stuck" and set(x["items"]) & covered:
            continue  # the same item is already in an incident with a cause
        cur = merged.get(x["key"])
        if cur is None:
            merged[x["key"]] = dict(x)
        else:
            cur["items"] = sorted(set(cur["items"]) | set(x["items"]))[:MAX_ITEMS]
            if RANK[x["severity"]] > RANK[cur["severity"]]:
                cur["severity"] = x["severity"]
    out = []
    for key, x in merged.items():
        was = old.get(key) or {}
        first = was.get("first_seen") if ts(was.get("first_seen")) else nowiso
        rec = {"key": key, "sign": x["sign"], "severity": x["severity"], "items": x["items"],
               "detail": x["detail"], "first_seen": first, "last_seen": was.get("last_seen") or nowiso}
        same = all(was.get(k) == rec[k] for k in ("severity", "items", "detail"))
        if not same or (minutes(now, rec["last_seen"]) or 0) >= REFRESH_MINUTES:
            rec["last_seen"] = nowiso
        rec["counted"] = (x["severity"] in ("critical", "unknown")
                          or (minutes(now, first) or 0) >= s["persist_minutes"])
        out.append(rec)
    for key, was in old.items():  # a reader or read that failed this pass keeps what it showed before
        sign = was.get("sign")
        if key not in merged and sign != "unknown" and (sign in failed_sources
                                                        or SOURCE.get(sign) in failed_sources):
            out.append(dict(was))
    out.sort(key=lambda i: (not i.get("counted"), -RANK.get(i.get("severity"), 0), i.get("first_seen") or "",
                            i["key"]))
    out = out[:MAX_INCIDENTS]
    state = suggest(out, cfg)
    h = {"state": state, "since": prev.get("since") if prev.get("state") == state and prev.get("since") else nowiso,
         "incidents": out}
    for k, v in (("watch", watch), ("dispatches", dispatches), ("red_cache", red_cache)):
        if v:
            h[k] = v
    return h


def run(snap: dict, decided: dict, state: dict, cfg: dict, now: datetime) -> dict:
    """Tick's entry: the new stored health. Never raises: a failure is an `unknown` incident on top of the
    incidents of the last pass, which are kept as they were."""
    prev = state.get("health") if isinstance(state, dict) and isinstance(state.get("health"), dict) else {}
    try:
        got = collect(snap, decided if isinstance(decided, dict) else {}, state or {}, prev, cfg, now)
        return assess(got["signs"], prev, cfg, now, failed_sources=got["failed_sources"], watch=got["watch"],
                      dispatches=got["dispatches"], red_cache=got["red_cache"])
    except Exception as e:  # noqa: BLE001
        return failed_health(prev, f"health: {type(e).__name__}: {str(e)[:120]}", now, cfg)


def failed_health(prev, why: str, now: datetime, cfg: dict | None = None) -> dict:
    """The last pass's incidents as they were, plus one `unknown:health`: a worse known state stays shown."""
    prev = prev if isinstance(prev, dict) else {}
    try:
        kept = [dict(i) for i in prev.get("incidents") or []
                if isinstance(i, dict) and i.get("key") != "unknown:health"]
    except Exception:  # noqa: BLE001
        kept = []
    nowiso = iso(now)
    kept.insert(0, {"key": "unknown:health", "sign": "unknown", "severity": "unknown", "items": [],
                    "detail": _plain(why)[:MAX_DETAIL], "first_seen": nowiso, "last_seen": nowiso, "counted": True})
    try:
        state = suggest(kept, cfg or {})
    except Exception:  # noqa: BLE001
        state = "unknown"
    h = {"state": state, "since": prev.get("since") if prev.get("state") == state else nowiso,
         "incidents": kept[:MAX_INCIDENTS]}
    for k in ("watch", "dispatches", "red_cache"):
        if isinstance(prev.get(k), (dict, list)) and prev.get(k):
            h[k] = prev[k]
    return h


# ---------- output: one board line, and lines for a pack ----------

def incidents(h, counted_only: bool = False) -> list[dict]:
    """The stored incidents, worst first (counted before not yet counted)."""
    found = [i for i in h.get("incidents") or [] if isinstance(i, dict)] if isinstance(h, dict) else []
    return [i for i in found if i.get("counted")] if counted_only else found


def _label(i: dict) -> str:
    items = i.get("items") or []
    return f"{i.get('severity')} {i.get('sign')}" + (f" {_nums(items[:6])}" + (" …" if len(items) > 6 else "")
                                                     if items else "")


def board_line(h) -> str:
    """The one board line: the suggested state and the counted incidents, worst first."""
    if not isinstance(h, dict) or not h.get("state"):
        return "**Health:** not assessed yet"
    found = incidents(h)
    counted = [i for i in found if i.get("counted")]
    parts = []
    for k, i in enumerate(counted[:4]):
        detail = _plain(i.get("detail"))
        if len(detail) > 90:
            detail = detail[:89] + "…"
        parts.append(_label(i) + (f" ({detail})" if k == 0 and detail else ""))
    if len(counted) > 4:
        parts.append(f"{len(counted) - 4} more")
    if len(found) > len(counted):
        parts.append(f"{len(found) - len(counted)} new, not counted yet")
    line = f"**Health:** {_plain(h['state'])} (suggested)" + (": " + "; ".join(parts) if parts else "")
    return line if len(line) <= 400 else line[:399] + "…"


def pack_lines(h, limit: int = 12) -> list[str]:
    """Lines a pack (the Architect's urgent pack, the Workflow Reviewer's) prints as they are."""
    if not isinstance(h, dict) or not h.get("state"):
        return ["Suggested state: not assessed yet"]
    out = [f"Suggested state: {_plain(h['state'])} (since {_plain(h.get('since'))})"]
    for i in incidents(h)[:limit]:
        flag = "" if i.get("counted") else " (not counted yet)"
        out.append(f"- {_label(i)}{flag}: {_plain(i.get('detail'))}; first seen {_plain(i.get('first_seen'))}, "
                   f"last seen {_plain(i.get('last_seen'))}")
    if len(incidents(h)) > limit:
        out.append(f"- {len(incidents(h)) - limit} more incidents")
    return out


# ---------- the urgent check (agent-health.yml; WH6, #1387, 0037 §4) ----------

URGENT, URGENT_REASON, URGENT_GAP_MINUTES, URGENT_MAX_PER_DAY = "urgent-architect", "urgent", 15, 6
RUNS_MAX = 1000  # the paged read of a day's agent-architect.yml runs stops here; more fails closed
IN_FLIGHT = {"queued", "in_progress", "requested", "waiting", "pending"}


def _labels(issue) -> list[str]:
    if not isinstance(issue, dict) or not isinstance(issue.get("labels"), list):
        raise TypeError("health issue: no label list in the answer")
    return [lb.get("name") if isinstance(lb, dict) else lb for lb in issue["labels"]]


def _max_per_day(cfg: dict) -> int:
    got = (cfg.get("urgent") or {}).get("max_per_day") if isinstance(cfg.get("urgent"), dict) else None
    return got if isinstance(got, int) and not isinstance(got, bool) and got >= 0 else URGENT_MAX_PER_DAY


def check_urgent(gh, cfg: dict, now: datetime) -> tuple[bool, str]:
    """A path to the urgent Architect that does not depend on Tick's decisions. -> (dispatched, why).
    The run title is `<role> <reason>` (agent-architect.yml run-name), so the first word names the role.
    One paged read covers the runs of the last 24 h, at most RUNS_MAX: page 1 with `get`, so its shape is checked
    (gh.get_all would read a page with no run list as []), then the rest with `get_all`. A failed, odd or incomplete
    read (more runs than RUNS_MAX: gh.TruncatedRead) raises before anything is dispatched: fail closed."""
    n = health_issue(cfg)
    labels = _labels(gh.get(f"/repos/{{repo}}/issues/{n}"))
    if URGENT not in labels:
        return False, f"no {URGENT} on #{n}"
    if NO in labels:
        return False, f"#{n} has {NO}: Tick's urgent attempts ran out, the owner decides"
    path, since = f"/repos/{{repo}}/actions/workflows/{ARCH_WF}/runs", ">=" + iso(now - timedelta(hours=24))
    first = gh.get(path, per_page=100, created=since)
    runs = first.get("workflow_runs") if isinstance(first, dict) else None
    if not isinstance(runs, list):
        raise TypeError(f"{ARCH_WF} runs: no run list in the answer")
    if len(runs) >= 100:  # a full page: the rest from page 2 on, RUNS_MAX in all
        try:
            runs = runs + gh.get_all(path, max_items=RUNS_MAX - 100, page=2, created=since)
        except ghmod.TruncatedRead:
            raise ghmod.TruncatedRead(path, RUNS_MAX) from None
    if not all(isinstance(r, dict) and "status" in r and "display_title" in r for r in runs):
        raise TypeError(f"{ARCH_WF} runs: an odd run in the answer")
    for r in runs:
        if (r.get("display_title") or "").split(" ", 1)[0] != "architect":
            continue
        if r.get("status") in IN_FLIGHT:
            return False, f"an Architect run is {r['status']} (run {r.get('id')})"
        age_m = minutes(now, r.get("created_at"))
        if age_m is None or age_m < URGENT_GAP_MINUTES:  # no creation time: count it as recent
            shown = "at an unknown time" if age_m is None else f"{int(age_m)} min ago"
            return False, f"an Architect run was created {shown} (run {r.get('id')})"
    cap = _max_per_day(cfg)
    used = sum(1 for r in runs if (r.get("display_title") or "") == f"architect {URGENT_REASON}"
               and (minutes(now, r.get("created_at")) or 0) < 24 * 60)  # no creation time: counted
    if used >= cap:
        return False, f"{used} urgent Architect runs in 24 h (cap {cap})"
    gh.post(f"/repos/{{repo}}/actions/workflows/{ARCH_WF}/dispatches",
            {"ref": "main", "inputs": {"role": "architect", "reason": URGENT_REASON}})
    return True, (f"{URGENT} on #{n}; no Architect run queued, running or created in {URGENT_GAP_MINUTES} min: "
                  f"dispatched {ARCH_WF} (role architect, reason {URGENT_REASON})")


def main(argv=None, gh=None, now: datetime | None = None) -> int:
    ap = argparse.ArgumentParser(description="Workflow health. Tick imports this module; the CLI has one check.")
    ap.add_argument("--check-urgent", action="store_true",
                    help="dispatch the urgent Architect when the health issue asks for it (agent-health.yml)")
    args = ap.parse_args(argv)
    if not args.check_urgent:
        ap.error("nothing to do: pass --check-urgent")
    try:
        cfg = block.load_config()
        gh = gh or ghmod.GitHub(repo=os.environ.get("GITHUB_REPOSITORY") or cfg["repo"])
        fired, why = check_urgent(gh, cfg, now or datetime.now(timezone.utc))
    except Exception as e:  # noqa: BLE001 - fail closed: nothing dispatched, the job goes red
        print(f"health --check-urgent: nothing dispatched: {type(e).__name__}: {e}")
        return 1
    print(f"health --check-urgent: {why}" if fired else f"health --check-urgent: no dispatch ({why})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
