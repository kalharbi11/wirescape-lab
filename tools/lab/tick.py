# SPDX-License-Identifier: GPL-3.0-only
"""Tick: read GitHub, decide, act, rewrite the board (proposal 0027). `decide()` is pure."""
import argparse
import hashlib
import json
import os
import re
import sys
import urllib.parse
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import doctor_settings  # noqa: E402
import entries  # noqa: E402
import health  # noqa: E402
import ledger  # noqa: E402
import model_select  # noqa: E402
import owner_answer  # noqa: E402
import snapshot as snapmod  # noqa: E402
import verdict  # noqa: E402
import architect_apply  # noqa: E402  (W2d: its pure approval_role; a module import, as architect_pack imports tick)
from state import human_part, read_state, render_body  # noqa: E402

ET = ZoneInfo("America/New_York")
STATUSES = ("status/queued", "status/ready", "status/in-progress", "status/review", "status/blocked")
NA, NL, NO, ND = "needs/architect", "needs/lead", "needs/owner", "needs/design-review"
ATTENTION = "workflow/attention"  # a local workflow report (0037 §2, WH5); the Workflow Reviewer acknowledges it
HOLD_LABELS = (NA, NL, NO)  # a PR carrying one of these waits for a person: never merged or updated
IN_FLIGHT = {"queued", "in_progress", "requested", "waiting", "pending"}
BUILD_WF, ARCH_WF = "agent-build.yml", "agent-architect.yml"
OWN_EVENTS = ("pull_request", "push", "workflow_dispatch")
PR_PREFIXES = ("Approved for merge", "Changes requested:", "INFRA:", "UNRELATED:")
MERGEABLE = {"clean", "unstable", "has_hooks"}
_REVIEWED = re.compile(r"^Reviewed ([0-9a-f]{7,40})\b", re.M)
_APPROVAL = re.compile(r"^Approved for merge ([0-9a-f]{7,40})\b")
ANSWER_MISSING = "approval does not answer the change request"
_ANSWERS = re.compile(r"^Answers changes (\S+?):[ \t]*(\S.*)$", re.M)
_CLAIM = re.compile(r"^Claimed:\s*builder/(\w+);\s*([^;]+);\s*expires\s+([^;]+)"
                    r"(?:;\s*branch:\s*([^;\s]+))?(?:;\s*attempt:\s*(\d+))?")
_CLOSES = re.compile(r"(?i)\bcloses\s+#(\d+)\b")
_RUN_TITLE = re.compile(r"^(build|fix) #(\d+)(?: pr (\d+))?")
_CLAIM_TIME = re.compile(r"^Claimed:\s*builder/\w+;\s*([^;\s]+)")
_CANCEL = re.compile(r"^Released: dispatch failed; canceled claim (\S+)")


# ---------- small helpers ----------

def iso(dt: datetime) -> str:
    return dt.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def ts(value) -> datetime | None:
    """Parse an ISO time; None when absent or unreadable. A time without a zone is UTC."""
    if not value or not isinstance(value, str):
        return None
    try:
        dt = datetime.fromisoformat(value.strip().replace("Z", "+00:00"))
    except ValueError:
        return None
    return dt if dt.tzinfo else dt.replace(tzinfo=timezone.utc)


def minutes(now: datetime, value) -> float | None:
    t = ts(value)
    return None if t is None else (now - t).total_seconds() / 60


def age(now: datetime, value, default: float) -> float:
    m = minutes(now, value)
    return default if m is None else m


EVENT_ID_CAP = 256  # newest v2 event IDs kept in the board state (the body is capped at 65536 characters)


def _number(value) -> float:
    """A ledger figure as a float; 0 for anything that is not a plain number."""
    return float(value) if isinstance(value, (int, float)) and not isinstance(value, bool) else 0.0


def _plain(u):
    return round(float(u), 2) if isinstance(u, (int, float)) and not isinstance(u, bool) else None


def _meter(line: dict, window: str):
    """The first `window` ("seven_day" or "five_hour") utilization among a ledger line's rate_limit_events, or None.
    The CLI carries every window under `rate_limit_info.unifiedWindows.<window>.utilization` (the top-level
    `rateLimitType` is only the window that fired), so that is read first; the top-level reading, nested or on
    an event that carries the fields itself, is the fallback."""
    events = line.get("rate_limit_events") if isinstance(line.get("rate_limit_events"), list) else []
    infos = []
    for ev in events:
        info = ev.get("rate_limit_info") if isinstance(ev, dict) else None
        if info is None and isinstance(ev, dict) and "rateLimitType" in ev:
            info = ev
        if isinstance(info, dict):
            infos.append(info)
    for info in infos:
        uw = info.get("unifiedWindows")
        w = uw.get(window) if isinstance(uw, dict) else None
        reading = _plain(w.get("utilization")) if isinstance(w, dict) else None
        if reading is not None:
            return reading
    for info in infos:
        if info.get("rateLimitType") == window and _plain(info.get("utilization")) is not None:
            return _plain(info.get("utilization"))
    return None


def _seven_day(line: dict):
    return _meter(line, "seven_day")


# USD per million tokens, the facts file's section 2 (as tools/report/usage_study.py PRICES; cache writes at
# the 1-hour price (facts F2: the main session writes only the 1h tier)). Only for the board's cost share by token
# type; the sum shown is the ledger's cost_usd.
COST_TYPES = ("input", "output", "cache_write", "cache_read")
PRICE_PER_MTOK = {
    "fable": (8.0, 40.0, 16.0, 0.20), "opus": (4.0, 20.0, 8.0, 0.20),
    "sonnet": (2.0, 10.0, 4.0, 0.10), "haiku": (0.10, 0.50, 0.20, 0.01)}


def _type_costs(line: dict):
    """A ledger line's cost per token type from its `by_model` at the facts-file prices, or None when the line has
    no by_model or a model or figure is unknown."""
    bm = line.get("by_model") if isinstance(line.get("by_model"), dict) else {}
    if not bm:
        return None
    out = dict.fromkeys(COST_TYPES, 0.0)
    for model, row in bm.items():
        fam = next((f for f in PRICE_PER_MTOK if f in str(model).lower()), None)
        if fam is None or not isinstance(row, dict):
            return None
        for k, price in zip(COST_TYPES, PRICE_PER_MTOK[fam]):
            v = row.get(k)
            if not isinstance(v, (int, float)) or isinstance(v, bool):
                return None
            out[k] += v * price / 1e6
    return out


def add_cost(rec: dict, line: dict) -> None:
    """Fold a line's cost into a period record: the sum of the numeric `cost_usd`, a count of lines without one
    (unknown is never 0), and the cost by token type with a count of lines that have none."""
    c = line.get("cost_usd")
    if isinstance(c, (int, float)) and not isinstance(c, bool):
        rec["cost_usd"] = round(rec.get("cost_usd", 0.0) + float(c), 4)
    else:
        rec["cost_unknown"] = rec.get("cost_unknown", 0) + 1
    by_type = _type_costs(line)
    if by_type is None:
        rec["cost_type_unknown"] = rec.get("cost_type_unknown", 0) + 1
    else:
        acc = rec.setdefault("cost_by_type", dict.fromkeys(COST_TYPES, 0.0))
        for k in COST_TYPES:
            acc[k] = round(acc.get(k, 0.0) + by_type[k], 6)


def cost_text(rec: dict) -> str:
    """`; API-equivalent $1.50 (output 60%, ...)`, with the lines that carry no cost counted as unknown."""
    if "cost_usd" not in rec and not rec.get("cost_unknown"):
        return "; API-equivalent $0.00" if not rec.get("jobs") else "; API-equivalent $: unknown"
    text = f"; API-equivalent ${rec.get('cost_usd', 0.0):,.2f}" if "cost_usd" in rec else "; API-equivalent $: unknown"
    if rec.get("cost_unknown") and "cost_usd" in rec:
        text += f" (+{rec['cost_unknown']} jobs unknown)"
    by_type = rec.get("cost_by_type") if isinstance(rec.get("cost_by_type"), dict) else None
    total = sum(by_type.values()) if by_type else 0
    if total > 0:
        text += " (cost share: " + ", ".join(f"{k.replace('_', ' ')} {by_type.get(k, 0) / total:.0%}"
                                             for k in COST_TYPES) + (
            f"; {rec['cost_type_unknown']} jobs without by_model" if rec.get("cost_type_unknown") else "") + ")"
    return text


def meters_text(rec: dict) -> str:
    seen = lambda v: f"{v:.2f} (±0.01)" if v is not None else "not seen"
    return f"{seen(rec.get('meter'))}; five-hour {seen(rec.get('meter_5h'))}"


def et_label(value) -> str:
    t = ts(value)
    return t.astimezone(ET).strftime("%a %H:%M ET") if t else "?"


def week_start(now: datetime) -> str:
    local = now.astimezone(ET)
    monday = (local - timedelta(days=local.weekday())).replace(hour=0, minute=0, second=0, microsecond=0)
    return iso(monday)


def et_date(dt: datetime) -> str:
    return dt.astimezone(ET).date().isoformat()


def slug(title: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", (title or "").lower())[:40].strip("-") or "task"


def safe_title(title: str) -> str:
    """Titles go into the board and a comment: no mentions, no HTML, one line."""
    text = " ".join((title or "").split())[:80]
    return text.replace("@", "(at)").replace("<", "&lt;").replace(">", "&gt;")


def tier_up(tier: str, cfg) -> str:
    order = cfg["tier_order"]
    return order[min(order.index(tier) + 1, len(order) - 1)] if tier in order else tier


def head_reviewed(head: str, pushed: str, comments: list[dict], reviews: list[dict] = ()) -> bool:
    """W2o: the review wake's test that a PR is already reviewed at `head`. `comments` are trusted. A comment
    or review newer than the head push counts when it holds the exact-head marker (architect_apply.review_marker),
    starts with `Changes requested:`, or is an approval of the head. A review counts only for the full head id."""
    for c in comments:
        body = c["body"]
        if (c["created_at"] or "") < pushed:
            continue
        a = _APPROVAL.match(body)
        if (architect_apply.review_marker(body, head) or body.startswith("Changes requested:")
                or (a and head.startswith(a.group(1)))):
            return True
    return any(r.get("commit_id") == head and (r.get("state") or "").upper() not in ("DISMISSED", "PENDING")
               and architect_apply.review_marker(r.get("body"), head) for r in reviews)


def issue_prepped(since: str, comments: list[dict]) -> bool:
    """W2o: an issue already has a trusted `Review prep:` comment newer than its needs/* label."""
    return bool(since) and any(c["body"].startswith("Review prep:") and (c["created_at"] or "") >= since
                               for c in comments)


def item_key(item: dict) -> str:
    """Wake key (rule 8): number, head sha or body hash, sorted needs/* labels."""
    if item.get("entry"):  # an inbox/assessment entry: its id and a hash of its text (a change is a new state)
        return f"{item['key']}:{hashlib.sha1((item.get('title') or '').encode()).hexdigest()[:12]}"
    ident = item.get("head_sha") or hashlib.sha1((item.get("body") or "").encode()).hexdigest()[:12]
    needs = sorted(lb for lb in item.get("labels", []) if lb.startswith("needs/"))
    return f"{item['number']}:{ident}:{','.join(needs)}"


def content_item_key(item: dict, state: dict | None) -> str:
    """`item_key` with a PR's content head (0040 §3 step 5, A279) while the board state's `content_head` record
    still sees this head, so a pack's keys match the wake keys Tick writes for a carried merge-of-main head."""
    rec = ((state or {}).get("content_head") or {}).get(str(item.get("number")))
    head = item.get("head_sha")
    if head and isinstance(rec, dict) and rec.get("seen") == head and isinstance(rec.get("head"), str):
        return item_key({**item, "head_sha": rec["head"]})
    return item_key(item)


def record_sightings(st: dict, keys, when: str, run: str | None = None) -> None:
    """Record that an Architect run saw these wake keys (`architect_hist` in the board state).

    Each key keeps `first` and `second` (the first and the second sighting), `last` and the `run` that made
    the latest one. The same run reaching here twice (its ledger line and its board write, or a replayed
    report) counts once: by run id, or without one, by a sighting within ten minutes of the last."""
    hist = st.setdefault("architect_hist", {})
    at = ts(when)
    for k in keys:
        if not isinstance(k, str):
            continue
        e = hist.get(k)
        if not isinstance(e, dict) or not ts(e.get("first")):
            hist[k] = {"first": when, "last": when, "run": run}
            continue
        last = ts(e.get("last"))
        if (run and e.get("run") == run) or ((not run or not e.get("run")) and at and last
                                              and abs((at - last).total_seconds()) < 600):
            continue
        if not e.get("second") and at and at > ts(e["first"]):
            e["second"] = when
        if at and (not last or at > last):
            e["last"], e["run"] = when, run


def approval_carries(compare: dict, head: str, sha7: str) -> bool:
    """True when every commit on the branch's first-parent path from the approved sha to head is a
    two-parent, verified, GitHub-made (web-flow) merge."""
    if compare.get("status") != "ahead":
        return False
    commits = {c["sha"]: c for c in compare.get("commits", [])}
    cur = head
    while not cur.startswith(sha7):
        c = commits.get(cur)
        if (not c or len(c.get("parents", [])) != 2
                or not ((c.get("commit") or {}).get("verification") or {}).get("verified")
                or ((c.get("committer") or {}).get("login") or "") != "web-flow"):
            return False
        cur = c["parents"][0]["sha"]
    return True


def usage_periods(cfg: dict) -> list[tuple[str | None, str]]:
    """(name, start) per usage period: the named checkpoints (config "usage_checkpoints"), then the unnamed
    "usage_baseline" unless a checkpoint starts at the same time. fold_ledger and load_snapshot both use this,
    so the ledger is read whole only when a period it will count has not been backfilled."""
    cps = [(str(c["name"]), c["t"]) for c in cfg.get("usage_checkpoints") or []
           if isinstance(c, dict) and c.get("name") and c.get("t")]
    base = cfg.get("usage_baseline")
    if base and base not in {when for _, when in cps}:
        cps.append((None, base))
    return cps


def v3_entry(cfg: dict) -> dict | None:
    """The `v3` entry of "usage_checkpoints", or None."""
    return next((c for c in cfg.get("usage_checkpoints") or []
                 if isinstance(c, dict) and c.get("name") == "v3" and c.get("t")), None)


def archive_due(cfg: dict, st: dict, now: datetime) -> bool:
    """W2m (0034 §6.7): the `v3` start has passed and the pre-v3 archive's comment is not yet known, so the
    whole ledger is read once to look for it (a lost state, or a comment not yet seen)."""
    entry = v3_entry(cfg)
    if not entry or (ts(entry["t"]) or now + timedelta(days=1)) > now:
        return False
    cur = st.get("checkpoint_archive")
    return not (isinstance(cur, dict) and cur.get("boundary") == entry["t"] and cur.get("comment_id"))


def meter_scan_due(rec: dict) -> bool:
    """A saved named checkpoint that still has no meter and has not yet had the whole ledger searched for one."""
    return "meter" in rec and rec["meter"] is None and not rec.get("meter_scanned")


def codex_slots(line: str) -> int:
    """`slots: N` in the Codex status line (codex_worker.py); a line without it counts as 1 slot."""
    m = re.search(r"\bslots\s*[:=]\s*(\d+)", line or "")
    return int(m.group(1)) if m else 1


def codex_online(line: str, now: datetime, cfg) -> bool:
    """First line of the Codex issue, e.g. `codex: state=online; last_seen=2026-11-28T15:00:00Z`."""
    seen = re.search(r"last_seen\s*[:=]\s*([0-9][0-9T:.+\-Z]*)", line or "")
    state = re.search(r"\bstate\s*[:=]\s*([\w-]+)", line or "")
    if not seen or not state or state.group(1).lower().startswith(("offline", "cooldown")):
        return False
    age = minutes(now, seen.group(1))
    return age is not None and -5 <= age <= cfg["codex_online_minutes"]


# ---------- failed-dispatch reconciliation ----------
# A dispatch action may carry `undo`: {"what", "state": [entries], "post": [{"when": index|None, "action"}]}.
# When the dispatch fails (or is skipped because the action before it failed), write_board restores the
# state entries and runs the `post` actions whose `when` action (an index into the action list) succeeded.

def _parent(state: dict, path: list, create: bool):
    d = state
    for k in path[:-1]:
        nxt = d.get(k) if isinstance(d, dict) else None
        if not isinstance(nxt, dict):
            if not create:
                return None
            nxt = d[k] = {}
        d = nxt
    return d


def restore_state(state: dict, e: dict) -> None:
    path = e["path"]
    if "insert" in e:
        lst = _parent(state, path, True).setdefault(path[-1], [])
        if e["insert"] not in lst:
            lst.insert(min(e["index"], len(lst)), e["insert"])
    elif e.get("absent"):
        d = _parent(state, path, False)
        if d is not None:
            d.pop(path[-1], None)
    else:
        _parent(state, path, True)[path[-1]] = e["value"]


def reconcile_dispatches(gh, cfg: dict, new_state: dict, results) -> list[str]:
    """Undo what each failed dispatch assumed; returns one board line per failed dispatch."""
    lines = []
    for a, err in results:
        undo = a.get("undo") if a.get("op") in ("dispatch", "comment") else None
        if not err or not undo:
            continue
        for e in undo["state"]:
            restore_state(new_state, e)
        if a["op"] == "comment":  # W2m: the archive post failed; nothing was recorded, so the next tick posts it
            lines.append(f"- {undo['what']}: post failed ({safe_title(err)}); will retry next tick")
            continue
        post = [p["action"] for p in undo["post"]
                if p.get("when") is None or (p["when"] < len(results) and not results[p["when"]][1])]
        failed = [e for _, e in apply(gh, post, cfg) if e] if post else []
        lines.append(f"- {undo['what']}: dispatch failed ({safe_title(err)}); will retry next tick"
                     + ("; release incomplete" if failed else ""))
    return lines


# ---------- owner answers (0034 section 6.2, Stage 2a) and shadow reader (Stage 1b) ----------

def owner_answers_on(cfg: dict) -> bool:
    return bool((cfg.get("owner_answers") or {}).get("enabled"))


def shadow_on(cfg: dict) -> bool:
    return bool((cfg.get("snapshot_shadow") or {}).get("enabled"))


def app_slug(obj: dict) -> str | None:
    """The app that posted a comment or made an event (`performed_via_github_app`), or None."""
    app = (obj or {}).get("performed_via_github_app")
    if not app:
        return None
    return (app.get("slug") or app.get("name") or "unknown") if isinstance(app, dict) else str(app)


def rest_comment(c: dict) -> dict:
    """A snapshot comment in the REST shape `owner_answer` reads."""
    return {"user": {"login": c.get("author") or ""}, "body": c.get("body") or "",
            "created_at": c.get("created_at"), "performed_via_github_app": c.get("performed_via_github_app")}


def shadow_read(gh, cfg: dict, snap: dict, now: datetime, tick_id: int) -> dict | None:
    """Every `every_n_ticks`-th pass: snapshot.py's view against Tick's, for the log and one board line.
    Never raises: the shadow reader must not change or stop a pass."""
    if not shadow_on(cfg):
        return None
    every = max(1, int((cfg.get("snapshot_shadow") or {}).get("every_n_ticks") or 1))
    if tick_id % every:
        return None
    try:
        new = snapmod.summarize(snapmod.fetch(gh, cfg), cfg, now)
        scan = dict(new.get("scan") or {})
        diffs = snapmod.differences(new, snap)
    except Exception as e:  # noqa: BLE001 - shadow only: report it, never act on it
        return {"tick": tick_id, "n": None, "not_compared": ["all"],
                "lines": [f"not compared: {type(e).__name__}: {e}"]}
    lines = [f"{sec}: not compared ({why})" for sec, why in sorted(scan.items())] + diffs
    return {"tick": tick_id, "n": len(diffs), "not_compared": sorted(scan), "lines": lines}


# ---------- surfaces (0034 section 5, Stage 1a) ----------

SURFACES = (("inbox", "inbox_issue", "IB"), ("assessment", "assessment_issue", "WA"))
ENTRIES_START, ENTRIES_END = "<!-- entries:start -->", "<!-- entries:end -->"


def lead_on(cfg: dict) -> bool:
    return bool((cfg.get("lead") or {}).get("enabled"))


def merge_check_on(cfg: dict) -> bool:
    return bool((cfg.get("merge_check") or {}).get("enabled"))


ARCHITECT_ONLY_PATHS = ("tools/lab/config.json", "tools/lab/tick.py", "tools/lab/verdict.py",
                        "tools/lab/architect_apply.py", "tools/lab/publish.py", "tools/lab/block.py")


def architect_only_paths(cfg: dict) -> tuple:
    """A27: exact paths only the Architect may approve. A missing, empty or malformed key means the default."""
    got = cfg.get("architect_only_paths")
    if isinstance(got, list) and got and all(isinstance(p, str) for p in got):
        return tuple(got)
    return ARCHITECT_ONLY_PATHS


def approval_marker_on(cfg: dict) -> bool:
    return bool(cfg.get("approval_role_marker", False))


def surfaces_on(cfg: dict) -> bool:
    return bool((cfg.get("surfaces") or {}).get("enabled"))


def load_surface(saved) -> dict:
    """A surface state as stored in the board state; JSON made the open entries' integer IDs strings."""
    st = entries.new_state()
    if isinstance(saved, dict):
        st.update(saved)
        st["open"] = {int(k): v for k, v in (saved.get("open") or {}).items()}
    return st


def splice_entries(body: str, rendered: str) -> str:
    """Replace the text between the last entries markers; with no such pair, append one at the end."""
    j = body.rfind(ENTRIES_END)
    i = body.rfind(ENTRIES_START, 0, j) if j >= 0 else -1
    if i < 0:
        return f"{body}{chr(10) * 2 if body else ''}{ENTRIES_START}\n{rendered}{ENTRIES_END}\n"
    return f"{body[:i]}{ENTRIES_START}\n{rendered}{body[j:]}"


def _md_text(text) -> str:
    return (" ".join(str(text or "").split())[:100].replace("@", "(at)").replace("<", "&lt;")
            .replace(">", "&gt;").replace("[", "(").replace("]", ")"))


# ---------- Architect dispatch requests (0037 §7, WH5) ----------
# architect_apply.py writes the Architect's `dispatch` op to lab-state `dispatch_requests`:
# {"id", "role", "number", "reason", "at", "run"} (+ "tries" after a failed dispatch). Tick serves them first.

REQUEST_ROLES = ("builder", "fixer", "lead", "reviewer", "review", "workflow", "architect")
FOLLOW_UP_MINUTES = 30  # an `architect` request is one follow-up run at least this long after it was made
REQUEST_TRIES = 2  # a request whose dispatch failed this often is dropped
_WAIT = object()  # serve_request: keep the request for a later pass


def workflow_reviewer_on(cfg: dict) -> bool:
    return bool((cfg.get("workflow_reviewer") or {}).get("enabled"))


# ---------- the Workflow Reviewer's wake (0037 §3, WH4) ----------
# The state is the one `health/<state>` label on the health issue (#1381; config `health.issue`). Tick dispatches the
# reviewer by that state's cadence, and earlier on a new `workflow/attention` report or when health.py's suggested
# state is worse than the label on two passes in a row. Board state `workflow`: dispatched_at (the lock, cleared by the
# run's ledger line), last_dispatch_at, last_run_at, reports (the report numbers a dispatched run covered) and worse
# ({key "<suggested>><label>", since, passes, fired}).

HEALTH_STATES = ("critical", "recovering", "degraded", "stable")  # worst first: the label of the worst one present
HEALTH_RANK = {"stable": 0, "degraded": 1, "recovering": 1, "unknown": 1, "critical": 2}
WORSE_PASSES = 2
WORKFLOW_DEFAULTS = {"enabled": False, "model": "haiku", "escalation_model": "sonnet", "max_turns": 40, "budget_usd": 2,
                     "every_minutes": {"stable": 120, "degraded": 60, "critical": 30, "recovering": 30},
                     "min_gap_minutes": 20, "max_per_day": 30}


def workflow_settings(cfg: dict) -> dict:
    got = cfg.get("workflow_reviewer") if isinstance(cfg.get("workflow_reviewer"), dict) else {}
    every = got.get("every_minutes") if isinstance(got.get("every_minutes"), dict) else {}
    return {**WORKFLOW_DEFAULTS, **got, "every_minutes": {**WORKFLOW_DEFAULTS["every_minutes"], **every}}


def health_label(labels) -> str | None:
    """The state the health issue's labels say: the worst `health/<state>` label on it, or None for none."""
    names = set(labels or ())
    return next((st for st in HEALTH_STATES if f"health/{st}" in names), None)


def health_worse(suggested, label) -> bool:
    """health.py's suggested state is worse than the label (no label counts as stable). Recovering ranks with
    degraded, so only a critical suggestion is worse than it; unknown is worse than stable only."""
    if not isinstance(suggested, str) or suggested not in HEALTH_RANK:
        return False
    return HEALTH_RANK[suggested] > HEALTH_RANK[label or "stable"]


def workflow_model(cfg: dict, label) -> str:
    """Haiku by default; Sonnet while the label is critical or recovering (A243)."""
    s = workflow_settings(cfg)
    return s["escalation_model"] if label in ("critical", "recovering") else s["model"]


REVIEW_REQUEST_ROLES = ("review", "reviewer")  # a dispatch for these names its item in `<role>.requested`


def request_ok(r) -> bool:
    """A well-formed `dispatch_requests` entry; anything else is dropped without a comment."""
    n = r.get("number") if isinstance(r, dict) else None
    return (isinstance(r, dict) and isinstance(r.get("id"), str) and r.get("role") in REQUEST_ROLES
            and isinstance(n, int) and not isinstance(n, bool) and n > 0 and isinstance(r.get("reason"), str)
            and ts(r.get("at")) is not None)


# ---------- urgent and full-review Architect runs (0037 §4, §6, WH3) ----------
# Two entitlements the ordinary wake cannot suppress. The mode is the run's reason (`architect urgent`,
# `architect full-review`) and lab-state `architect.mode` while the run is queued or running.

URGENT_LABEL = "urgent-architect"
HEALTH_LABELS = ("health/stable", "health/degraded", "health/critical", "health/recovering")
URGENT_DEFAULTS = {"max_per_day": 6, "retry_minutes": 15, "max_attempts": 3}
FULL_REVIEW_DEFAULTS = {"every_minutes": 180, "max_per_day": 8}
URGENT_RUNS_KEPT = 20
URGENT_LOG_HOURS = 24  # the urgent cap counts the runs of the last 24 h, as agent-health.yml (WH6) does


def mode_settings(cfg: dict, key: str) -> dict:
    defaults = URGENT_DEFAULTS if key == "urgent" else FULL_REVIEW_DEFAULTS
    got = cfg.get(key) if isinstance(cfg.get(key), dict) else {}
    return {k: got[k] if isinstance(got.get(k), (int, float)) and not isinstance(got.get(k), bool) else v
            for k, v in defaults.items()}


# ---------- decide ----------

class _Decider:
    def __init__(self, snap: dict, cfg: dict, now: datetime):
        self.snap, self.cfg, self.now, self.nowiso = snap, cfg, now, iso(now)
        self.trusted = {x.lower() for x in snap.get("trusted_logins", [])}
        self.owner = snap.get("owner_login", "")
        self.board = snap["board"]["number"]
        self.special = {self.board, cfg["ledger_issue"], cfg["codex_issue"]}
        self.old_state = read_state(snap["board"]["body"])
        self.state = json.loads(json.dumps(self.old_state))
        self.actions: list[dict] = []
        self.labels = {self.board: set(snap["board"]["labels"])}
        self.issues = {i["number"]: i for i in snap["issues"] if i["number"] not in self.special}
        self.prs = {p["number"]: p for p in snap["prs"]}
        for item in list(self.issues.values()) + list(self.prs.values()):
            self.labels[item["number"]] = set(item["labels"])
        self.blocks = {n: block.parse_block(i["body"]) for n, i in self.issues.items()}
        self.flight = snap.get("runs_in_flight", [])
        self.dispatched = 0
        self.dispatchable = 0
        self.pr_next: dict[int, str] = {}
        self.lead_sent: set[int] = set()  # A261: PRs in this pass's Lead dispatch; the review roles skip them
        self.lead_prs: list[int] = []  # green merge: architect PRs routed to the live Lead this tick (W2c)
        self.pr_verdict: dict[int, str] = {}
        self.ready_note: dict[int, str] = {}
        self.surface: dict[str, dict] = {}  # folded state per surface (only with surfaces.enabled)
        self.scan: dict[str, str] = {}
        self.served: set[int] = set()  # WH5: issues and PRs a dispatch request started a job on this pass
        self.limit_waiting = 0  # WH5: dispatch requests kept for the Claude limit on this pass

    # --- action helpers (each keeps self.labels in step with what apply will do) ---
    def act(self, op: str, **kw) -> None:
        self.actions.append({"op": op, **kw})

    def was(self, *path) -> dict:
        """A state entry that puts `path` back as it is now (before a dispatch changes it)."""
        d = self.state
        for k in path[:-1]:
            d = d.get(k) if isinstance(d, dict) else None
        if isinstance(d, dict) and path[-1] in d:
            return {"path": list(path), "value": json.loads(json.dumps(d[path[-1]]))}
        return {"path": list(path), "absent": True}

    def add(self, n: int, label: str, comment: str | None = None) -> bool:
        if label in self.labels.setdefault(n, set()):
            return False
        self.labels[n].add(label)
        self.act("add_labels", number=n, labels=[label])
        if comment:
            self.act("comment", number=n, body=comment)
        return True

    def remove(self, n: int, label: str) -> None:
        if label in self.labels.get(n, set()):
            self.labels[n].discard(label)
            self.act("remove_label", number=n, label=label)

    def swap(self, n: int, to: str, needs_prev: bool = False) -> None:
        if {lb for lb in self.labels[n] if lb.startswith("status/")} == {to}:
            return
        self.labels[n] = {lb for lb in self.labels[n] if not lb.startswith("status/")} | {to}
        self.act("swap_status", number=n, to=to, **({"needs_prev": True} if needs_prev else {}))

    def dispatch(self, workflow: str, inputs: dict, needs_prev: bool = False, undo: dict | None = None,
                 why: dict | None = None) -> None:
        """`why` (A281): fields the ledger keeps with the dispatch op (`model_reason`, `wake`); never sent as inputs."""
        self.act("dispatch", workflow=workflow, inputs={k: str(v) for k, v in inputs.items()},
                 **({"needs_prev": True} if needs_prev else {}), **({"undo": undo} if undo else {}),
                 **({"why": why} if why else {}))
        if workflow == BUILD_WF and inputs.get("mode") != "probe":
            self.dispatched += 1

    # --- facts ---
    def is_trusted(self, login) -> bool:
        return bool(login) and login.lower() in self.trusted

    def status(self, n: int) -> str | None:
        return next((lb for lb in STATUSES if lb in self.labels.get(n, ())), None)

    def issue_trusted(self, n: int) -> bool:
        issue = self.issues[n]
        if not self.is_trusted(issue.get("author")):
            return False
        return "status/ready" not in issue["labels"] or self.is_trusted(issue.get("ready_actor"))

    def task(self, n: int) -> block.Block | None:
        return self.blocks.get(n, (None, []))[0]

    def runs(self, kind: str) -> list[dict]:
        out = []
        for run in self.flight:
            title = run.get("display_title") or ""
            if run["workflow"] == ARCH_WF:
                k = ("reviewer" if title.startswith("reviewer") else
                     "review" if title.startswith("review") else
                     "lead" if title.startswith("lead") else
                     "workflow" if title.startswith("workflow") else "architect")
            elif title.startswith("probe"):
                k = "probe"
            else:
                k = "fix" if title.startswith("fix") else "build"
            if k == kind:
                out.append(run)
        return out

    def run_target(self, kind: str) -> set[int]:
        """Issue numbers (build) or PR numbers (fix) with a run in flight."""
        out = set()
        for run in self.runs(kind):
            m = _RUN_TITLE.match(run.get("display_title") or "")
            if m:
                out.add(int(m.group(3)) if kind == "fix" and m.group(3) else int(m.group(2)))
        return out

    def free_slots(self) -> int:
        return self.cfg["slots"] - len(self.runs("build")) - len(self.runs("fix")) - self.dispatched

    def comments(self, item: dict) -> list[dict]:
        return [c for c in item.get("comments", []) if self.is_trusted(c.get("author"))]

    # --- rule 0 ---
    def fold_ledger(self) -> None:
        st, ws, today = self.state, week_start(self.now), et_date(self.now)
        self.migrate_legacy_seen()
        week = st.get("week") or {}
        if week.get("start") != ws:
            week = {"start": ws, "jobs": 0, "tokens": 0, "output": 0, "cache_read": 0, "cost_usd": 0.0}
        day = st.get("day") or {}
        if day.get("date") != today:
            day = {"date": today, "jobs": 0, "architect_runs": 0, "reviewer_runs": 0}
        # Usage since named checkpoints (config "usage_checkpoints") and the unnamed "usage_baseline",
        # each backfilled once and independent of the ET week reset.
        cps = usage_periods(self.cfg)
        saved = {**(st.get("checkpoints") or {}), None: st.get("since") or {}}
        recs, fresh, full, want = {}, set(), set(), set()
        for name, when in cps:
            rec = saved.get(name) or {}
            if rec.get("start") != when:
                rec = {"start": when, "jobs": 0, "tokens": 0, "output": 0, "cache_read": 0,
                       **({"meter": None} if name else {}),
                       **({"by_pool": {}, "unattributed": 0} if name == "v3" else {})}
                fresh.add(name)
            recs[name] = rec
            if name:
                if rec.get("meter") is None:
                    want.add(name)
                if meter_scan_due(rec):
                    full.add(name)  # read whole by load_snapshot: search it once for the first reading
        best: dict = {}
        best5: dict = {}
        # W2l (0034 §6.7): with a `v3` checkpoint, periods take a line by its run start, earlier ones frozen at it.
        v3_at = ts(recs["v3"]["start"]) if "v3" in recs else None
        cursor = st.get("ledger_cursor") or 0
        # v2 events fold once: IDs of this ET week live in the week record; `pass_seen` covers this read.
        week_ids = list(week.get("event_ids") or [])
        known, pass_seen = set(week_ids), set()
        for line in sorted(self.snap.get("ledger", []), key=lambda ln: ln["_comment_id"]):
            old = line["_comment_id"] <= cursor
            eid = line["event_id"] if line.get("v") == 2 and isinstance(line.get("event_id"), str) else None
            if old and not fresh and not full:
                if eid:
                    pass_seen.add(eid)
                continue
            if not old:
                cursor = line["_comment_id"]  # advances even when the comment turns out to be a duplicate
            if line.get("kind") not in ("job", "architect"):
                continue
            if eid:
                if eid in pass_seen or (not old and eid in known):
                    continue
                pass_seen.add(eid)
            v2_tokens = line.get("tokens") if isinstance(line.get("tokens"), dict) else {}
            unreported = 1 if eid and not any(ledger.reported_number(v) is not None for v in v2_tokens.values()) else 0
            t = ts(line.get("t")) or ts(line.get("_created_at")) or self.now
            started = ts(ledger.run_start(line)) if v3_at else None
            for name, rec in recs.items():
                if iso(t) >= rec["start"] and name in want:  # earliest reading by event time, then comment id
                    key = (t, line["_comment_id"])
                    for window, bests in (("seven_day", best), ("five_hour", best5)):
                        reading = _meter(line, window)
                        if reading is not None and (name not in bests or key < bests[name][0]):
                            bests[name] = (key, reading)
                if old and name not in fresh:
                    continue
                if v3_at:
                    if started is None:  # no readable start: in no period; the v3 record keeps the count
                        if name == "v3":
                            rec["unattributed"] = rec.get("unattributed", 0) + 1
                        continue
                    if started < ts(rec["start"]) or (name != "v3" and started >= v3_at):
                        continue
                elif iso(t) < rec["start"]:
                    continue
                tk = line.get("tokens") if isinstance(line.get("tokens"), dict) else {}
                rec["tokens"] += int(sum(_number(v) for v in tk.values()))
                rec["output"] += int(_number(tk.get("output")))
                rec["cache_read"] += int(_number(tk.get("cache_read")))
                rec["jobs"] += 1
                add_cost(rec, line)
                if unreported:
                    rec["tokens_unreported"] = rec.get("tokens_unreported", 0) + 1
                if name == "v3":
                    pool = line.get("pool") if isinstance(line.get("pool"), str) and line.get("pool") else "unknown"
                    bp = rec.setdefault("by_pool", {}).setdefault(
                        pool, {"jobs": 0, "tokens": 0, "output": 0, "cache_read": 0})
                    bp["tokens"] += int(sum(_number(v) for v in tk.values()))
                    bp["output"] += int(_number(tk.get("output")))
                    bp["cache_read"] += int(_number(tk.get("cache_read")))
                    bp["jobs"] += 1
                    if unreported:
                        bp["tokens_unreported"] = bp.get("tokens_unreported", 0) + 1
            if old:
                continue
            if iso(t) >= ws:
                # Hand-posted lines (a cloud Architect's usage line) may carry text where numbers go.
                add_cost(week, line)
                tokens = line.get("tokens") if isinstance(line.get("tokens"), dict) else {}
                week["tokens"] += int(sum(_number(v) for v in tokens.values()))
                week["output"] = week.get("output", 0) + int(_number(tokens.get("output")))
                week["cache_read"] = week.get("cache_read", 0) + int(_number(tokens.get("cache_read")))
                week["jobs"] += 1
                if unreported:
                    week["tokens_unreported"] = week.get("tokens_unreported", 0) + 1
                if eid:
                    week_ids.append(eid)
                    known.add(eid)
            if et_date(t) == today:
                day["jobs"] = day.get("jobs", 0) + 1
            limit = line.get("limit") if isinstance(line.get("limit"), dict) else {}
            if limit.get("hit"):
                cd = st.setdefault("cooldown", {})
                if not cd.get("since"):
                    cd.update(since=iso(t), last_probe=None)
                # A reset more than 8 days out is not a Claude limit (weekly at most): treat it as
                # unknown, so the probes run instead of a stall until a far-off date.
                until = ts(limit.get("resets_at"))
                if until and until > t + timedelta(days=8):
                    until = None
                cd.update(until=iso(until) if until else None, reason=str(limit.get("text") or "limit")[:200])
                if isinstance(line.get("issue"), int) and line["issue"] not in cd.setdefault("interrupted", []):
                    cd["interrupted"].append(line["issue"])
                if line.get("role") == "architect":
                    st.setdefault("architect", {})["missed"] = True
            elif line.get("role") == "probe" and line.get("outcome") == "ok":
                self.clear_cooldown()
            if line.get("kind") == "architect" and line.get("role") == "lead":
                # W2h (P12/P13): a Lead completion touches Lead state only, never the Architect's lock, seen or
                # sightings. Monotone in the line's time, so a replay or a different order gives the same state.
                lead = st.setdefault("lead", {})
                last, sent = ts(lead.get("last_run_at")), ts(lead.get("dispatched_at"))
                if not last or t > last:
                    lead["last_run_at"] = iso(t)
                    lead["failed_launches"] = 0
                if not sent or sent <= t:  # a later dispatch keeps its lock
                    lead["dispatched_at"] = None
            elif line.get("kind") == "architect":
                who = line.get("role") if line.get("role") in ("reviewer", "review", "workflow") else "architect"
                rec = st.setdefault(who, {})
                rec.update(last_run_at=iso(t), seen=[k for k in line.get("seen") or [] if isinstance(k, str)]
                           if isinstance(line.get("seen"), list) else [], dispatched_at=None)
                if who == "architect":
                    record_sightings(st, rec["seen"], iso(t), line.get("run") if isinstance(line.get("run"), str) else None)
                if who == "architect" and not limit.get("hit"):
                    rec["missed"] = False
        for name, (_, reading) in best.items():
            recs[name]["meter"] = reading
        for name, (_, reading) in best5.items():
            if recs[name].get("meter_5h") is None:
                recs[name]["meter_5h"] = reading
        for name in full - fresh:  # a fresh record is read whole anyway; its flag is set on the next pass
            recs[name]["meter_scanned"] = True
        if week_ids:
            week["event_ids"] = week_ids[-EVENT_ID_CAP:]
        st.update(week=week, day=day, ledger_cursor=cursor)
        self.archive_pre_v3(cps, recs)
        if None in recs:
            st["since"] = recs.pop(None)
        if recs:
            st["checkpoints"] = recs

    archive_view = None  # W2m: {"url", "late", "starts"} once the archive comment is known

    def archive_pre_v3(self, cps: list, recs: dict) -> None:
        """W2m (0034 §6.7): once the `v3` start has passed, post the frozen pre-v3 totals once on the ledger.
        Keyed by the boundary: state `checkpoint_archive`, else an `archive` line found in the ledger."""
        entry = v3_entry(self.cfg)
        if not entry or "v3" not in recs:
            return
        boundary, st = recs["v3"]["start"], self.state
        start = ts(boundary)
        if start is None or start > self.now:
            return
        frozen = [(n, w) for n, w in cps if n != "v3" and (ts(w) or start) < start]
        # periods overlap (each runs to the boundary), so the earliest holds every frozen line: count by the largest
        now_jobs = max([recs[n].get("jobs", 0) for n, _ in frozen] or [0])
        cur = st.get("checkpoint_archive")
        if not (isinstance(cur, dict) and cur.get("boundary") == boundary):
            cur = None
        if not (cur and cur.get("comment_id")):
            found = next((ln for ln in sorted(self.snap.get("ledger", []), key=lambda ln: ln["_comment_id"])
                          if ln.get("kind") == "archive" and ln.get("boundary") == boundary), None)
            if found:
                jobs = max([int(c["totals"].get("jobs") or 0) for c in found.get("checkpoints") or []
                            if isinstance(c, dict) and isinstance(c.get("totals"), dict)] or [0])
                cur = {"boundary": boundary, "comment_id": found["_comment_id"],
                       "jobs": cur["jobs"] if cur and isinstance(cur.get("jobs"), int) else jobs}
                st["checkpoint_archive"] = cur
        if cur is None:
            totals = {w: {k: v for k, v in json.loads(json.dumps(recs[n])).items() if k != "meter_scanned"} for n, w in frozen}
            record = {"kind": "archive", **ledger.archive_record(frozen, totals, boundary), "sha": entry.get("sha")}
            body = "```json\n" + json.dumps(record, separators=(",", ":"), ensure_ascii=False) + "\n```"
            st["checkpoint_archive"] = {"boundary": boundary, "comment_id": None, "jobs": now_jobs}
            self.act("comment", number=self.cfg["ledger_issue"], body=body,
                     undo={"what": "pre-v3 archive", "state": [{"path": ["checkpoint_archive"], "absent": True}],
                           "post": []})
            return
        if cur.get("comment_id"):
            self.archive_view = {
                "url": f"https://github.com/{self.cfg['repo']}/issues/{self.cfg['ledger_issue']}"
                       f"#issuecomment-{cur['comment_id']}",
                "late": max(0, now_jobs - int(cur.get("jobs") or 0)), "starts": {w for _, w in frozen}}

    def since_lines(self, st: dict) -> list[str]:
        """One board line per usage checkpoint (named ones, then the unnamed baseline)."""
        recs = [(n["name"], (st.get("checkpoints") or {}).get(n["name"])) for n in self.cfg.get("usage_checkpoints") or []
                if isinstance(n, dict) and n.get("name")]
        base = self.cfg.get("usage_baseline")
        if base and base not in {c.get("t") for c in self.cfg.get("usage_checkpoints") or [] if isinstance(c, dict)}:
            recs.append((None, st.get("since")))
        out = []
        view = self.archive_view
        for name, rec in recs:
            if not rec or (view and rec.get("start") in view["starts"]):
                continue  # frozen and archived: not a live usage line
            label = f"{name} ({rec['start']} UTC)" if name else et_label(rec["start"])
            out.append(f"**Since {label}:** {rec.get('jobs', 0)} jobs, {rec.get('tokens', 0):,} tokens "
                       f"({rec.get('tokens', 0) - rec.get('cache_read', 0):,} new, {rec.get('cache_read', 0):,} cache read, "
                       f"{rec.get('output', 0):,} output)" + cost_text(rec)
                       + (f"; meter at start: {meters_text(rec)}" if name else ""))
        if view:
            out.append(f"**Archive (before v3):** {view['url']}"
                       + (f"; archived totals exclude {view['late']} late lines" if view["late"] else ""))
        return out

    def clear_cooldown(self) -> None:
        cd = self.state.get("cooldown") or {}
        self.state["cooldown"] = {"until": None, "since": None, "reason": None, "last_probe": None,
                                  "interrupted": cd.get("interrupted", [])}

    def in_cooldown(self) -> bool:
        return bool((self.state.get("cooldown") or {}).get("since"))

    # --- rule 2 ---
    def cooldown(self) -> None:
        cd = self.state.get("cooldown") or {}
        if cd.get("since"):
            until = ts(cd.get("until"))
            if until:
                if self.now >= until:
                    self.clear_cooldown()
            elif not self.runs("probe"):
                since_m = minutes(self.now, cd["since"]) or 0
                probe_m = minutes(self.now, cd.get("last_probe"))
                due = (probe_m is None and since_m >= 60
                       or probe_m is not None and since_m < 360 and probe_m >= 60
                       or probe_m is not None and since_m >= 360 and probe_m >= 360)
                if due:
                    self.dispatch(BUILD_WF, {"issue": self.board, "mode": "probe", "tier": "light",
                                             "attempt": 1, "pr": ""},
                                  undo={"what": "probe", "state": [self.was("cooldown", "last_probe")], "post": []})
                    cd["last_probe"] = self.nowiso
        if self.in_cooldown():
            self.add(self.board, "agents/cooldown")
        else:
            self.remove(self.board, "agents/cooldown")

    # --- rule 3 ---
    def dep_state(self, d: int) -> tuple[str, str | None]:
        if d in self.issues or d in self.prs:
            return "open", None
        info = self.snap.get("deps", {}).get(str(d)) or {"state": "missing"}
        return info.get("state", "missing"), info.get("state_reason")

    def unblock(self) -> None:
        for n in sorted(self.issues):
            if not self.status(n) or not self.issue_trusted(n):
                continue
            b, errors = self.blocks[n]
            if b is None:
                self.add(n, NL, "Task block invalid:\n" + "\n".join(f"- {e}" for e in errors))
                continue
            if self.status(n) != "status/queued":
                continue
            states = {d: self.dep_state(d) for d in b.depends}
            bad = [d for d, (s, r) in states.items() if s != "open" and (s != "closed" or r != "completed")]
            if bad:
                self.add(n, NL, "Dependency not completed: " + ", ".join(
                    f"#{d} ({states[d][0]}, {states[d][1] or 'no reason'})" for d in bad) + ".")
            elif all(s == "closed" for s, _ in states.values()):
                if b.release == "auto":
                    self.swap(n, "status/ready")
                    self.act("comment", number=n, body="Released: dependencies merged.")
                elif b.release == "architect":
                    self.add(n, NA, "Release decision needed: dependencies merged.")
                else:
                    self.add(n, NO)

    # --- rules 4 and 5 ---
    def pr_task(self, pr: dict):
        """(tracked, class, issue number, block) for a PR."""
        if not self.is_trusted(pr.get("author")) or not pr.get("same_repo"):
            return False, None, None, None
        if pr["head_ref"].startswith(("architect/", "lead/")):
            return True, "lead", None, None
        n = pr.get("task_issue")
        if not pr["head_ref"].startswith("task/") or n not in self.issues or not self.issue_trusted(n):
            return False, None, None, None
        b = self.task(n)
        return (True, b.merge, n, b) if b else (False, None, None, None)

    def tracked(self):
        for n in sorted(self.prs):
            ok, cls, issue, b = self.pr_task(self.prs[n])
            if ok:
                yield self.prs[n], cls, issue, b

    def verdict_prs(self):
        """Every open PR by a trusted author from this repository, on any branch. Tick enforces
        lab/verdict at merge time (it is not a required status check on main unless doctor_expect
        says so), so a PR that is not a task or Architect PR (the owner's, a cloud session's) gets
        one too, to be mergeable. Merging and fixing stay with tracked()."""
        for n in sorted(self.prs):
            pr = self.prs[n]
            if self.is_trusted(pr.get("author")) and pr.get("same_repo"):
                yield pr

    def verdicts(self) -> None:
        pending_seen = {}
        for pr in self.verdict_prs():
            state, desc = verdict.compute(pr.get("runs", []), pr.get("head_pushed_at"), self.now, self.cfg,
                                         pr.get("changed_paths"), self.cfg.get("verdict_optional_paths"))
            self.pr_verdict[pr["number"]] = state
            latest = verdict.latest_runs(pr.get("runs", []))
            reds = [r for r in _own_latest(pr.get("runs", [])).values() if r.get("conclusion") in verdict.RED]
            req = latest.get(self.cfg["verdict_required_workflow"])
            url = (reds[0] if reds and state == "failure" else req or {}).get("html_url", "")
            cur = pr.get("verdict") or {}
            if (cur.get("state"), cur.get("description")) != (state, desc):
                self.act("set_status", sha=pr["head_sha"], state=state, description=desc, target_url=url)
            self.update_content_head(pr, state)
            if state == "pending":
                ch = self.content_head(pr["number"])
                pending_seen[ch] = (self.state.get("pending_seen") or {}).get(ch, self.nowiso)
        self.state["pending_seen"] = pending_seen

    def update_content_head(self, pr: dict, state: str) -> None:
        """0040 section 3 step 5: track the PR's content head in `state["content_head"][<n>]`
        (`head`: the content head, `seen`: the last head seen, `verdict`: the last terminal verdict of the
        era). A head reached only by web-flow merges of main (the snapshot's `content_carry`, one compare per
        new head) keeps the content head while the verdict is pending or the era's terminal verdict;
        anything else resets it to the current head."""
        n, head = str(pr["number"]), pr["head_sha"]
        recs = self.state.setdefault("content_head", {})
        rec = recs.get(n) if isinstance(recs.get(n), dict) else None
        term = state if state in ("success", "failure") else None
        fresh = {"head": head, "seen": head, "verdict": None, "at": self.nowiso}  # `at`: first seen (A280)
        if rec is None or not isinstance(rec.get("head"), str):
            recs[n] = {**fresh, "verdict": term}
            return
        if rec.get("seen") != head:
            if pr.get("content_carry") is True and rec["head"] != head and (
                    term is None or rec.get("verdict") in (None, term)):
                rec["seen"] = head
            else:
                recs[n] = rec = fresh
        elif term and rec.get("verdict") not in (None, term):  # the verdict changed on the same head
            recs[n] = rec = fresh
        if term:
            rec["verdict"] = term

    def content_head(self, n: int) -> str:
        """The PR's content head (0040 section 3 step 5): the earliest head reached from the current one by
        web-flow merges of main alone with no change of verdict, else the current head."""
        head = (self.prs.get(n) or {}).get("head_sha") or ""
        rec = (self.state.get("content_head") or {}).get(str(n))
        if isinstance(rec, dict) and rec.get("seen") == head and isinstance(rec.get("head"), str):
            return rec["head"]
        return head

    def pending_run_since(self, pr: dict) -> str | None:
        """Creation time of the oldest still-pending run among the workflows the verdict considers (the latest
        run per workflow: the required one and the configured optional ones seen on this head). None when
        no such run has a readable time, so there is no run age to report."""
        latest = verdict.latest_runs(pr.get("runs", []))
        names = [self.cfg["verdict_required_workflow"]] + [
            n for n in self.cfg.get("verdict_optional_workflows", []) if n in latest]
        times = [(ts(latest[n].get("created_at")), latest[n]["created_at"]) for n in names
                 if n in latest and latest[n].get("status") != "completed"]
        times = [x for x in times if x[0] is not None]
        return min(times, key=lambda x: x[0])[1] if times else None

    def stuck(self) -> None:
        for pr, _, _, _ in self.tracked():
            if self.pr_verdict[pr["number"]] != "pending":
                continue
            run_since = self.pending_run_since(pr)
            ch = self.content_head(pr["number"])
            since = run_since or pr.get("head_pushed_at") or (self.state.get("pending_seen") or {}).get(ch)
            if ch != pr["head_sha"]:  # a carried merge of main does not restart the timer
                seen = (self.state.get("pending_seen") or {}).get(ch)
                if seen and (ts(since) is None or (ts(seen) and ts(seen) < ts(since))):
                    since = seen
            if since is None or (minutes(self.now, since) or 0) <= self.cfg["verdict_stuck_minutes"]:
                continue
            if run_since:
                msg = f"Verdict stuck pending: a workflow run created {et_label(since)} is still not finished."
            else:
                msg = (f"Verdict stuck pending since {et_label(since)} (head pushed) "
                       "with no relevant run in progress.")
            self.add(pr["number"], NL, msg)

    def head_comment(self, pr: dict) -> dict | None:
        """The latest trusted Approved/Changes/INFRA/UNRELATED comment made after the head was pushed."""
        pushed = pr.get("head_pushed_at") or ""
        cands = [c for c in self.comments(pr) if c["body"].startswith(PR_PREFIXES) and c["created_at"] >= pushed]
        return max(cands, key=lambda c: c["created_at"]) if cands else None

    def approval_comment(self, pr: dict) -> dict | None:
        """The latest trusted `Approved for merge <sha>` comment, or None."""
        cands = [c for c in self.comments(pr) if _APPROVAL.match(c["body"])]
        return max(cands, key=lambda c: c["created_at"]) if cands else None

    def unanswered_request(self, pr: dict) -> str | None:
        """A261: the id of a trusted `Changes requested:` comment on this head that the latest approval does not
        answer, or None. An approval answers a request only if it is newer and has a line
        `Answers changes <comment id>: <reason>` for it. No approval comment: None (nothing to override)."""
        a = self.approval_comment(pr)
        if not a:
            return None
        pushed = pr.get("head_pushed_at") or ""
        answered = {m.group(1) for m in _ANSWERS.finditer(a["body"])}
        for c in sorted(self.comments(pr), key=lambda c: c["created_at"]):
            if not c["body"].startswith("Changes requested:") or c["created_at"] < pushed:
                continue
            if c.get("id") is None:
                return ""  # no id: unanswerable
            if c["created_at"] >= a["created_at"] or str(c["id"]) not in answered:
                return str(c["id"])
        return None

    def answer_missing(self, pr: dict) -> str | None:
        rid = self.unanswered_request(pr)
        if rid is None:
            return None
        return f"{ANSWER_MISSING} (request has no id)" if rid == "" else f"{ANSWER_MISSING} {rid}"

    def approval_missing(self, pr: dict) -> str | None:
        """The role-marked approval part of the merge check (W2d), or None."""
        c = self.approval_comment(pr)  # trusted only: the owner's login or the App
        if not c:
            return "no role-marked approval"
        if (c.get("author") or "").lower() != (self.owner or "").lower():  # the App: its role marker decides
            role = architect_apply.approval_role(c["body"])
            if role not in ("architect", "lead"):
                return "no role-marked approval"
            if role == "lead" and (NA in self.labels[pr["number"]] or self.design_record_pr(pr)
                                   or self.architect_only_pr(pr)):
                return "a Lead approval on an Architect-only item"
        return None

    def architect_only_pr(self, pr: dict) -> bool:
        """The PR changes a path in architect_only_paths (config, gate and approval code): never the Lead's."""
        only = architect_only_paths(self.cfg)
        return any(f in only for f in pr.get("changed_paths") or [])

    def paths_missing(self, pr: dict) -> str | None:
        """The path part of the merge check (0034 §3.1, §3.2, P9, P10), by the actual diff, for any class."""
        paths = pr.get("changed_paths")
        if paths is None:
            return "changed paths unknown"
        owner_paths = self.cfg.get("owner_merge_paths", [])
        if any(block.glob_match(f, g) for f in paths for g in owner_paths):
            return "protected path, the owner merges"
        if (any(block.glob_match(f, "tools/lab/**") for f in paths)
                and not self.review_state(pr).startswith("reviewed ok")):
            return "tools/lab needs an independent review"
        return None

    def run_docs_missing(self, pr: dict) -> str | None:
        """W2g: an `architect/run-*` or `lead/run-*` PR must lie inside its role's doc paths."""
        ref = pr["head_ref"]
        role = next((r for r in ("architect", "lead") if ref.startswith(f"{r}/run-")), None)
        paths = pr.get("changed_paths")
        if role is None or paths is None:
            return None
        allowed = (self.cfg.get("architect_doc_paths", []) if role == "architect"
                   else self.cfg.get("lead_doc_paths", architect_apply.LEAD_DOC_PATHS))
        if any(not any(block.glob_match(f, g) for g in allowed) for f in paths):
            return "run docs outside doc paths"
        return None

    def merge_check(self, pr: dict, cls: str = "architect") -> str | None:
        """0034 §3.2 (W2d, W2g, P7, P9, P10): the missing condition for merging a tracked PR, or None.
        P8 (the approved head is the merged head) is `approval()`, checked before this. Every class gets the
        path fence by its actual paths; `architect` always needs a role-marked approval, and a `lead` PR whose
        diff touches `tools/lab/**` is lab tooling and needs one too."""
        missing = self.answer_missing(pr)
        if missing:
            return missing
        lab = (cls == "lead" and not pr["head_ref"].startswith(("architect/run-", "lead/run-"))
               and any(block.glob_match(f, "tools/lab/**") for f in pr.get("changed_paths") or []))
        if cls == "architect" or lab:
            missing = self.approval_missing(pr)
            if missing:
                return missing
        return self.run_docs_missing(pr) or self.paths_missing(pr) if cls == "lead" else self.paths_missing(pr)

    def approval(self, pr: dict) -> tuple[bool, str | None]:
        """(valid, sha7 of the latest approval comment)."""
        cands = [c for c in self.comments(pr) if _APPROVAL.match(c["body"])]
        if not cands:
            return False, None
        sha7 = _APPROVAL.match(max(cands, key=lambda c: c["created_at"])["body"]).group(1)
        matches = pr["head_sha"].startswith(sha7) or bool(pr.get("approval_carry"))
        return matches and "architect-approved" in self.labels[pr["number"]], sha7

    def review_state(self, pr: dict) -> str:
        """Review state of a PR at its current head, from snapshot evidence (WR-4). Reviews match by full
        commit id, disposition comments by sha7; a plain trusted comment counts only when it is newer than
        the moment the head arrived."""
        head, ev = pr["head_sha"], pr.get("review_evidence") or {}
        since = ev.get("head_since") or pr.get("head_pushed_at") or ""
        activity, found = False, []  # found: (time, rank, id, "changes" | "ok")
        for r in ev.get("reviews", []):
            if not self.is_trusted(r.get("author")) or r.get("commit_id") != head:
                continue
            state, body = (r.get("state") or "").upper(), r.get("body") or ""
            if state in ("DISMISSED", "PENDING"):
                continue
            activity = True
            marker = architect_apply.review_marker(body, head)
            kind = "changes" if state == "CHANGES_REQUESTED" or marker == "changes" else marker
            if kind:
                found.append((r.get("submitted_at") or "", int(kind == "changes"), str(r.get("id", "")), kind))
        for c in ev.get("comments", []):
            if not self.is_trusted(c.get("author")):
                continue
            body = c.get("body") or ""
            marker = architect_apply.review_marker(body, head)
            kind = ("changes" if (marker == "changes"
                                  or (body.startswith("Changes requested:") and (c.get("created_at") or "") >= since))
                    else marker)
            if kind:
                activity = True
                found.append((c.get("created_at") or "", int(kind == "changes"), str(c.get("id", "")), kind))
            elif not _REVIEWED.match(body) and (c.get("created_at") or "") >= since:
                activity = True
        if found:
            kind = max(found, key=lambda f: (ts(f[0]) or datetime.min.replace(tzinfo=timezone.utc), f[1], f[2]))[3]
            if kind == "changes":
                return "changes requested"
            v = self.pr_verdict.get(pr["number"])
            return "reviewed ok, waits for the owner" if v == "success" else f"reviewed ok, verdict {v}"
        return "in review" if activity else "no review yet"

    def prs_rule(self, can_dispatch: bool) -> None:
        st = self.state
        upd = st.get("updating") or {}
        if upd:
            p = self.prs.get(upd.get("pr"))
            if (not p or (minutes(self.now, upd.get("at")) or 0) > 120
                    or (p["head_sha"] != upd.get("head") and self.pr_verdict.get(p["number"]) != "pending")):
                upd = {}
        st["updating"] = upd
        for key in ("main_update", "main_update_at", "main_red_seen"):  # W3e marks, kept for open PRs only
            if key in st:
                st[key] = {k: v for k, v in st[key].items() if k.isdigit() and int(k) in self.prs}
        merged = False
        failures = st.setdefault("merge_failures", {})
        for pr, cls, issue, b in self.tracked():
            n, head, labels = pr["number"], pr["head_sha"], self.labels[pr["number"]]
            if n in self.served:  # WH5: a dispatch request sent its fixer this pass
                continue
            v = self.pr_verdict[n]
            if issue and self.status(issue) not in ("status/review", "status/blocked"):
                self.swap(issue, "status/review")
            valid, sha7 = self.approval(pr) if cls == "architect" else (True, None)
            if cls == "architect" and "architect-approved" in labels and not valid:
                self.remove(n, "architect-approved")
            latest = self.head_comment(pr)
            if v == "failure" and issue is not None and self.main_moved(pr):
                # W3e (#1338): main moved since this red head's checks ran; update the branch once per main SHA,
                # whatever the fix rounds (no round spent, no model job).
                self.act("update_branch", pr=n, expected_head_sha=head)
                st.setdefault("main_update", {})[str(n)] = self.snap["main"]["sha"]
                st.setdefault("main_update_at", {})[str(n)] = {"head": head, "at": self.nowiso}  # #1369
                self.pr_next[n] = "branch update (main moved)"
                continue
            if latest and latest["body"].startswith("UNRELATED:"):
                seen = st.setdefault("unrelated_seen", {})
                if seen.get(str(n)) != latest["created_at"]:  # once per comment: the lead may remove the label
                    self.add(n, NL, "The fixer reports the failure as unrelated to this task.")
                    seen[str(n)] = latest["created_at"]
                self.pr_next[n] = "lead: unrelated failure"
                continue
            if "changes-requested" in labels or self.review_request_pending(pr):
                self.fixer(pr, issue, b, "review", latest, can_dispatch)
                continue
            if v == "failure":
                self.fixer(pr, issue, b, "red", latest, can_dispatch)
                continue
            if v != "success":
                self.pr_next[n] = "wait for the verdict"
                continue
            if pr.get("mergeable_state") == "dirty":
                self.fixer(pr, issue, b, "conflict", latest, can_dispatch)
                continue
            review = b.review if b else "none"
            if review != "none" and ND not in labels and "design-reviewed" not in labels:
                self.add(n, ND)
            if cls == "architect" and not valid:
                if (NA not in labels and self.lead_live() and not self.design_record_pr(pr)
                        and not self.architect_only_pr(pr)):
                    # 0034 §6.3, P14: the live Lead approves it; Tick never removes needs/architect.
                    if not any(lb.startswith("needs/") for lb in labels):
                        self.lead_prs.append(n)
                    self.pr_next[n] = "Lead approval"
                    continue
                if NA not in labels and "changes-requested" not in labels:
                    self.add(n, NA, f"Head changed after approval of {sha7}." if sha7 else None)
                self.pr_next[n] = "Architect approval"
                continue
            if review == "design-gate" and "design-reviewed" not in labels:
                self.pr_next[n] = "design review (gate)"
                continue
            if pr.get("draft") or labels & set(HOLD_LABELS):
                self.pr_next[n] = "held (draft or needs label)"
                continue
            missing = self.answer_missing(pr) or (self.merge_check(pr, cls) if merge_check_on(self.cfg) else None)
            if missing:
                if missing.startswith(ANSWER_MISSING):  # A261
                    self.add(n, NL, f"Tick: {missing}.")
                if missing.startswith("protected path"):
                    asked = st.setdefault("owner_merge_asked", {})
                    if asked.get(str(n)) != head:  # once per head: the owner may remove the label
                        self.add(n, NO, "Protected path: the owner merges.")
                        asked[str(n)] = head
                if missing == "a Lead approval on an Architect-only item":
                    self.add(n, NA, "A Lead approval does not count here: the Architect decides.")
                self.pr_next[n] = f"merge check: {missing}"
                continue
            if failures.get(str(n), 0) >= 3:
                self.add(n, NL, "Merge failed 3 times; merges paused until needs/lead is removed.")
                failures[str(n)] = 0
                self.pr_next[n] = "lead: merge failures"
                continue
            state = pr.get("mergeable_state")
            if state == "behind":
                if not st["updating"]:
                    self.act("update_branch", pr=n, expected_head_sha=head)
                    st["updating"] = {"pr": n, "at": self.nowiso, "head": head}
                    self.pr_next[n] = "branch update"
                else:
                    self.pr_next[n] = "waits for another branch update"
            elif state in MERGEABLE and not merged and self.flags_differ():
                self.pr_next[n] = "merge paused: merge_check and approval_role_marker differ"
            elif state in MERGEABLE and not merged:
                self.act("merge", pr=n, sha=head, title=f"{pr['title']} (#{n})")
                merged = True
                self.pr_next[n] = "merge"
            else:
                self.pr_next[n] = f"mergeable state {state}"

    def review_request_pending(self, pr: dict) -> bool:
        """0040 §1.7: a trusted `Changes requested:` comment with no `changes-requested` label still reaches the
        review fixer when it is newer than the head's push and than the PR's last fixer dispatch
        (`fix_dispatched_at`), and no later approval exists (A261 decides those: `Answers changes <id>:` answers it, else the Lead is asked)."""
        sent_t = ts((self.state.get("fix_dispatched_at") or {}).get(str(pr["number"])))
        pushed = pr.get("head_pushed_at") or ""
        a = self.approval_comment(pr)
        for c in self.comments(pr):
            if not c["body"].startswith("Changes requested:") or c["created_at"] < pushed:
                continue
            if sent_t is not None and (ts(c["created_at"]) or sent_t) <= sent_t:
                continue
            if a and c["created_at"] < a["created_at"]:
                continue  # a later approval is A261's: it answers the request, or the Lead is asked why not
            return True
        return False

    def main_moved(self, pr: dict) -> bool:
        """A red head whose branch is behind main (main has commits the head does not contain, whatever the
        timestamps; 0040 §1.7), and no update was made yet for this main SHA. Not while a fixer or a `Merge main:`
        update runs."""
        main, n = self.snap.get("main") or {}, pr["number"]
        if not main.get("sha") or not (pr.get("behind_by") or 0) > 0:
            return False
        if self.auto_update(n).get("main") == main["sha"] or n in self.run_target("fix"):
            return False
        mm = (self.state.get("merge_main") or {}).get(str(n))
        if mm and mm.get("head") == pr["head_sha"] and (minutes(self.now, mm.get("at")) or 0) <= self.cfg["claim_grace_minutes"]:
            return False
        return True

    def auto_update(self, n: int) -> dict:
        """W3e's automatic branch update of PR n as {main, head, at} (#1369). `main_update` keeps the main SHA (the
        string form, read as {main: sha}); `main_update_at` keeps the head it was asked for and when."""
        raw = (self.state.get("main_update") or {}).get(str(n))
        rec = dict(raw) if isinstance(raw, dict) else {"main": raw} if isinstance(raw, str) else {}
        at = (self.state.get("main_update_at") or {}).get(str(n))
        if isinstance(at, dict):
            rec.update({k: at[k] for k in ("head", "at") if k in at})
        return rec

    def auto_update_pending(self, pr: dict) -> bool:
        """#1369: an automatic update was asked for this very head within claim_grace_minutes: no fixer and no
        `Merge main:` update for the old head while GitHub makes the new one."""
        rec = self.auto_update(pr["number"])
        age_m = minutes(self.now, rec.get("at"))
        return rec.get("head") == pr["head_sha"] and age_m is not None and age_m <= self.cfg["claim_grace_minutes"]

    def owner_hold(self, pr: dict, issue: int | None) -> int | None:
        """#1369 (A241): the PR, else its task issue, when it carries needs/owner."""
        return next((m for m in (pr["number"], issue) if m is not None and NO in self.labels.get(m, ())), None)

    def red_on_main(self, pr: dict) -> list[tuple[str, dict]]:
        """(workflow, main run) for every failing check on the head, when each one's latest completed run on main
        also failed; [] when any failing check is not red on main (or nothing is known about main)."""
        main_runs = self.snap.get("main_runs") or {}
        failing = [name for name, r in _own_latest(pr.get("runs", [])).items()
                   if r.get("status") == "completed" and r.get("conclusion") in verdict.RED]
        out = [(name, main_runs.get(name) or {}) for name in failing]
        return out if out and all(r.get("conclusion") in verdict.RED for _, r in out) else []

    def flags_differ(self) -> bool:
        """D6: merge_check.enabled and approval_role_marker must be on or off together."""
        return merge_check_on(self.cfg) != approval_marker_on(self.cfg)

    def reset_after(self, issue: int, sent_at: str | None) -> bool:
        """True when a trusted `Released: reset` on the issue is strictly newer than the PR's last fixer dispatch."""
        sent_t = ts(sent_at)
        return sent_t is not None and any(
            c["body"].startswith("Released: reset") and (ts(c["created_at"]) or sent_t) > sent_t
            for c in self.comments(self.issues[issue]))

    def fixer(self, pr, issue, b, reason, latest, can_dispatch) -> None:
        n, head, st = pr["number"], pr["head_sha"], self.state
        ch = self.content_head(n)  # the no-push guard keys on the content head (0040 section 3 step 5)
        if issue is None:  # architect/* PRs have no task block to build a fixer from
            self.add(n, NL, f"Needs a fix ({reason}); no task issue to send a fixer to.")
            self.pr_next[n] = "lead"
            return
        if self.auto_update_pending(pr):
            self.pr_next[n] = "branch update (main moved)"
            return
        # INFRA comes first: it always follows a fixer dispatched on this same head (SR5: once per head).
        done = st.setdefault("rerun_done", [])
        if reason == "red" and latest and latest["body"].startswith("INFRA:") and head not in done:
            latest_runs = _own_latest(pr.get("runs", []))
            for run in latest_runs.values():
                if run.get("status") == "completed" and run.get("conclusion") in verdict.RED and run.get("id"):
                    self.act("rerun_failed", run_id=run["id"])
            done.append(head)
            st["rerun_done"] = done[-200:]
            self.pr_next[n] = "re-run (INFRA)"
            return
        if n in self.run_target("fix"):
            self.pr_next[n] = "fixer running"
            return
        sent = st.setdefault("fix_dispatched", {})
        sent_at = (st.get("fix_dispatched_at") or {}).get(str(n))
        # A trusted `Released: reset` on the task issue newer than the last fixer dispatch gives the PR a fresh
        # round 1 on its existing head with the current task body. fix_dispatched_at stays as the ordering mark
        # (the next dispatch moves it past the reset), so the reset applies once, even when dispatch must wait.
        if self.reset_after(issue, sent_at):
            for k in range(1, self.cfg["max_fix_rounds"] + 1):
                self.remove(n, f"fix-round/{k}")
            self.remove(n, NL)
            sent.pop(str(n), None)
        if reason == "red":
            mm = st.setdefault("merge_main", {})
            cur = mm.get(str(n))
            if cur and cur.get("head") == head and (minutes(self.now, cur.get("at")) or 0) <= self.cfg["claim_grace_minutes"]:
                self.pr_next[n] = "branch update (Merge main:)"
                return
            # A trusted `Merge main:` newer than the last fixer dispatch updates the branch with no model job
            # (#935). It spends one fix round, so it cannot loop; a failed update falls back to a fixer.
            sent_t0 = ts(sent_at)
            asked = any(c["body"].startswith("Merge main:") and (sent_t0 is None or (ts(c["created_at"]) or sent_t0) > sent_t0)
                        for c in self.comments(pr))
            used = sum(1 for k in range(1, self.cfg["max_fix_rounds"] + 1) if f"fix-round/{k}" in self.labels[n])
            if asked and used < self.cfg["max_fix_rounds"]:
                self.add(n, f"fix-round/{used + 1}")
                self.act("update_branch", pr=n, expected_head_sha=head)
                st.setdefault("fix_dispatched_at", {})[str(n)] = self.nowiso
                mm[str(n)] = {"head": head, "at": self.nowiso}
                self.pr_next[n] = f"branch update (Merge main:, round {used + 1})"
                return
            # W3e (#1338): every failing check is red on main too: the lead decides, no fixer. Once per head; a
            # lead who removes needs/lead lets the fixer go as before.
            shared = self.red_on_main(pr)
            seen = st.setdefault("main_red_seen", {})
            if shared and seen.get(str(n)) != head:
                named = "; ".join(f"`{w}` (main run {r.get('html_url') or r.get('id')})" for w, r in shared)
                note = f"Red on `main` too, so no fixer was sent: {named}."
                if not self.add(n, NL, note):
                    self.act("comment", number=n, body=note)
                seen[str(n)] = head
                self.pr_next[n] = "lead: red on main too"
                return
            if shared and NL in self.labels[n]:
                self.pr_next[n] = "lead: red on main too"
                return
        # A trusted `Changes requested:` newer than the last fixer dispatch is new information, even on the same
        # head (#899): it gets a review round. max_fix_rounds still caps the rounds below.
        sent_t = ts(sent_at)
        new_review = reason == "review" and any(
            c["body"].startswith("Changes requested:") and (sent_t is None or (ts(c["created_at"]) or sent_t) > sent_t)
            for c in self.comments(pr))
        if sent.get(str(n)) == ch and not new_review:
            # The fixer ran on this head and changed nothing: hand the PR to the lead.
            age = minutes(self.now, sent_at)
            if age is None or age > self.cfg["claim_grace_minutes"]:
                self.add(n, NL, f"Still {reason} after a fixer round that pushed nothing.")
            self.pr_next[n] = "fixer done, no new head"
            return
        rounds = sum(1 for k in range(1, self.cfg["max_fix_rounds"] + 1) if f"fix-round/{k}" in self.labels[n])
        if rounds >= self.cfg["max_fix_rounds"]:
            held = self.owner_hold(pr, issue)
            if held is not None:  # only the owner can move it: no label, no comment (#1369)
                self.pr_next[n] = f"owner: {self.owner_reason(held)}"
                return
            if self.add(n, NL, f"Fix rounds used up ({reason})."):
                self.swap(issue, "status/blocked")
            self.pr_next[n] = "lead: fix rounds used up"
            return
        if not can_dispatch or self.free_slots() <= 0:
            self.pr_next[n] = f"fixer ({reason}) waits for a slot"
            return
        tier = b.effort if rounds == 0 else tier_up(b.effort, self.cfg)
        undo = {"what": f"fixer round {rounds + 1} on PR #{n}", "post": [],
                "state": [self.was("fix_dispatched", str(n)), self.was("fix_dispatched_at", str(n))]}
        i = len(self.actions)
        if self.add(n, f"fix-round/{rounds + 1}"):
            undo["post"].append({"when": i, "action": {"op": "remove_label", "number": n,
                                                       "label": f"fix-round/{rounds + 1}"}})
        if reason == "review":
            i = len(self.actions)
            self.remove(n, "changes-requested")
            if len(self.actions) > i:
                undo["post"].append({"when": i, "action": {"op": "add_labels", "number": n,
                                                           "labels": ["changes-requested"]}})
        self.dispatch(BUILD_WF, {"issue": issue, "mode": "fix", "tier": tier, "attempt": rounds + 1,
                                 "pr": n, "reason": reason}, needs_prev=True, undo=undo)
        sent[str(n)] = ch
        st.setdefault("fix_dispatched_at", {})[str(n)] = self.nowiso
        self.pr_next[n] = f"fixer round {rounds + 1} ({reason}, {tier})"

    # --- rule 6 ---
    def claims(self, n: int) -> tuple[dict | None, int]:
        """(latest Claimed: comment parsed, Claude attempts since the last `Released: reset`).

        A Claude claim that publish.py released with `Released: Claude limit (...)` is not a failed
        attempt: the task goes again after the reset at the same attempt and tier. Only `max_attempts`
        such releases are free per reset, so a run misread as a limit cannot repeat without end."""
        cs = sorted(self.comments(self.issues[n]), key=lambda c: c["created_at"])
        # A claim whose dispatch failed was canceled by a trusted `Released: dispatch failed; canceled claim <time>`:
        # neither the claim nor its release counts, so the retry keeps the attempt and the branch.
        canceled = {m.group(1) for c in cs if (m := _CANCEL.match(c["body"]))}
        cs = [c for c in cs if not _CANCEL.match(c["body"])
              and not (c["body"].startswith("Claimed:") and (m := _CLAIM_TIME.match(c["body"]))
                       and m.group(1) in canceled)]
        reset = max((i for i, c in enumerate(cs) if c["body"].startswith("Released: reset")), default=-1)
        attempts, open_claude, free = 0, False, self.cfg["max_attempts"]
        for c in cs[reset + 1:]:
            if c["body"].startswith("Claimed: builder/claude"):
                attempts, open_claude = attempts + 1, True
            elif c["body"].startswith("Claimed:"):
                open_claude = False
            elif c["body"].startswith("Released:"):
                if open_claude and free > 0 and c["body"].startswith("Released: Claude limit"):
                    attempts, free = attempts - 1, free - 1
                open_claude = False
        latest = None
        for c in cs:
            if c["body"].startswith("Claimed:"):
                m = _CLAIM.match(c["body"])
                latest = {"ok": bool(m), "created_at": c["created_at"],
                          **({"engine": m.group(1).lower(), "expires": m.group(3).strip(),
                              "branch": m.group(4)} if m else {})}
        return latest, attempts

    def in_progress(self) -> None:
        pr_issues = {p.get("task_issue") for p in self.prs.values() if self.is_trusted(p.get("author"))}
        building = self.run_target("build")
        for n in sorted(self.issues):
            if self.status(n) != "status/in-progress" or not self.issue_trusted(n) or not self.task(n):
                continue
            if n in self.served:  # WH5: a dispatch request claimed it this pass
                continue
            claim, attempts = self.claims(n)
            if claim is None:
                if (minutes(self.now, self.issues[n].get("updated_at")) or 0) > self.cfg["claim_grace_minutes"]:
                    self.add(n, NL, "In progress without a `Claimed:` comment.")
                continue
            if not claim["ok"] or (claim["engine"] == "codex" and ts(claim["expires"]) is None):
                self.add(n, NL, "Unreadable `Claimed:` comment.")
                continue
            if claim["engine"] == "codex":
                if self.now >= ts(claim["expires"]):
                    self.act("comment", number=n, body="Released: Codex claim expired.")
                    self.swap(n, "status/ready")
                continue
            if n in building or n in pr_issues:
                continue
            if (minutes(self.now, claim["created_at"]) or 0) <= self.cfg["claim_grace_minutes"]:
                continue
            if attempts < self.cfg["max_attempts"]:
                self.act("comment", number=n, body=f"Released: attempt {attempts} produced no PR.")
                self.swap(n, "status/ready")
            else:
                self.swap(n, "status/blocked")
                self.add(n, NL, f"Blocked: {attempts} attempts produced no PR.")

    # --- rule 7 ---
    def budget_hold(self) -> bool:
        """A cap of 0 (or absent) is off: only a positive cap can put the board on hold."""
        week, day = self.state.get("week") or {}, self.state.get("day") or {}
        cap, jobs = self.cfg.get("weekly_token_cap") or 0, self.cfg.get("max_jobs_per_day") or 0
        return ((cap > 0 and week.get("tokens", 0) >= cap)
                or (jobs > 0 and day.get("jobs", 0) >= jobs))

    @staticmethod
    def path_busy(b, busy: list) -> bool:
        """SR16: the task's paths overlap a task in flight or one started before it."""
        return any(block.paths_overlap(b.paths, p) for p in busy)

    def count_dispatchable(self) -> int:
        """WR-15: tasks in progress plus ready tasks Tick would start now if slots were free: same order,
        same SR16 test as `builds`; not workflow paths, not `runner: local` while Codex is offline."""
        online = codex_online(self.snap.get("codex_line", ""), self.now, self.cfg)
        busy = [self.task(n).paths for n in self.issues
                if self.status(n) == "status/in-progress" and self.task(n)]
        busy += [b.paths for _, _, _, b in self.tracked() if b]
        count = sum(1 for n in self.issues if self.status(n) == "status/in-progress")
        # WR-15b: ready local tasks fill only the Codex slots not already busy with local tasks.
        local_room = codex_slots(self.snap.get("codex_line", "")) - sum(
            1 for n in self.issues if self.status(n) == "status/in-progress" and self.task(n)
            and self.task(n).runner == "local")
        interrupted = set((self.state.get("cooldown") or {}).get("interrupted", []))
        cands = [n for n in self.issues if self.status(n) == "status/ready" and self.issue_trusted(n)
                 and self.task(n) and self.issues[n].get("comments_loaded")]
        cands.sort(key=lambda n: (n not in interrupted, self.task(n).order, n))
        for n in cands:
            b = self.task(n)
            if (b.runner == "local" and not online) or block.touches(b.paths, self.cfg["never_dispatch_paths"]):
                continue
            if self.path_busy(b, busy):
                continue
            if b.runner == "local":
                if local_room <= 0:
                    continue
                local_room -= 1
            busy.append(b.paths)
            count += 1
        return count

    def builds(self, hold: bool, can_dispatch: bool) -> None:
        if hold:
            self.add(self.board, "agents/budget-hold")
            self.add(self.board, NO)
        else:
            self.remove(self.board, "agents/budget-hold")
        busy = [self.task(n).paths for n in self.issues
                if self.status(n) == "status/in-progress" and self.task(n)]
        busy += [b.paths for _, _, _, b in self.tracked() if b]
        interrupted = set((self.state.get("cooldown") or {}).get("interrupted", []))
        # Only issues whose comments were read (ready or in progress in the snapshot): the attempt
        # count and the earlier branch come from them. A task released from the queue goes next tick.
        cands = [n for n in self.issues if self.status(n) == "status/ready" and self.issue_trusted(n)
                 and self.task(n) and self.issues[n].get("comments_loaded")]
        cands.sort(key=lambda n: (n not in interrupted, self.task(n).order, n))
        for n in cands:
            b = self.task(n)
            if b.runner == "local":
                self.ready_note[n] = "runner local (Codex)"
                continue
            if block.touches(b.paths, self.cfg["never_dispatch_paths"]):
                self.add(n, NA, "Workflow files: Architect writes these.")
                self.ready_note[n] = "workflow files: Architect"
                continue
            if hold or not can_dispatch:
                self.ready_note[n] = "budget hold" if hold else "not dispatching"
                continue
            if self.path_busy(b, busy):
                self.ready_note[n] = "paths overlap a task in flight"
                continue
            if self.free_slots() <= 0:
                self.ready_note[n] = "no free slot"
                continue
            claim, attempts = self.claims(n)
            k = attempts + 1
            if k > self.cfg["max_attempts"]:
                self.swap(n, "status/blocked")
                self.add(n, NL, f"Blocked: {attempts} attempts used.")
                continue
            tier = self.start_build(n, b, claim, k, interrupted)
            busy.append(b.paths)
            self.ready_note[n] = f"dispatched ({tier}, attempt {k})"

    def start_build(self, n: int, b, claim, k: int, interrupted: set, back: str = "status/ready",
                    undo_state=()) -> str:
        """Claim task `n` and dispatch its builder, attempt `k` (rule 7, and a dispatch request). -> the tier."""
        tier = b.effort if k == 1 else tier_up(b.effort, self.cfg)
        branch = (claim or {}).get("branch") or f"task/{n}-{slug(self.issues[n]['title'])}"
        expires = iso(self.now + timedelta(minutes=self.cfg["claim_minutes"]))
        claim_at = len(self.actions)
        self.act("comment", number=n, body=f"Claimed: builder/claude; {self.nowiso}; expires {expires}; "
                                           f"branch: {branch}; attempt: {k}")
        self.swap(n, "status/in-progress", needs_prev=True)
        # A failed dispatch cancels exactly this claim (when it was posted) and puts the task back to `back`.
        undo = {"what": f"build #{n} attempt {k}", "state": list(undo_state), "post": [
            {"when": claim_at, "action": {"op": "comment", "number": n,
                                          "body": f"Released: dispatch failed; canceled claim {self.nowiso}"}},
            {"when": claim_at, "action": {"op": "swap_status", "number": n, "to": back,
                                          "needs_prev": True}}]}
        if n in interrupted:
            lst = self.state["cooldown"]["interrupted"]
            undo["state"].append({"path": ["cooldown", "interrupted"], "insert": n, "index": lst.index(n)})
        self.dispatch(BUILD_WF, {"issue": n, "mode": "build", "tier": tier, "attempt": k, "pr": ""},
                      needs_prev=True, undo=undo)
        if n in interrupted:
            self.state["cooldown"]["interrupted"].remove(n)
        return tier

    # --- rule 6b: the Architect's dispatch requests (0037 §7, WH5) ---
    def serve_requests(self, paused: bool, hold: bool) -> None:
        """Before Tick's own rules: serve each `dispatch_requests` entry, oldest first. A request skips wake
        predicates, gaps, seen keys and queue order; it keeps claims and one job per target, SR16, owner items,
        protected paths, the budget hold and the owner's pause. A served or refused request leaves the state (a
        refused one with a comment on its target). The Claude-limit cooldown is a limit, not a wake rule: while
        it holds every request waits, untouched, as does an `architect` request until its time."""
        over = self.state.get("dispatch_over_cap")
        if isinstance(over, dict):  # the extra fixer round's head per PR: open PRs only
            over = {k: v for k, v in over.items() if k.isdigit() and int(k) in self.prs}
            if over:
                self.state["dispatch_over_cap"] = over
            else:
                self.state.pop("dispatch_over_cap")
        for role in REVIEW_REQUEST_ROLES:  # a requested target that closed, or whose run ended, is forgotten
            rec = self.state.get(role)
            if isinstance(rec, dict) and isinstance(rec.get("requested"), list):
                over = not self.runs(role) and age(self.now, rec.get("dispatched_at"), 1e9) >= (
                    0 if not rec.get("dispatched_at") else self.cfg["architect_lock_minutes"])  # apply nulls it
                left = [] if over else [n for n in rec["requested"] if n in self.issues or n in self.prs]
                if left:
                    rec["requested"] = left
                else:
                    rec.pop("requested")
        pending = self.state.pop("dispatch_requests", None)
        keep, limit = [], self.claude_limit()
        for r in pending if isinstance(pending, list) else []:
            if not request_ok(r):
                self.act("note", text="dispatch request malformed: dropped")
                continue
            if limit and not paused:
                keep.append(r)
                self.limit_waiting += 1
                continue
            why = "the board is paused (`agents/paused`)" if paused else self.serve_request(r, hold)
            if why is _WAIT:
                keep.append(r)
                continue
            what = f"dispatch request {r['id'][:40]} ({r['role']} #{r['number']})"
            if why is None:
                self.act("note", text=f"{what}: served")
                continue
            self.act("note", text=f"{what}: dropped")
            self.act("comment", number=r["number"],
                     body=f"Dispatch request dropped ({r['role']}, requested {et_label(r['at'])}): {why}.")
        if keep:
            self.state["dispatch_requests"] = keep

    def claude_limit(self) -> bool:
        """The Claude-limit cooldown holds on this pass: set, and its reset time (when known) not yet reached.
        An elapsed one is cleared later in the pass by cooldown(); a probe that worked cleared it already."""
        cd = self.state.get("cooldown") or {}
        until = ts(cd.get("until"))
        return bool(cd.get("since")) and not (until and self.now >= until)

    def request_back(self, r: dict) -> dict:
        """The undo entry that puts a request back, one try more, when its dispatch fails."""
        tries = r.get("tries") if isinstance(r.get("tries"), int) else 0
        return {"path": ["dispatch_requests"], "insert": {**r, "tries": tries + 1}, "index": 0}

    def serve_request(self, r: dict, hold: bool):
        """None when served, `_WAIT` to keep it, else why it cannot start."""
        role, n = r["role"], r["number"]
        tries = r.get("tries") if isinstance(r.get("tries"), int) else 0
        if tries >= REQUEST_TRIES:
            return f"its dispatch failed {tries} times"
        if role == "workflow" and not workflow_reviewer_on(self.cfg):
            return "Workflow Reviewer not enabled"
        if n not in self.issues and n not in self.prs:
            return f"#{n} is not open"
        owner = {NO, "owner-decides"} & self.labels[n]
        if owner:
            return f"#{n} waits for the owner (`{min(owner)}`)"
        if hold:
            return "budget hold: the weekly token cap (or the daily job cap) is reached"
        return getattr(self, f"serve_{role}")(r)

    def serve_builder(self, r: dict):
        n = r["number"]
        b = self.task(n) if n in self.issues and self.issue_trusted(n) else None
        if b is None:
            return f"#{n} is not a task issue with a valid task block by a trusted author"
        if block.touches(b.paths, self.cfg["never_dispatch_paths"]):
            return "protected paths (`never_dispatch_paths`) are never dispatched"
        if b.runner != "any":
            return f"`runner: {b.runner}` is not a hosted builder task"
        if n in self.run_target("build"):
            return "a build job is running for it"
        status = self.status(n)
        if status == "status/in-progress":
            return "claimed (`status/in-progress`)"
        open_pr = next((p["number"] for p, _, i, _ in self.tracked() if i == n), None)
        if open_pr:
            return f"PR #{open_pr} is open for it: a fixer request fits"
        if status == "status/queued":
            if b.release == "owner":
                return "`release: owner`: the owner releases it"
            waiting = [d for d in b.depends if self.dep_state(d) != ("closed", "completed")]
            unnamed = [d for d in waiting if not re.search(rf"#{d}(?!\d)", r["reason"])]
            if unnamed:
                return ("`status/queued` with depends not done (" + ", ".join(f"#{d}" for d in unnamed)
                        + "): the reason must name each one and why it does not bind")
        elif status != "status/ready":
            return f"`{status or 'no status'}`: only a ready or queued task starts"
        busy = [self.task(m).paths for m in self.issues if self.status(m) == "status/in-progress" and self.task(m)]
        busy += [x.paths for _, _, _, x in self.tracked() if x]
        if self.path_busy(b, busy):
            return "its paths overlap a task in flight (SR16)"
        if self.free_slots() <= 0:
            return "no free builder slot"
        if not self.issues[n].get("comments_loaded"):
            return "its comments were not read"
        claim, attempts = self.claims(n)
        if attempts >= self.cfg["max_attempts"]:
            return f"{attempts} attempts used: `reset_attempts` first"
        interrupted = set((self.state.get("cooldown") or {}).get("interrupted", []))
        self.start_build(n, b, claim, attempts + 1, interrupted, back=status, undo_state=[self.request_back(r)])
        self.served.add(n)
        return None

    def serve_fixer(self, r: dict):
        n = r["number"]
        pr = self.prs.get(n)
        ok, _, issue, b = self.pr_task(pr) if pr else (False, None, None, None)
        if not ok or issue is None or b is None:
            return f"#{n} is not an open task PR that Tick tracks"
        owner = {NO, "owner-decides"} & self.labels[issue]
        if owner:
            return f"its task #{issue} waits for the owner (`{min(owner)}`)"
        never = self.cfg["never_dispatch_paths"]
        if block.touches(b.paths, never) or any(block.glob_match(f, g) for f in pr.get("changed_paths") or []
                                                 for g in never):
            return "protected paths (`never_dispatch_paths`) are never dispatched"
        if n in self.run_target("fix") or issue in self.run_target("build"):
            return "a fixer or build job is running for it"
        if n in self.served:
            return "a fixer was already started for it on this pass"
        labels, head, v = self.labels[n], pr["head_sha"], self.pr_verdict.get(n)
        reason = ("review" if "changes-requested" in labels else "red" if v == "failure"
                  else "conflict" if pr.get("mergeable_state") == "dirty" else None)
        if reason is None:
            return f"nothing to fix (verdict {v}, no `changes-requested`, no conflict)"
        if self.free_slots() <= 0:
            return "no free builder slot"
        cap, st = self.cfg["max_fix_rounds"], self.state
        rounds = sum(1 for k in range(1, cap + 1) if f"fix-round/{k}" in labels)
        if rounds >= cap and (st.get("dispatch_over_cap") or {}).get(str(n)) == head:
            return f"fix rounds used up ({cap}) and the one extra round was already used on head {head[:7]}"
        sent_m = minutes(self.now, (st.get("fix_dispatched_at") or {}).get(str(n)))
        if (st.get("fix_dispatched") or {}).get(str(n)) == self.content_head(n) and sent_m is not None \
                and sent_m <= self.cfg["claim_grace_minutes"]:  # sent, not yet seen in flight
            return f"a fixer was sent on head {head[:7]} {int(sent_m)} min ago (within `claim_grace_minutes`)"
        k = min(rounds, cap) + 1  # past the cap: one extra round, once per head
        tier = b.effort if k == 1 else tier_up(b.effort, self.cfg)
        undo = {"what": f"fixer round {k} on PR #{n}", "post": [],
                "state": [self.was("fix_dispatched", str(n)), self.was("fix_dispatched_at", str(n)),
                          self.was("dispatch_over_cap", str(n)), self.request_back(r)]}
        i = len(self.actions)
        if self.add(n, f"fix-round/{k}"):
            undo["post"].append({"when": i, "action": {"op": "remove_label", "number": n, "label": f"fix-round/{k}"}})
        if reason == "review":
            i = len(self.actions)
            self.remove(n, "changes-requested")
            if len(self.actions) > i:
                undo["post"].append({"when": i, "action": {"op": "add_labels", "number": n,
                                                           "labels": ["changes-requested"]}})
        self.dispatch(BUILD_WF, {"issue": issue, "mode": "fix", "tier": tier, "attempt": k, "pr": n,
                                 "reason": reason}, needs_prev=True, undo=undo)
        st.setdefault("fix_dispatched", {})[str(n)] = self.content_head(n)
        st.setdefault("fix_dispatched_at", {})[str(n)] = self.nowiso
        if k > cap:
            st.setdefault("dispatch_over_cap", {})[str(n)] = head
        self.served.add(n)
        self.pr_next[n] = f"fixer round {k} ({reason}, {tier}; dispatch request)"
        return None

    def serve_lead(self, r: dict):
        if not lead_on(self.cfg):
            return "the hosted Lead is not enabled (`lead.enabled`)"
        if not self.lead_live():
            return "the hosted Lead is in fallback (`lead.failed_launches` reached `max_failed_launches`)"
        lead = self.state.setdefault("lead", {})
        sent, last = ts(lead.get("dispatched_at")), ts(lead.get("last_run_at"))
        if self.runs("lead") or (sent and not (last and last >= sent)
                                 and (self.now - sent).total_seconds() / 60 < self.cfg["lead"]["lock_minutes"]):
            return "a Lead run is queued or running"
        choice = self.lead_pack_choice(self.lead_items(), [])
        self.dispatch(ARCH_WF, {"role": "lead", "reason": "dispatch", "model": choice[0]},
                      undo={"what": "Lead run (dispatch request)", "post": [],
                            "state": [self.was("lead", "dispatched_at"), self.was("lead", "last_dispatch"),
                                      self.request_back(r)]},
                      why={"model_reason": choice[1], "wake": "dispatch"})
        self.lead_record(choice, "dispatch", [])
        lead["dispatched_at"] = self.nowiso
        return None

    def serve_reviewer(self, r: dict):
        return self.serve_role_run(r, "reviewer", "design reviewer")

    def serve_review(self, r: dict):
        if not self.cfg.get("review_enabled"):
            return "the review role is not enabled (`review_enabled`)"
        return self.serve_role_run(r, "review", "review")

    def serve_workflow(self, r: dict):
        return self.serve_role_run(r, "workflow", "Workflow Reviewer")  # WH4: workflow_wake marks what it covered

    def day_cap(self, role: str) -> str | None:
        """A246: a dispatch request keeps the role's daily run cap. The refusal, or None."""
        key = f"{role}_max_runs_per_day"
        cap = self.cfg.get(key)
        if role == "workflow":  # WH4: the Workflow Reviewer's cap lives in its own block
            key, cap = "workflow_reviewer.max_per_day", workflow_settings(self.cfg)["max_per_day"]
        if isinstance(cap, int) and self.state["day"].get(f"{role}_runs", 0) >= cap:
            return f"the daily cap (`{key}`, {cap}) is reached"
        return None

    def serve_role_run(self, r: dict, role: str, name: str):
        """One run of an Architect-workflow role that keeps `<role>.dispatched_at` as its lock."""
        rec = self.state.setdefault(role, {})
        if self.runs(role) or age(self.now, rec.get("dispatched_at"), 1e9) < self.cfg["architect_lock_minutes"]:
            return f"a {name} run is queued or running"
        capped = self.day_cap(role)
        if capped:
            return capped
        day = self.state["day"]
        undo = {"what": f"{name} run (dispatch request)", "post": [],
                "state": [self.was(role, "dispatched_at"), self.was("day", f"{role}_runs"), self.request_back(r)]}
        if role in REVIEW_REQUEST_ROLES:  # the pack reviews the named item; apply clears the entry (#1409)
            undo["state"].append(self.was(role, "requested"))
        self.dispatch(ARCH_WF, {"role": role, "reason": "dispatch"}, undo=undo)
        rec["dispatched_at"] = self.nowiso
        if role in REVIEW_REQUEST_ROLES:
            rec["requested"] = sorted(set(rec.get("requested") or []) | {r["number"]})
        day[f"{role}_runs"] = day.get(f"{role}_runs", 0) + 1
        return None

    def serve_architect(self, r: dict):
        """One follow-up Architect run, at least FOLLOW_UP_MINUTES after the request; it waits for a running one."""
        cfg, st = self.cfg, self.state
        if (minutes(self.now, r["at"]) or 0) < FOLLOW_UP_MINUTES:
            return _WAIT
        arch = st.setdefault("architect", {})
        locked = ("architect-ready" in self.labels[self.board]
                  and age(self.now, arch.get("dispatched_at"), 1e9) < cfg["architect_lock_minutes"])
        if self.runs("architect") or locked:
            return _WAIT
        capped = self.day_cap("architect")
        if capped:
            return capped
        undo = {"what": "Architect follow-up run (dispatch request)", "post": [],
                "state": [self.was("architect", "dispatched_at"), self.was("day", "architect_runs"),
                          self.request_back(r)]}
        if surfaces_on(cfg):
            undo["state"].append(self.was("architect", "last_dispatch_at"))
        i = len(self.actions)
        if self.add(self.board, "architect-ready"):
            undo["post"].append({"when": i, "action": {"op": "remove_label", "number": self.board,
                                                       "label": "architect-ready"}})
        self.dispatch(ARCH_WF, {"role": "architect", "reason": "follow-up"}, needs_prev=True, undo=undo)
        arch["dispatched_at"] = self.nowiso
        if surfaces_on(cfg):
            arch["last_dispatch_at"] = self.nowiso
        st["day"]["architect_runs"] = st["day"].get("architect_runs", 0) + 1
        return None

    # --- rule 8 ---
    def fold_surfaces(self) -> None:
        """Fold the new inbox and assessment comments into the board state; rewrite each issue's entries
        section when it changed. A failed scan keeps the previous state."""
        if not surfaces_on(self.cfg):
            return
        store = self.state.setdefault("surfaces", {})
        read = self.snap.get("surfaces") or {}
        for key, _, prefix in SURFACES:
            got = read.get(key) or {"scan": "failed: not read"}
            st = load_surface(store.get(key))
            self.scan[key] = got.get("scan") or "failed: not read"
            if self.scan[key] == "ok":
                st = entries.fold(st, got.get("comments") or [], prefix, self.is_trusted)
                store[key] = json.loads(json.dumps(st))
            self.surface[key] = st
            body = got.get("body")
            if self.scan[key] == "ok" and isinstance(body, str) and got.get("number"):
                new = splice_entries(body, entries.render(st, prefix))
                if new != body:
                    self.act("issue_body", number=got["number"], body=new)

    def entry_items(self, role: str) -> list[dict]:
        """Open entries for a role, as wake items. An entry counts as seen once an Architect run was
        dispatched after it was posted (the run's pack had it), or when a run recorded its key.
        `last_dispatch_at` is Tick's own mark; `last_run_at` is written at run end, too late."""
        last = ts((self.state.get("architect") or {}).get("last_dispatch_at"))
        out = []
        for key, _, prefix in SURFACES:
            for e in entries.role_entries(self.surface.get(key) or entries.new_state(), role):
                made = e.get("created_at") or self.nowiso
                out.append({"number": None, "key": f"{prefix}-{e['id']}", "labels": [], "since": made,
                            "title": e.get("text") or "", "entry": True, "surface": key,
                            "seen_run": bool(last and ts(made) and last > ts(made))})
        return out

    def items(self, label: str) -> list[dict]:
        out = []
        for n, item in list(self.issues.items()) + list(self.prs.items()):
            if label in self.labels[n]:
                out.append({"number": n, "head_sha": self.content_head(n) if n in self.prs else item.get("head_sha"),
                            "body": item.get("body"),
                            "labels": sorted(self.labels[n]), "title": item.get("title", ""),
                            "since": (item.get("label_since") or {}).get(label) or self.nowiso})
        return out

    def oldest(self, items: list[dict]) -> float:
        return max((minutes(self.now, i["since"]) or 0 for i in items), default=0)

    def lead_counts(self, L: list[dict], online: bool) -> bool:
        st, wait = self.state, self.cfg["lead_wait_minutes"]
        if not L:
            self.remove(self.board, "lead-ready")
            st["lead_ready_since"] = None
            return False
        if not online:
            self.remove(self.board, "lead-ready")
            return self.oldest(L) >= wait
        since = st.get("lead_ready_since")
        if since is None:
            self.add(self.board, "lead-ready")
            st["lead_ready_since"] = self.nowiso
            return False
        if (minutes(self.now, since) or 0) < wait:
            return False
        if "lead-ready" in self.labels[self.board]:
            self.remove(self.board, "lead-ready")
            return True
        live = any(c["body"].startswith("Lead claim:")
                   and (t := ts((re.search(r"expires\s+(\S+)", c["body"]) or [None, None])[1])) and t > self.now
                   for c in self.comments({"comments": self.snap.get("board_comments", [])}))
        return not live

    def gap_ok(self, rec: dict, gap: float) -> bool:
        times = [t for t in (ts(rec.get("last_run_at")), ts(rec.get("dispatched_at"))) if t]
        return not times or (self.now - max(times)).total_seconds() / 60 >= gap

    def sighted(self, e, hours: float) -> bool:
        """True while an Architect sighting still holds the key back: any sighting after the second, or the
        first one until `architect_reseen_hours` pass."""
        if not isinstance(e, dict):
            return False
        return bool(e.get("second")) or age(self.now, e.get("first"), 1e9) < hours * 60

    def migrate_legacy_seen(self) -> None:
        """A legacy `architect.seen` list of keys becomes `architect_hist`, seen now, once. Runs before
        `fold_ledger` can overwrite the list or create the history, so the order of the two does not matter."""
        st = self.state
        if "architect_hist" not in st:
            st["architect_hist"] = {k: {"first": self.nowiso, "last": self.nowiso, "run": None}
                                    for k in (st.get("architect") or {}).get("seen") or [] if isinstance(k, str)}

    def reseen(self, A: list[dict], L: list[dict], extra_keys=()) -> None:
        """Keep the sighting history of the items still waiting, and escalate once to the owner an item
        the Architect saw twice that is still waiting a full `architect_reseen_hours` after the second.
        `extra_keys` (open surface entries) keep their history but are never escalated."""
        st, hours = self.state, self.cfg["architect_reseen_hours"]
        self.migrate_legacy_seen()
        items = sorted(A + L, key=lambda i: i["number"])
        keep = {item_key(i) for i in items} | set(extra_keys)
        hist = {k: v for k, v in st["architect_hist"].items() if k in keep}
        st["architect_hist"] = hist
        done = set()
        for i in items:
            n, e = i["number"], hist.get(item_key(i)) or {}
            if n in done or NO in i["labels"] or not e.get("second") or age(self.now, e["second"], 0) < hours * 60:
                continue
            done.add(n)
            label = NA if NA in i["labels"] else NL
            self.add(n, NO, f"Seen twice by the Architect and still waiting: {label} on #{n}.")

    # --- hosted Lead (0034 §6.4, W2b; only with lead.enabled) ---
    def design_record_pr(self, pr: dict) -> bool:
        """The PR touches the design record, or its changed paths are unknown (the safe side)."""
        paths = pr.get("changed_paths")
        if paths is None:
            return True
        design = self.cfg.get("design_record_paths", snapmod.DESIGN_RECORD)
        return any(block.glob_match(f, g) for f in paths for g in design)

    def lead_items(self) -> list[dict]:
        """Open needs/lead items without needs/architect (architect_pack.select_items(..., "lead")), and
        green merge: architect PRs with no approval and no needs/* label, keyed with their head (W2c)."""
        out = [i for i in self.items(NL) if NA not in i["labels"]]
        for n in self.lead_prs:
            if not any(lb.startswith("needs/") for lb in self.labels[n]):
                p = self.prs[n]
                out.append({"number": n, "head_sha": self.content_head(n), "body": p.get("body"),
                            "labels": sorted(self.labels[n]), "title": p.get("title", ""), "since": self.nowiso})
        if self.lead_live():  # open role:lead entries are the Lead's while it is live (P13); a failed scan adds none
            out += [i for i in self.entry_items("lead") if self.scan.get(i["surface"]) == "ok"]
        return out

    def lead_live(self) -> bool:
        """Enabled and under the failed-launch limit. Otherwise lead items stay the Architect's (P16)."""
        if not lead_on(self.cfg):
            return False
        fails = (self.state.get("lead") or {}).get("failed_launches", 0)
        return fails < self.cfg["lead"]["max_failed_launches"]

    def lead_seen_run(self) -> None:
        """A lead run in flight: record it once per dispatch (releases the lock) and reset failed launches."""
        if not lead_on(self.cfg) or not self.runs("lead"):
            return
        lead = self.state.setdefault("lead", {})
        last, sent = ts(lead.get("last_run_at")), ts(lead.get("dispatched_at"))
        if not last or (sent and last < sent):
            lead["last_run_at"] = self.nowiso
        if lead.get("failed_launches"):
            lead["failed_launches"] = 0

    def lead_escalation(self, item: dict, since) -> bool:
        """A trusted `escalate: opus` comment on the item newer than `since` (the last lead dispatch)."""
        src = self.issues.get(item["number"]) or self.prs.get(item["number"]) or {}
        comments = [{"user": {"login": c.get("author")}, "created_at": c.get("created_at"), "body": c.get("body")}
                    for c in src.get("comments") or [] if isinstance(c, dict)]
        return model_select.escalation_requested(comments, since, self.is_trusted)

    def pending_since(self, pr: dict) -> str | None:
        """When the pending verdict began, dated as the Lead pack does (architect_pack.gather_recovery): the
        `lab/verdict` status `updated_at`, else `created_at`. None when the status is not pending or has no
        timestamp: that is not stale (explicit fallback)."""
        cur = pr.get("verdict") or {}
        since = cur.get("since") if cur.get("state") == "pending" else None
        ch = self.content_head(pr["number"])
        seen = (self.state.get("pending_seen") or {}).get(ch) if ch != pr["head_sha"] else None
        if since is not None and seen and ts(seen) and ts(since) and ts(seen) < ts(since):
            return seen  # a carried merge of main keeps the era's stamp, so the stale key stays the same
        return since

    def lead_item_state(self, n: int) -> tuple[str, str] | None:
        """(class, stamp) of a recovery item, or None. `failed`: the task's latest trusted comment is a failed
        dispatch (stamp: that comment's time). `stale`: an in-progress claim expired past the grace (stamp: the
        claim's expiry) or a PR whose lab/verdict has been pending past `verdict_stuck_minutes` (stamp: the
        status time). Mirrors architect_pack.recovery_items."""
        pr = self.prs.get(n)
        if pr and self.pr_verdict.get(n) == "pending":
            since = self.pending_since(pr)
            if since is not None and (minutes(self.now, since) or 0) > self.cfg["verdict_stuck_minutes"]:
                return "stale", since
        issue = self.issues.get(n)
        names = self.labels.get(n, ())
        if not issue or not ({"status/in-progress", "status/ready"} & set(names)):
            return None
        cs = sorted(self.comments(issue), key=lambda c: c["created_at"])
        if cs and cs[-1]["body"].startswith("Released: dispatch failed"):
            return "failed", cs[-1]["created_at"]
        if "status/in-progress" in names:
            claims = [c for c in cs if c["body"].startswith("Claimed:")]
            m = _CLAIM.match(claims[-1]["body"]) if claims else None
            expires = ts(m.group(3).strip()) if m else None
            if expires and (self.now - expires).total_seconds() / 60 > self.cfg.get("claim_grace_minutes", 10):
                return "stale", m.group(3).strip()
        return None

    def lead_item_class(self, n: int) -> str | None:
        got = self.lead_item_state(n)
        return got[0] if got else None

    def lead_recovery_keys(self) -> list[str]:
        """Wake keys of the recovery items (`<n>:<class>:<claim or verdict time>`): the same stale state keys
        the same, so it wakes the Lead once (0034 §6.4 Pace: "one actionable or stale item")."""
        out = []
        for n in sorted([*self.issues, *self.prs]):
            got = self.lead_item_state(n) if n != self.board else None
            if got:
                out.append(f"{n}:{got[0]}:{got[1]}")
        return out

    def lead_pack_numbers(self, items: list[dict]) -> list[int]:
        """Every item the Lead pack holds: the Lead items plus the recovery list (any in-progress or ready
        task with an expired claim or a failed dispatch, any PR pending past the stuck limit)."""
        nums = {i["number"] for i in items if i["number"] is not None}
        nums |= {n for n in [*self.issues, *self.prs] if n != self.board and self.lead_item_class(n)}
        return sorted(nums)

    def lead_pack_choice(self, items: list[dict], asked: list[dict]) -> tuple[str, str | None, int | None]:
        """(model, reason, item) for a lead run (0034 §6.4; 0040 §3 step 3, A275): Opus when any item in the
        pack is heavy or carries a trusted `escalate: opus`, else the base. Fresh keys only decide whether to
        wake the Lead; the pack holds every current item."""
        wanted = {i["number"] for i in asked}
        for n in self.lead_pack_numbers(items):
            tn = n if n in self.issues else (self.prs.get(n) or {}).get("task_issue")
            b = self.task(tn) if tn in self.issues else None
            got = model_select.lead_model(effort=b.effort if b else None, escalate=n in wanted, cfg=self.cfg)
            if got[1]:
                return got[0], got[1], n
        return model_select.lead_model(cfg=self.cfg)[0], None, None

    def lead_pack_model(self, items: list[dict], asked: list[dict]) -> str:
        return self.lead_pack_choice(items, asked)[0]

    def lead_record(self, choice: tuple, wake: str, fresh: list[str]) -> None:
        """0040 §3 steps 3 and 5: keep why the last Lead run was started and on which model, so the next
        review can count wakes and Opus runs by cause (`lead.last_dispatch` in the board state)."""
        model, reason, item = choice
        self.state.setdefault("lead", {})["last_dispatch"] = {
            "at": self.nowiso, "model": model, "model_reason": reason, "model_item": item, "wake": wake,
            "fresh": sorted(fresh)[:20], "fresh_count": len(fresh)}

    def queue_key(self) -> str | None:
        """`queue:<bucket>`: the current time over `lead.queue_refill_minutes`, so a refill wake is once a window."""
        window = max(1, int((self.cfg.get("lead") or {}).get("queue_refill_minutes", 180)))
        return f"queue:{int(self.now.timestamp() // 60 // window)}"

    def queue_wake_keys(self, qkey: str | None) -> set[str]:
        """The queue wake key (0039 §3.2) while the Lead is live, the queue is not exhausted and the open task
        count (ready, queued, in progress) is below `queue_low`. Pause, hold and cooldown are lead_wake's."""
        if not qkey or not self.lead_live() or "agents/paused" in self.labels[self.board]:
            return set()
        if (self.state.get("flags") or {}).get("queue_exhausted"):
            return set()
        # `lead.queue_bucket` is the window a refill wake was sent for. A Lead run's completion rewrites
        # `lead.seen` from its pack items alone, so the window is kept here, where completion leaves it.
        if (self.state.get("lead") or {}).get("queue_bucket") == qkey:
            return set()
        open_n = sum(1 for n in self.issues if self.status(n) in STATUSES[:3])
        return {qkey} if open_n < self.cfg["queue_low"] else set()

    def lead_wake(self, blocked: bool) -> None:
        cfg = self.cfg.get("lead") or {}
        if not cfg.get("enabled"):
            return
        lead = self.state.setdefault("lead", {})
        items = self.lead_items()
        open_n = set(self.issues) | set(self.prs)
        # Entry keys (`IB-<id>:<hash>`) stay while their entry is open, or while their surface's scan failed.
        held = {f"{prefix}-" for key, _, prefix in SURFACES if self.scan.get(key) != "ok"} if surfaces_on(self.cfg) \
            else set()
        live_keys = {item_key(i) for i in items}
        qkey = self.queue_key()
        seen = [k for k in lead.get("seen") or [] if isinstance(k, str) and (
            (k == qkey and qkey is not None)
            or (k.split(":", 1)[0].isdigit() and int(k.split(":", 1)[0]) in open_n)
            or (k.split(":", 1)[0].split("-")[0] in ("IB", "WA") and (k in live_keys or k[:3] in held)))]
        if seen != lead.get("seen"):
            lead["seen"] = seen
        keys = sorted({item_key(i) for i in items} | set(self.lead_recovery_keys()) | self.queue_wake_keys(qkey))
        fresh = [k for k in keys if k not in seen]
        # A trusted `escalate: opus` newer than the last lead dispatch wakes an already-seen item once: the
        # dispatch moves `dispatched_at` past it, and a failed dispatch restores it (so the retry still sees it).
        asked = [i for i in items if self.lead_escalation(i, lead.get("dispatched_at"))]
        if not (fresh or asked) or not self.lead_live() or self.runs("lead") or blocked or self.in_cooldown():
            return
        sent, last = ts(lead.get("dispatched_at")), ts(lead.get("last_run_at"))
        if sent:
            since = (self.now - sent).total_seconds() / 60
            if since < cfg["min_gap_minutes"]:
                return
            if not (last and last >= sent) and since < cfg["lock_minutes"]:
                return  # the lock: dispatched, no lead run seen yet
        undo = {"what": "Lead run", "post": [],
                "state": [self.was("lead", "dispatched_at"), self.was("lead", "seen"), self.was("lead", "last_dispatch"),
                          {"path": ["lead", "failed_launches"], "value": lead.get("failed_launches", 0) + 1}]}
        choice, wake = self.lead_pack_choice(items, asked), "fresh" if fresh else "escalate"
        reason = "queue" if qkey in fresh else "item"
        if qkey in fresh:
            undo["state"].append(self.was("lead", "queue_bucket"))
        self.dispatch(ARCH_WF, {"role": "lead", "reason": reason, "model": choice[0]}, undo=undo,
                      why={"model_reason": choice[1], "wake": wake})
        self.lead_record(choice, wake, fresh)
        lead["dispatched_at"] = self.nowiso
        lead["seen"] = sorted(set(seen) | set(keys))
        if qkey in fresh:
            lead["queue_bucket"] = qkey
        self.lead_sent = {i["number"] for i in items if i.get("number") in self.prs}

    def lead_line(self) -> list[str]:
        if not lead_on(self.cfg):
            return []
        lead = self.state.get("lead") or {}
        fails = lead.get("failed_launches", 0)
        mode = "on" if self.lead_live() else "fallback"
        last = et_label(lead["last_run_at"]) if lead.get("last_run_at") else "never"
        d = lead.get("last_dispatch") if isinstance(lead.get("last_dispatch"), dict) else {}
        why = (f"; last start: {d.get('wake')}, {d.get('model')}"
               + (f" ({d['model_reason']} on #{d.get('model_item')})" if d.get("model_reason") else "")) if d else ""
        return [f"**Lead:** {mode} ({fails} failed launches); last run {last}{why}"]

    def architect_wake(self, blocked: bool, starved_ok: bool) -> None:
        cfg, st = self.cfg, self.state
        arch = st.setdefault("architect", {})
        A, L = self.items(NA), self.items(NL)
        if self.lead_live():  # the Lead's items are not the Architect's while the Lead is live (P13)
            L = [i for i in L if NA in i["labels"]]
        EA = self.entry_items("architect")
        EL = [] if self.lead_live() else self.entry_items("lead")  # live: the Lead's wake takes them (P13)
        self.reseen(A, L, [i["key"] for i in EA + EL])
        A, L = A + EA, L + EL
        online = codex_online(self.snap.get("codex_line", ""), self.now, cfg)
        # A162: while Codex is online it gets the first look at each needs/architect item (LEAD.md
        # "Architect triage"): a younger item offers `lead-ready` instead and counts toward batch/waited
        # once it is codex_first_look_minutes old. Offline: no delay, no change.
        first = cfg.get("codex_first_look_minutes", 0) if online else 0
        young = [i for i in A if (minutes(self.now, i["since"]) or 0) < first]
        lead = self.lead_counts(L + young, online)
        if young:
            A = [i for i in A if i not in young]
        locked = "architect-ready" in self.labels[self.board]
        if locked and age(self.now, arch.get("dispatched_at"), 1e9) >= cfg["architect_lock_minutes"]:
            self.remove(self.board, "architect-ready")
            self.act("note", text="stale architect lock")
            locked = False
        queue = sum(1 for n in self.issues if self.status(n) in STATUSES[:3])
        last = minutes(self.now, arch.get("last_run_at"))
        open_q = not (st.get("flags") or {}).get("queue_exhausted")
        daily_due = last is None or last >= cfg["architect_daily_hours"] * 60
        thin = queue < cfg["queue_low"]
        slots_idle = self.dispatchable < cfg["slots"]
        reasons = [("batch", len(A) >= cfg["architect_batch"]),
                   ("waited", bool(A) and self.oldest(A) >= cfg["architect_wait_minutes"]),
                   ("lead", lead),
                   ("starved", starved_ok and bool(A or L)),
                   ("missed", bool(arch.get("missed"))),
                   ("daily", daily_due and bool(A or L or (thin and open_q))),
                   ("queue", daily_due and slots_idle and open_q)]
        if locked or self.runs("architect") or (st["day"].get("architect_runs", 0) >= cfg["architect_max_runs_per_day"]):
            return
        # Eligible keys: not yet seen, or seen once and the reseen time has passed. An item that waits for
        # the owner is out of automatic wake.
        hist, hours = st.get("architect_hist") or {}, cfg["architect_reseen_hours"]
        wkey = lambda i: i.get("key") or item_key(i)  # noqa: E731
        keys = {wkey(i) for i in A + L if NO not in i["labels"]}
        seen = {k for k in keys if self.sighted(hist.get(k), hours)} | {
            i["key"] for i in A + L if i.get("seen_run")}
        for reason, fires in reasons:
            if not fires:
                continue
            gap = cfg["architect_starved_gap_minutes"] if reason == "starved" else cfg["architect_min_gap_minutes"]
            if not self.gap_ok(arch, gap):
                continue
            if reason not in ("daily", "missed", "queue") and keys <= seen:
                continue
            if self.in_cooldown():
                arch["missed"] = True
            elif not blocked:
                undo = {"what": "Architect run", "post": [],
                        "state": [self.was("architect", "dispatched_at"), self.was("day", "architect_runs")]}
                if surfaces_on(cfg):  # entry_items reads it; off, the board state stays as before
                    undo["state"].append(self.was("architect", "last_dispatch_at"))
                i = len(self.actions)
                if self.add(self.board, "architect-ready"):
                    undo["post"].append({"when": i, "action": {"op": "remove_label", "number": self.board,
                                                               "label": "architect-ready"}})
                self.dispatch(ARCH_WF, {"role": "architect", "reason": reason}, needs_prev=True, undo=undo)
                arch["dispatched_at"] = self.nowiso
                if surfaces_on(cfg):
                    arch["last_dispatch_at"] = self.nowiso
                st["day"]["architect_runs"] = st["day"].get("architect_runs", 0) + 1
            return

    # --- WH3 (#1384, A243; 0037 §4, §6): the urgent run and the scheduled full review ---
    def architect_busy(self) -> bool:
        """An Architect job is queued or running, or Tick's lock says one was dispatched and has not ended
        (`architect-ready`, younger than `architect_lock_minutes`). One Architect runs at a time."""
        arch = self.state.get("architect") or {}
        locked = ("architect-ready" in self.labels[self.board]
                  and age(self.now, arch.get("dispatched_at"), 1e9) < self.cfg["architect_lock_minutes"])
        return locked or bool(self.runs("architect"))

    def development_active(self) -> bool:
        """An open task PR, a ready or queued task (as read, before this pass started any), or a merge to `main` in
        the last 24 h (main's head commit)."""
        if any((p.get("head_ref") or "").startswith("task/") for p in self.prs.values()):
            return True
        if any({"status/ready", "status/queued"} & set(i.get("labels") or []) for i in self.issues.values()):
            return True
        reads = self.snap.get("health_reads") if isinstance(self.snap.get("health_reads"), dict) else {}
        main = reads.get("main") or self.snap.get("main")
        when = ts(main.get("date")) if isinstance(main, dict) else None
        return bool(when) and (self.now - when).total_seconds() <= 24 * 3600

    def activity_sig(self) -> list[str]:
        """A284: what a cadence or full-review run would read as new work: each open task PR's head and each ready
        or queued task. A task merge drops its PR from the list; Tick's own record merges (architect/*, lead/*
        branches) and main's head alone change nothing."""
        heads = sorted(f"{n}:{p.get('head_sha')}" for n, p in self.prs.items()
                       if (p.get("head_ref") or "").startswith("task/"))
        tasks = sorted(f"T{n}" for n, i in self.issues.items()
                       if {"status/ready", "status/queued"} & set(i.get("labels") or []))
        return heads + tasks

    def architect_modes(self, hold: bool, cool: bool) -> None:
        """The urgent run first, then the full review. Neither reads or changes the ordinary wake's records (seen
        keys, gap, `day.architect_runs`). The caller holds them while paused; the budget hold and the Claude-limit
        cooldown hold them too. The mode of an earlier dispatch is cleared once no Architect job is in flight."""
        busy = self.architect_busy()
        if not busy and isinstance(self.state.get("architect"), dict):
            self.state["architect"].pop("mode", None)
        sent = self.urgent_wake(self.urgent_seen(), busy, hold or cool)
        # As health_pass: load_snapshot always reads for health; a hand-made snapshot without those reads (a test,
        # a replay) starts no full-review clock, so it stays byte-identical to what it was before WH3.
        if "health_reads" in self.snap:
            self.full_review_wake(busy or sent, hold or cool)

    def mode_dispatch(self, mode: str, undo_state: list, counter: str | None = None) -> None:
        """One Architect run in `mode` (its reason, so the run is titled `architect <mode>`) with Tick's lock, as
        architect_wake starts one. `day.<counter>` counts it, never `day.architect_runs`. A failed dispatch puts every
        record back."""
        st, arch = self.state, self.state.setdefault("architect", {})
        undo = {"what": f"Architect {mode} run", "post": [],
                "state": [self.was("architect", "dispatched_at"), self.was("architect", "mode"), *undo_state]
                + ([self.was("day", counter)] if counter else [])}
        if surfaces_on(self.cfg):
            undo["state"].append(self.was("architect", "last_dispatch_at"))
        i = len(self.actions)
        if self.add(self.board, "architect-ready"):
            undo["post"].append({"when": i, "action": {"op": "remove_label", "number": self.board,
                                                       "label": "architect-ready"}})
        self.dispatch(ARCH_WF, {"role": "architect", "reason": mode}, needs_prev=True, undo=undo)
        arch.update(dispatched_at=self.nowiso, mode=mode)
        if surfaces_on(self.cfg):
            arch["last_dispatch_at"] = self.nowiso
        if counter:
            st["day"][counter] = st["day"].get(counter, 0) + 1

    def urgent_seen(self) -> list[dict]:
        """Urgent Architect runs that started in the last 24 h, whoever started them (Tick, or agent-health.yml in
        WH6, which counts the same runs): lab-state `urgent_runs` [{key, at}]. A run is seen in flight as
        `architect urgent` (keyed by its run id, else its start) or by its ledger line (`reason: urgent`, keyed by
        its run id)."""
        found = [(str(r.get("id") or r.get("created_at")), ts(r.get("created_at"))) for r in self.runs("architect")
                 if (r.get("display_title") or "").strip() == "architect urgent"]
        found += [(str(ln.get("run") or ln.get("t")), ts(ln.get("t")) or ts(ln.get("_created_at")))
                  for ln in self.snap.get("ledger") or [] if isinstance(ln, dict) and ln.get("kind") == "architect"
                  and ln.get("role") == "architect" and ln.get("reason") == "urgent"]
        st, window = self.state, URGENT_LOG_HOURS * 60
        log = [r for r in st.get("urgent_runs") or [] if isinstance(r, dict) and isinstance(r.get("key"), str)
               and age(self.now, r.get("at"), 1e9) < window]
        keys = {r["key"] for r in log}
        for key, when in found:
            if when and key not in keys and (self.now - when).total_seconds() / 60 < window:
                log.append({"key": key, "at": iso(when)})
                keys.add(key)
        log = sorted(log, key=lambda r: r["at"])[-URGENT_RUNS_KEPT:]
        if log:
            st["urgent_runs"] = log
        else:
            st.pop("urgent_runs", None)
        return log

    def urgent_wake(self, log: list[dict], busy: bool, held: bool) -> bool:
        """`urgent-architect` on the health issue, added by a trusted login: an Architect run in mode `urgent`, past
        architect_wake, seen keys, the wake gap and the ordinary daily cap. Its own cap, `urgent.max_per_day`, counts
        the urgent runs of the last 24 h from every path, plus Tick's own dispatch while its run is not seen yet. Each
        urgent run that starts after the label is an attempt. The label stays until a run sends `ack_urgent`; with
        none, Tick tries again `retry_minutes` after the last run, and after `max_attempts` it sets `health/critical`
        and `needs/owner` on the health issue and stops. True when it dispatched."""
        st, s, n = self.state, mode_settings(self.cfg, "urgent"), architect_apply.health_issue(self.cfg)
        if n not in self.issues or URGENT_LABEL not in self.labels[n]:
            st.pop("urgent", None)
            return False
        read = self.snap.get("urgent_label") if isinstance(self.snap.get("urgent_label"), dict) else {}
        if read.get("error"):  # fail closed for this pass, and say so
            self.urgent_unknown = _md_text(read["error"])[:80]
            self.act("note", text=f"urgent-architect on #{n}: unknown read ({self.urgent_unknown}): no urgent run")
            return False
        label_at = read.get("at") if ts(read.get("at")) else None
        if not label_at or not self.is_trusted(read.get("actor")):
            return False  # not added by a trusted login, or who added it is unknown (a failed read)
        ep = st.get("urgent") if isinstance(st.get("urgent"), dict) else {}
        if ep.get("label_at") != label_at:  # a new label: a new episode
            ep = {"label_at": label_at, "runs": []}
        st["urgent"] = ep
        runs, last, sent = [str(x) for x in ep.get("runs") or []], ts(ep.get("last_at")), ts(ep.get("sent"))
        for r in log:
            at = ts(r["at"])
            if at >= ts(label_at) and r["key"] not in runs:
                runs.append(r["key"])
                last = max(last, at) if last else at
            if sent and at >= sent:
                sent = None  # Tick's own dispatch has started: it is in the log now
        if sent and (self.now - sent).total_seconds() / 60 >= URGENT_LOG_HOURS * 60:
            sent = None
        ep["runs"] = runs[-URGENT_RUNS_KEPT:]
        if last:
            ep["last_at"] = iso(last)
        if not sent:
            ep.pop("sent", None)
        if ep.get("stopped") or busy:
            return False
        if last:
            ended = ts((st.get("architect") or {}).get("last_run_at"))
            if (self.now - max(last, ended or last)).total_seconds() / 60 < s["retry_minutes"]:
                return False
        if len(ep["runs"]) >= s["max_attempts"]:
            self.urgent_stop(n, ep)
            return False
        if held or len(log) + (1 if ep.get("sent") else 0) >= s["max_per_day"]:
            return False
        self.mode_dispatch("urgent", [self.was("urgent", "last_at"), self.was("urgent", "sent")])
        ep["last_at"] = ep["sent"] = self.nowiso
        return True

    def urgent_stop(self, n: int, ep: dict) -> None:
        """No `ack_urgent` after the last attempt: `health/critical` (the only health/* label), `needs/owner`, once."""
        for lb in HEALTH_LABELS:
            if lb != "health/critical":
                self.remove(n, lb)
        self.add(n, "health/critical")
        self.add(n, NO)
        self.act("comment", number=n, body=f"Urgent Architect: {len(ep['runs'])} attempts and no `ack_urgent`. "
                 "Tick set `health/critical` and `needs/owner`, and starts no more urgent runs until "
                 "`urgent-architect` is removed and added again.")
        ep["stopped"] = self.nowiso

    def full_review_wake(self, busy: bool, held: bool) -> None:
        """While development is active: an Architect run in mode `full-review` once `full_review.every_minutes` have
        passed since the last full review started, at most `max_per_day` a day. A recent ordinary or urgent run, the
        wake gap, seen keys, a full queue and no `needs/architect` never suppress it; a due review waits for a running
        Architect and starts when it ends. With none on record, the clock starts at the first active pass."""
        st, s = self.state, mode_settings(self.cfg, "full_review")
        if not self.development_active():
            return
        rec = st.setdefault("full_review", {}) if isinstance(st.get("full_review", {}), dict) else {}
        base = ts(rec.get("last_at")) or ts(rec.get("since"))
        if base is None:
            st["full_review"] = {**rec, "since": self.nowiso}
            return
        if ((self.now - base).total_seconds() / 60 < s["every_minutes"] or busy or held
                or st["day"].get("full_review_runs", 0) >= s["max_per_day"]):
            return
        sig = self.activity_sig()
        if "sig" in rec and rec["sig"] == sig:
            return  # A284: nothing new to read since the last full review
        self.mode_dispatch("full-review", [self.was("full_review", "last_at"), self.was("full_review", "sig")],
                           counter="full_review_runs")
        rec["last_at"], rec["sig"] = self.nowiso, sig

    def modes_line(self) -> list[str]:
        ep = self.state.get("urgent")
        why = getattr(self, "urgent_unknown", None)
        if why:
            n = architect_apply.health_issue(self.cfg)
            return [f"**Urgent Architect:** unknown: who added `urgent-architect` to #{n} could not be read ({why}); "
                    "no urgent run this pass"]
        if not isinstance(ep, dict) or not ep.get("label_at"):
            return []
        n = len(ep.get("runs") or [])
        if ep.get("stopped"):
            return [f"**Urgent Architect:** stopped after {n} attempts with no `ack_urgent` (`health/critical`, "
                    "`needs/owner`)"]
        return [f"**Urgent Architect:** {n} of {mode_settings(self.cfg, 'urgent')['max_attempts']} attempts"
                + (f", the last {et_label(ep['last_at'])}" if ep.get("last_at") else "")
                + "; the label stays until a run sends `ack_urgent`"]

    def reviewer_wake(self) -> None:
        cfg, st = self.cfg, self.state
        rev = st.setdefault("reviewer", {})
        D = [i for i in self.items(ND) if i["number"] not in self.lead_sent]  # A261
        gate = False
        for i in D:
            b = self.pr_task(self.prs[i["number"]])[3] if i["number"] in self.prs else None
            gate = gate or bool(b and b.review == "design-gate")
        reasons = [("gate", gate), ("batch", len(D) >= cfg["reviewer_batch"]),
                   ("waited", bool(D) and self.oldest(D) >= cfg["reviewer_wait_minutes"])]
        if (self.runs("reviewer") or st["day"].get("reviewer_runs", 0) >= cfg["reviewer_max_runs_per_day"]
                or age(self.now, rev.get("dispatched_at"), 1e9) < cfg["architect_lock_minutes"]
                or {item_key(i) for i in D} <= set(rev.get("seen") or [])):
            return
        for reason, fires in reasons:
            gap = cfg["reviewer_gate_gap_minutes"] if reason == "gate" else cfg["reviewer_min_gap_minutes"]
            if fires and self.gap_ok(rev, gap):
                self.dispatch(ARCH_WF, {"role": "reviewer", "reason": reason},
                              undo={"what": "reviewer run", "post": [],
                                    "state": [self.was("reviewer", "dispatched_at"),
                                              self.was("day", "reviewer_runs")]})
                rev["dispatched_at"] = self.nowiso
                st["day"]["reviewer_runs"] = st["day"].get("reviewer_runs", 0) + 1
                return

    def review_items(self) -> list[dict]:
        """Items for the independent review role (WR-14): green `merge: architect` PRs not yet reviewed at
        the head, and needs/architect or needs/lead issues without a `Review prep:` newer than the label."""
        out = []
        for pr, cls, _, _ in self.tracked():
            n, head = pr["number"], pr["head_sha"]
            if cls != "architect" or self.pr_verdict.get(n) != "success":
                continue
            pushed = pr.get("head_pushed_at") or ""
            reviews = [r for r in (pr.get("review_evidence") or {}).get("reviews", []) if self.is_trusted(r.get("author"))]
            if any(block.glob_match(f, "tools/lab/**") for f in pr.get("changed_paths") or []):
                # A256: the merge check needs `Reviewed <sha7>: ok` here (paths_missing), so a Lead approval
                # must not suppress the wake; only a review outcome at the head does.
                state = self.review_state(pr)
                if state.startswith("reviewed ok") or state == "changes requested":
                    continue
            elif head_reviewed(head, pushed, self.comments(pr), reviews) or self.content_reviewed(pr, reviews):
                continue
            labels = sorted(self.labels[n])
            out.append({"number": n, "head_sha": head, "body": pr.get("body"), "labels": labels,
                        "title": pr.get("title", ""), "since": pushed if ts(pushed) else self.nowiso})
        for lab in (NA, NL):
            for i in self.items(lab):
                n = i["number"]
                if n not in self.issues or any(o["number"] == n for o in out):
                    continue
                if issue_prepped(i["since"], self.comments(self.issues[n])):
                    continue
                out.append(i)
        return out

    def content_reviewed(self, pr: dict, reviews: list[dict]) -> bool:
        """0040 §3 step 6 (A280): a merge-of-main head whose content head (step 5) was reviewed needs no new
        review. The content head's evidence counts from when Tick first saw it. Never for `tools/lab/**` PRs:
        the caller keeps those exact-head (A256)."""
        n, head = pr["number"], pr["head_sha"]
        ch = self.content_head(n)
        if ch == head:
            return False
        rec = (self.state.get("content_head") or {}).get(str(n)) or {}
        return head_reviewed(ch, rec.get("at") or "", self.comments(pr), reviews)

    def review_wake(self) -> None:
        cfg, st = self.cfg, self.state
        if not cfg.get("review_enabled"):
            return
        rev = st.setdefault("review", {})
        R = [i for i in self.review_items() if i["number"] not in self.lead_sent]  # A261: next pass
        if not R or self.runs("review") or st["day"].get("review_runs", 0) >= cfg["review_max_runs_per_day"]:
            return
        if age(self.now, rev.get("dispatched_at"), 1e9) < cfg["architect_lock_minutes"]:
            return
        reasons = [("batch", len(R) >= cfg["review_batch"]),
                   ("waited", self.oldest(R) >= cfg["review_wait_minutes"])]
        for reason, fires in reasons:
            if fires and self.gap_ok(rev, cfg["review_min_gap_minutes"]):
                self.dispatch(ARCH_WF, {"role": "review", "reason": reason},
                              undo={"what": "review run", "post": [],
                                    "state": [self.was("review", "dispatched_at"),
                                              self.was("day", "review_runs")]})
                rev["dispatched_at"] = self.nowiso
                st["day"]["review_runs"] = st["day"].get("review_runs", 0) + 1
                return

    def workflow_wake(self, blocked: bool) -> None:
        """WH4 (0037 §3): the Workflow Reviewer, by the state label's cadence (`every_minutes`), earlier on a new
        `workflow/attention` report or a worse suggested state on two passes in a row (once per disagreement). At
        most one in `min_gap_minutes` of its last dispatch or run, `max_per_day` a day, one at a time. Never while
        `workflow_reviewer.enabled` is off (the board state is then untouched). Paused, cooling down or on a budget
        hold it dispatches nothing but still counts. It reads the suggestion health.py stored on the last pass, so
        its dispatch is one health.py sees this pass."""
        if not workflow_reviewer_on(self.cfg):
            return
        s, st, hi = workflow_settings(self.cfg), self.state, architect_apply.health_issue(self.cfg)
        rec = st.setdefault("workflow", {})
        label = health_label(self.labels.get(hi)) if hi in self.issues else None
        reports = sorted(n for n in list(self.issues) + list(self.prs) if ATTENTION in self.labels[n])
        known = [n for n in rec.get("reports") or [] if n in reports]
        if known != rec.get("reports", []):
            rec["reports"] = known
        hs = st.get("health") if isinstance(st.get("health"), dict) else {}
        worse, was = None, rec.get("worse") if isinstance(rec.get("worse"), dict) else {}
        if health_worse(hs.get("state"), label):
            k = f"{hs['state']}>{label or 'none'}"
            passes = was.get("passes") if isinstance(was.get("passes"), int) else 0
            worse = ({**was, "passes": min(passes + 1, WORSE_PASSES)} if was.get("key") == k
                     else {"key": k, "since": self.nowiso, "passes": 1})
        if worse:
            rec["worse"] = worse
        else:
            rec.pop("worse", None)
        back = [self.was("workflow", k) for k in ("dispatched_at", "last_dispatch_at", "reports", "worse", "sig")]
        sig = {"health": [hs.get("state")] + sorted(str(i.get("key")) for i in hs.get("incidents") or []
                                                     if isinstance(i, dict)),
               "reports": reports, "activity": self.activity_sig()}

        def covered() -> None:  # a run is dispatched: it covers the open reports and the disagreement
            rec["last_dispatch_at"], rec["reports"], rec["sig"] = self.nowiso, reports, sig
            if rec.get("worse"):
                rec["worse"]["fired"] = True

        served = next((a for a in self.actions if a["op"] == "dispatch" and a["workflow"] == ARCH_WF
                       and a["inputs"].get("role") == "workflow"), None)
        if served:  # a dispatch request started one on this pass; its undo puts this back too
            served.setdefault("undo", {"what": "Workflow Reviewer run", "post": [], "state": []})["state"] += back
            covered()
            return
        if blocked or self.runs("workflow") or self.day_cap("workflow"):
            return
        if age(self.now, rec.get("dispatched_at"), 1e9) < self.cfg["architect_lock_minutes"]:
            return  # dispatched, no run seen yet
        times = [t for t in (ts(rec.get(k)) for k in ("last_dispatch_at", "dispatched_at", "last_run_at")) if t]
        if times and (self.now - max(times)).total_seconds() / 60 < s["min_gap_minutes"]:
            return
        sent = [t for t in (ts(rec.get("last_dispatch_at")), ts(rec.get("dispatched_at"))) if t]
        since = max(sent) if sent else ts(rec.get("last_run_at"))
        every = s["every_minutes"].get(label or "stable", WORKFLOW_DEFAULTS["every_minutes"]["stable"])
        reasons = [("report", any(n not in known for n in reports)),
                   ("worse", bool(worse and worse["passes"] >= WORSE_PASSES and not worse.get("fired"))),
                   ("cadence", (since is None or (self.now - since).total_seconds() / 60 >= every)
                    and rec.get("sig", None) != sig)]  # A284: a cadence run needs something new to read
        reason = next((r for r, fires in reasons if fires), None)
        if not reason:
            return
        self.dispatch(ARCH_WF, {"role": "workflow", "reason": reason, "model": workflow_model(self.cfg, label)},
                      undo={"what": "Workflow Reviewer run", "post": [],
                            "state": back + [self.was("day", "workflow_runs")]})
        rec["dispatched_at"], rec["sig"] = self.nowiso, sig
        st["day"]["workflow_runs"] = st["day"].get("workflow_runs", 0) + 1
        covered()

    # --- owner answers (0034 section 6.2; login only while owner_answers.enabled is off) ---
    def owner_answered(self, item: dict, after: str | None) -> bool:
        """The item's last comment is the owner's answer and newer than `after`."""
        last, owner = item.get("last_comment") or {}, self.owner.lower()
        if not (owner and after and (last.get("author") or "").lower() == owner
                and (last.get("created_at") or "") > after):
            return False
        if not owner_answers_on(self.cfg):
            return True
        if last.get("performed_via_github_app"):
            return False
        found = sorted(self.comments(item), key=lambda c: c.get("created_at") or "")
        at = next((i for i in range(len(found) - 1, -1, -1)
                   if (found[i].get("author") or "").lower() == owner
                   and found[i].get("created_at") == last.get("created_at")), None)
        if at is None:  # the body is unknown: not an answer
            return False
        earlier = [rest_comment(c) for c in found[:at]]
        if (item.get("body") or "").startswith(owner_answer.QUESTION_PREFIX):  # the body is the question
            earlier.insert(0, rest_comment({"author": item.get("author"), "body": item["body"],
                                            "created_at": item.get("created_at") or ""}))
        return owner_answer.answers_owner_question(
            rest_comment(found[at]), earlier, self.owner,
            lambda c: self.is_trusted((c.get("user") or {}).get("login")))

    def owner_close(self, rec: dict, after: str) -> bool:
        """An `owner_closed` record is the owner's own close, after `after`."""
        owner = self.owner.lower()
        if not (owner and (rec.get("closed_by") or "").lower() == owner and (rec.get("closed_at") or "") > after):
            return False
        if not owner_answers_on(self.cfg):
            return True
        if not rec.get("close_at"):  # no close event read: not an answer
            return False
        event = {"event": "closed", "actor": {"login": rec.get("close_actor") or ""}, "created_at": rec["close_at"],
                 "performed_via_github_app": rec.get("performed_via_github_app")}
        window = (self.cfg.get("owner_answers") or {}).get("close_window_seconds", 120)
        return owner_answer.is_owner_close(event, [rest_comment(c) for c in rec.get("comments") or []],
                                           self.owner, window)

    def fold_shadow(self) -> None:
        got = self.snap.get("shadow")
        if shadow_on(self.cfg) and got is not None:
            self.state["shadow"] = {k: got[k] for k in ("tick", "n", "not_compared")}

    def shadow_line(self) -> list[str]:
        rec = self.state.get("shadow") if shadow_on(self.cfg) else None
        if not rec:
            return []
        if rec.get("n") is None:
            return [f"Shadow: not compared (tick {rec.get('tick')})"]
        nc = rec.get("not_compared") or []
        return [f"Shadow: {rec['n']} differences (tick {rec.get('tick')})"
                + (f"; not compared: {', '.join(nc)}" if nc else "")]

    # --- rule 9b: queue_exhausted (W-10) ---
    def queue_flag(self) -> None:
        """The flag clears when the owner answers an `owner-decides` / `needs/owner` item; once it has stood for
        more than `queue_flag_remind_hours` the owner gets one board mention, at most once per 24 hours."""
        st, cfg = self.state, self.cfg
        flags = st.setdefault("flags", {})
        if not flags.get("queue_exhausted"):
            st.pop("queue_exhausted_since", None)
            st.pop("queue_exhausted_reminded_at", None)
            if not flags:
                st.pop("flags")
            return
        since = st.setdefault("queue_exhausted_since", self.nowiso)
        watched = (NO, "owner-decides")
        answered = any(self.owner_close(c, since) for c in self.snap.get("owner_closed", []))
        for item in list(self.issues.values()) + list(self.prs.values()):
            if any(lb in self.labels[item["number"]] for lb in watched) and self.owner_answered(item, since):
                answered = True
        if answered:
            flags["queue_exhausted"] = False
            st.pop("queue_exhausted_since", None)
            st.pop("queue_exhausted_reminded_at", None)
            return
        pending = [n for n in sorted(self.issues) + sorted(self.prs) if NO in self.labels[n]]
        if (pending and "agents/paused" not in self.labels[self.board]
                and age(self.now, since, 0) > cfg.get("queue_flag_remind_hours", 6) * 60
                and age(self.now, st.get("queue_exhausted_reminded_at"), 1e9) >= 24 * 60):
            title = lambda n: (self.issues.get(n) or self.prs.get(n))["title"]  # noqa: E731
            self.act("comment", number=self.board,
                     body=f"@{self.owner or 'owner'} the queue is exhausted and waiting for you: "
                     + ", ".join(f"#{n} ({safe_title(title(n))})" for n in pending))
            st["queue_exhausted_reminded_at"] = self.nowiso

    # --- rule 9 ---
    def owner_rule(self, hold: bool) -> None:
        for n, item in sorted(list(self.issues.items()) + list(self.prs.items())):
            if NO not in self.labels[n]:
                continue
            if self.owner_answered(item, (item.get("label_since") or {}).get(NO)):
                self.add(n, NA, "Owner answered; Architect to act.")
                self.remove(n, NO)
        pending = [n for n in sorted(self.issues) + sorted(self.prs) if NO in self.labels[n]]
        if hold:
            pending.append(self.board)
        digest = hashlib.sha1(",".join(map(str, pending)).encode()).hexdigest()[:16] if pending else ""
        if pending and digest != self.state.get("owner_ping_hash"):
            title = lambda n: (self.issues.get(n) or self.prs.get(n) or {"title": "budget hold"})["title"]  # noqa: E731
            self.act("comment", number=self.board, body=f"@{self.owner or 'owner'} needs you: "
                     + ", ".join(f"#{n} ({safe_title(title(n))})" for n in pending))
        self.state["owner_ping_hash"] = digest

    # --- workflow health (WH1, #1382, A243): observe only, at 0 tokens ---
    def health_pass(self, paused: bool, hold: bool) -> None:
        """Facts this pass decided go to health.py, which stores `health` in the state. Never raises."""
        try:
            decided = {
                "paused": paused, "budget_hold": hold,
                "cooldown": bool((self.state.get("cooldown") or {}).get("since")),
                "verdict": {str(n): v for n, v in self.pr_verdict.items()},
                "review": {str(p["number"]): self.review_state(p) for p in self.verdict_prs()
                           if self.pr_verdict.get(p["number"]) == "success"},
                "dispatches": [{"workflow": a["workflow"], **a["inputs"]} for a in self.actions
                               if a["op"] == "dispatch"],
                "keys": {str(n): item_key(i) for n, i in list(self.issues.items()) + list(self.prs.items())},
            }
        except Exception as e:  # noqa: BLE001 - health is told, and reports unknown
            decided = {"paused": paused, "error": f"{type(e).__name__}: {str(e)[:80]}"}
        try:
            self.state["health"] = health.run(self.snap, decided, self.state, self.cfg, self.now)
        except Exception as e:  # noqa: BLE001 - health.run does not raise; this is the second fence
            self.state["health"] = health.failed_health(self.state.get("health"), f"health: {type(e).__name__}",
                                                        self.now, self.cfg)

    # --- rule 10 ---
    def seen_note(self, e) -> str:
        last = minutes(self.now, e.get("last")) if isinstance(e, dict) else None
        return "" if last is None else f", seen {int(max(last, 0) // 60)} h ago, still waiting"

    def owner_reason(self, n: int) -> str:
        """Why an item waits for the owner, for one board line (WR-5): the newest trusted `Owner question:`,
        else the comment Tick wrote with the needs/owner label (this pass, or found next to the label event),
        else a note that none was recorded."""
        item = self.issues.get(n) or self.prs.get(n) or {}
        found = [c for c in self.comments(item) if c["body"].startswith("Owner question:")]
        body = max(found, key=lambda c: ts(c["created_at"]) or datetime.min.replace(tzinfo=timezone.utc))["body"] if found else None
        if body is None:
            for i, a in enumerate(self.actions[:-1]):  # same pass: add() posts the comment right after the label
                nxt = self.actions[i + 1]
                if (a["op"] == "add_labels" and a["number"] == n and NO in a["labels"]
                        and nxt["op"] == "comment" and nxt["number"] == n):
                    body = nxt["body"]
        if body is None:
            since = ts((item.get("label_since") or {}).get(NO))
            owner = self.owner.lower()
            for c in sorted(self.comments(item), key=lambda c: c["created_at"]):
                who, at = (c.get("author") or "").lower(), ts(c["created_at"])
                # Tick's own comment: a trusted bot, posted with the label (an unrelated one does not qualify)
                if (since and at and who.endswith("[bot]") and who != owner
                        and since - timedelta(seconds=30) <= at <= since + timedelta(seconds=120)):
                    body = c["body"]
                    break
        lines = (body or "").strip().splitlines()
        text = " ".join(lines[0].split())[:100] if lines else ""
        if not text:
            return "(no reason recorded)"
        return text.replace("@", "(at)").replace("<", "&lt;").replace(">", "&gt;")

    def pr_prefix(self, pr: dict, nxt: str) -> str:
        """State word for a tracked PR's next-step text (WR-5), from facts the decision already used."""
        n, head, st, labels = pr["number"], pr["head_sha"], self.state, self.labels[pr["number"]]
        latest = self.head_comment(pr)
        req = ts(latest["created_at"]) if latest and latest["body"].startswith("Changes requested:") else None
        sent_at = (st.get("fix_dispatched_at") or {}).get(str(n))
        sent_t = ts(sent_at)
        # an outstanding request: the label, or a request newer than the last fixer dispatch
        if "changes-requested" in labels or (req and (sent_t is None or req > sent_t)):
            return "changes requested"
        grace = self.cfg["claim_grace_minutes"]
        if n in self.run_target("fix") or (
                (st.get("fix_dispatched") or {}).get(str(n)) == self.content_head(n) and sent_t
                and (minutes(self.now, sent_at) or 0) <= grace):
            return "correction underway"
        if nxt in ("Architect approval", "Lead approval", "design review (gate)"):
            return "in review"
        if (nxt == "held (draft or needs label)" and self.pr_verdict.get(n) == "success" and not pr.get("draft")
                and labels & set(HOLD_LABELS) == {NO}):
            return "ready for the owner"
        return ""

    def owner_entry_lines(self) -> list[str]:
        found = [(prefix, e) for key, _, prefix in SURFACES if key in self.surface
                 for e in entries.owner_entries(self.surface[key])]
        lines = [f"- [{p}-{e['id']}]({e.get('url') or ''}) {e['kind']}{' (urgent)' if e.get('urgent') else ''}: "
                 f"{_md_text(e.get('text')) or '(no text)'}" for p, e in found[:5]]
        if len(found) > 5:
            lines.append(f"- {len(found) - 5} more owner entries on the inbox and assessment issues")
        return lines

    def surfaces_line(self) -> list[str]:
        if not surfaces_on(self.cfg):
            return []
        parts = []
        for key, cfg_key, _ in SURFACES:
            n = (self.cfg.get("surfaces") or {}).get(cfg_key)
            if self.scan.get(key) != "ok":
                why = str(self.scan.get(key) or "")
                why = why[len("failed: "):] if why.startswith("failed: ") else why
                parts.append(f"{key} #{n}: scan failed ({_md_text(why)})")
                continue
            st = self.surface[key]
            unparsed = st.get("unparsed_total", 0)
            parts.append(f"{key} #{n}: {len(st['open'])} open" + (f", {unparsed} unparsed" if unparsed else ""))
        return ["**Surfaces:** " + "; ".join(parts)]

    def board_md(self, paused: bool, hold: bool) -> str:
        st, cd = self.state, self.state.get("cooldown") or {}
        if paused:
            status = "PAUSED"
        elif cd.get("since"):
            status = f"COOLDOWN until {et_label(cd.get('until')) if cd.get('until') else 'unknown (probing)'}"
        elif hold:
            status = "BUDGET HOLD"
        else:
            status = "running"
        t = lambda n: safe_title((self.issues.get(n) or self.prs.get(n) or {}).get("title", ""))  # noqa: E731
        out = ["## Agents board", f"**Status:** {status}"]
        if "health_reads" in self.snap:
            out.append(health.board_line(st.get("health")))
        if self.limit_waiting:
            out.append(f"**Dispatch requests:** {self.limit_waiting} wait{'s' if self.limit_waiting == 1 else ''} "
                       "for the Claude limit")
        if self.flags_differ():
            out.append("**Merges paused:** merge_check.enabled and approval_role_marker differ; set both or neither.")
        out.append("### Needs the owner")
        owner = [n for n in sorted(self.issues) + sorted(self.prs) if NO in self.labels[n]]
        out += [f"- #{n} {t(n)}: {self.owner_reason(n)}" for n in owner[:5]]
        out += self.owner_entry_lines()
        out += ["- budget hold: raise the cap or wait"] if hold else []
        out += ["### Jobs in flight"] + [f"- {safe_title(r.get('display_title') or '?')} ({r.get('status')})"
                                         for r in self.flight[:4]]
        out.append("### Pull requests")
        for pr, _, _, _ in list(self.tracked())[:8]:
            n = pr["number"]
            nxt = self.pr_next.get(n, "wait")
            if nxt == "merge" and self.review_state(pr) == "changes requested":
                nxt = "changes requested, no merge"
            prefix = self.pr_prefix(pr, nxt)
            if prefix and not nxt.startswith(prefix):
                nxt = f"{prefix}: {nxt}"
            out.append(f"- #{n} {t(n)}: {self.pr_verdict.get(n)}; next: {nxt}")
        others_at = len(out)
        ready = sorted((n for n in self.issues if self.status(n) == "status/ready" and self.task(n)),
                       key=lambda n: (self.task(n).order, n))
        online = codex_online(self.snap.get("codex_line", ""), self.now, self.cfg)
        line = lambda n: (f"- #{n} {t(n)} ({self.task(n).effort})"  # noqa: E731
                          + (f": {self.ready_note[n]}" if n in self.ready_note else ""))
        waiting = [] if online else [n for n in ready if self.task(n).runner == "local"]
        ready = [n for n in ready if n not in waiting]
        out.append(f"### Ready: {len(ready)}")
        out += [line(n) for n in ready[:10]]
        if waiting:
            out.append(f"### Waiting for Codex: {len(waiting)}")
            out += [line(n) for n in waiting[:5]]
        queued = sorted((n for n in self.issues if self.status(n) == "status/queued"),
                        key=lambda n: ((self.task(n) or block.Block(paths=[])).order, n))
        out.append(f"### Queued: {len(queued)}")
        for n in queued[:5]:
            deps = [f"#{d}" for d in (self.task(n).depends if self.task(n) else []) if self.dep_state(d)[0] == "open"]
            out.append(f"- #{n} {t(n)}: " + (f"waits for {', '.join(deps)}" if deps else "release decision"))
        blocked = [n for n in sorted(self.issues) if self.status(n) == "status/blocked"]
        out += ["### Blocked"] + [f"- #{n} {t(n)}" for n in blocked[:5]]
        out.append("### Waiting for the Architect / lead")
        hist = st.get("architect_hist") or {}
        out += [f"- {who} #{i['number']} {safe_title(i['title'])}, since {et_label(i['since'])}"
                + self.seen_note(hist.get(item_key(i)))
                for who, lb in (("A", NA), ("L", NL)) for i in self.items(lb)][:8]
        out += ["### Design review waiting"] + [f"- #{i['number']} {safe_title(i['title'])}, since {et_label(i['since'])}"
                                               for i in self.items(ND)[:5]]
        week, arch = st.get("week") or {}, st.get("architect") or {}
        out += self.surfaces_line()
        out += self.shadow_line()
        out += [f"**Codex:** {'online' if online else 'offline'}",
                f"**This ET week:** {week.get('jobs', 0)} jobs, {week.get('tokens', 0):,} tokens "
                f"({week.get('tokens', 0) - week.get('cache_read', 0):,} new, {week.get('cache_read', 0):,} cache read, "
                f"{week.get('output', 0):,} output)" + cost_text(week),
                *self.since_lines(st),
                f"**Last Architect run:** {et_label(arch.get('last_run_at')) if arch.get('last_run_at') else 'never'}",
                *self.modes_line(), *self.lead_line()]
        active = sum(1 for n in self.issues if self.status(n) in STATUSES[:3])
        if active < self.cfg["queue_low"] or self.dispatchable < self.cfg["slots"]:
            out.append(f"**Queue low:** {self.dispatchable} of {self.cfg['slots']} slots can start; "
                       f"{active} tasks ready, queued or in progress")
        out.append("Last tick: see `last_tick` in the state below.")
        others = [f"- #{pr['number']} {t(pr['number'])}: {self.pr_verdict.get(pr['number'])}; {self.review_state(pr)}"
                  for pr in self.verdict_prs() if not self.pr_task(pr)[0]]
        room = 59 - len(out) - 1  # lines left after the header
        if others and room >= 1:
            shown = others if len(others) <= room else others[:room - 1] + [
                f"- {len(others) - room + 1} more pull requests not shown"]
            out[others_at:others_at] = ["### Other pull requests"] + shown
        return "\n".join(out[:59] + (["…"] if len(out) > 59 else []))

    def run(self):
        self.fold_ledger()
        self.fold_surfaces()
        self.fold_shadow()
        self.verdicts()
        paused = "agents/paused" in self.labels[self.board]
        hold = self.budget_hold()
        self.dispatchable = self.count_dispatchable()
        self.serve_requests(paused, hold)  # WH5 (0037 §7): the Architect's dispatch requests come first
        if not paused:
            self.cooldown()
            cool = self.in_cooldown()
            can = not cool and not hold
            self.unblock()
            self.stuck()
            self.lead_seen_run()  # before prs_rule: routing reads lead_live() (W2c)
            self.prs_rule(can)
            if not cool:
                self.in_progress()
            self.builds(hold, not cool)
            starved = (self.free_slots() > 0 and not self.runs("build") and not self.runs("fix")
                       and self.dispatched == 0 and "pending" not in self.pr_verdict.values())
            self.lead_wake(hold)
            self.architect_modes(hold, cool)  # WH3: urgent and full-review runs, before the ordinary wake
            self.architect_wake(hold, starved)
            if not cool and not hold:
                self.reviewer_wake()
                self.review_wake()
            self.queue_flag()
            self.owner_rule(hold)
        self.workflow_wake(paused or hold or self.in_cooldown())  # WH4: before health_pass, which sees its dispatch
        if "health_reads" in self.snap:  # load_snapshot always reads for health; a hand-made snapshot may not
            self.health_pass(paused, hold)
        # Per-PR records of closed PRs: dropped, or the state outgrows the board body (65536 characters)
        # and every later board write fails, losing probe, fixer and day records each tick.
        for key in ("fix_dispatched", "fix_dispatched_at", "merge_failures", "unrelated_seen",
                    "merge_main", "content_head"):
            if isinstance(self.state.get(key), dict):
                self.state[key] = {k: v for k, v in self.state[key].items() if k.isdigit() and int(k) in self.prs}
        md = self.board_md(paused, hold)
        old = {k: v for k, v in self.old_state.items() if k != "last_tick"}
        new = {k: v for k, v in self.state.items() if k != "last_tick"}
        if (old != new or md != human_part(self.snap["board"]["body"])
                or age(self.now, self.old_state.get("last_tick"), 1e9) >= 30):
            self.state["last_tick"] = self.nowiso
        return self.actions, md, self.state


def decide(snapshot: dict, cfg: dict, now: datetime) -> tuple[list[dict], str, dict]:
    """Pure: the actions, the board's human markdown and the new board state."""
    return _Decider(snapshot, cfg, now).run()


# ---------- network: snapshot ----------

def _review_evidence(gh, n: int, events: list[dict], head: str, pushed: str | None) -> dict:
    """Trusted comments and reviews of an open PR, and when its current head arrived (WR-4)."""
    since = pushed or ""
    comments = []
    for ev in events:
        if ev.get("event") == "head_ref_force_pushed" and ev.get("commit_id") == head:
            since = max(since, ev.get("created_at") or "")
        elif ev.get("event") == "commented":
            who = (ev.get("user") or ev.get("actor") or {}).get("login", "")
            if ghmod.is_trusted(who):
                comments.append({"id": ev.get("id"), "author": who, "body": ev.get("body") or "",
                                 "created_at": ev.get("created_at")})
    reviews = [{"id": r.get("id"), "state": r.get("state"), "author": (r.get("user") or {}).get("login", ""),
                "submitted_at": r.get("submitted_at"), "commit_id": r.get("commit_id"), "body": r.get("body") or ""}
               for r in gh.get_all(f"/repos/{{repo}}/pulls/{n}/reviews")
               if ghmod.is_trusted((r.get("user") or {}).get("login", ""))]
    return {"head_since": since, "comments": comments, "reviews": reviews}


def _timeline(gh, n: int, events: list[dict] | None = None) -> tuple[dict, list[dict], dict | None, str | None]:
    """(label -> last labeled time, comments, last comment, actor of the last status/ready label)."""
    since, comments, ready_actor = {}, [], None
    for ev in (gh.get_all(f"/repos/{{repo}}/issues/{n}/timeline") if events is None else events):
        if ev.get("event") == "labeled":
            name = (ev.get("label") or {}).get("name", "")
            since[name] = ev.get("created_at")
            if name == "status/ready":
                ready_actor = (ev.get("actor") or {}).get("login")
        elif ev.get("event") == "commented":
            who = (ev.get("user") or ev.get("actor") or {}).get("login", "")
            comments.append({"id": ev.get("id"), "author": who, "body": ev.get("body") or "",
                             "created_at": ev.get("created_at"), "performed_via_github_app": app_slug(ev)})
    last = {"author": comments[-1]["author"], "created_at": comments[-1]["created_at"],
            "performed_via_github_app": comments[-1]["performed_via_github_app"]} if comments else None
    trusted = [c for c in comments if ghmod.is_trusted(c["author"])]
    return since, trusted, last, ready_actor


def _read_requested(gh, st: dict, issues: list[dict]) -> None:
    """WH5: a builder dispatch request may name a queued task, whose comments (its claims) are not read otherwise."""
    pending = st.get("dispatch_requests")
    wanted = {r.get("number") for r in pending if isinstance(r, dict) and r.get("role") == "builder"} \
        if isinstance(pending, list) else set()
    for issue in issues:
        if issue["number"] in wanted and not issue["comments_loaded"]:
            issue["label_since"], issue["comments"], issue["last_comment"], issue["ready_actor"] = _timeline(gh, issue["number"])
            issue["comments_loaded"] = True


# The newest label events of the health issue, newest last (GraphQL `last:`; the REST event lists start at the
# oldest, so a read of them grows with the issue's history). publish.py uses GraphQL the same way.
URGENT_EVENTS = 100
URGENT_QUERY = ("query($owner: String!, $name: String!, $number: Int!) { repository(owner: $owner, name: $name) { "
                f"issue(number: $number) {{ timelineItems(last: {URGENT_EVENTS}, itemTypes: [LABELED_EVENT]) {{ "
                "nodes { ... on LabeledEvent { createdAt label { name } actor { __typename login } } } } } } }")


def _dig(obj, *keys):
    for k in keys:
        obj = obj.get(k) if isinstance(obj, dict) else None
    return obj


def _urgent_event(n: int, answer) -> dict:
    """Pure. {"number", "at", "actor"} of the newest `labeled urgent-architect` among the answer's label events, or
    {"number", "error"}: a malformed answer, a malformed event, or the label's event not among the newest."""
    nodes = _dig(answer, "data", "repository", "issue", "timelineItems", "nodes")
    if not isinstance(nodes, list):
        errs = _dig(answer, "errors") if isinstance(answer, dict) else None
        kind = _dig(errs[0], "type") if isinstance(errs, list) and errs else None
        return {"number": n, "error": f"malformed answer{f' ({kind})' if isinstance(kind, str) else ''}"[:80]}
    found = None
    for ev in nodes:
        name, at, actor = _dig(ev, "label", "name"), _dig(ev, "createdAt"), _dig(ev, "actor")
        if not isinstance(name, str) or not ts(at) or not (actor is None or isinstance(actor, dict)):
            return {"number": n, "error": "malformed label event"}
        if name == URGENT_LABEL:
            login = actor.get("login") if actor else None
            login = login if isinstance(login, str) else None
            if login and actor.get("__typename") == "Bot" and not login.endswith("[bot]"):
                login += "[bot]"  # GraphQL names an App `slug`; REST and the trusted list say `slug[bot]`
            found = {"number": n, "at": at, "actor": login}
    return found or {"number": n, "error": f"the label's event is not among the newest {URGENT_EVENTS} label events"}


def _urgent_read(gh, cfg: dict, issues: list[dict]) -> dict | None:
    """WH3: who added `urgent-architect` to the health issue last, and when; None without the label. One request,
    the newest label events only. Anything else is {"number", "error"}, never an exception: an unknown read, so no
    urgent run this pass and a board note."""
    n = architect_apply.health_issue(cfg)
    if not any(isinstance(i, dict) and i.get("number") == n and URGENT_LABEL in (i.get("labels") or [])
               for i in issues):
        return None
    try:
        owner, _, name = str(getattr(gh, "repo", "") or "").partition("/")
        answer = gh.post("/graphql", {"query": URGENT_QUERY, "variables": {"owner": owner, "name": name, "number": n}})
        return _urgent_event(n, answer)
    except Exception as e:  # noqa: BLE001 - a failed read is unknown; it never fails the Tick pass
        return {"number": n, "error": f"HTTP {e.status}" if isinstance(e, ghmod.GitHubError) else type(e).__name__}


def _closer(gh, number: int) -> str:
    """Who closed the issue. The issues list does not carry `closed_by`; the single-issue GET does."""
    info = gh.get(f"/repos/{{repo}}/issues/{number}")
    return ((info.get("closed_by") or {}).get("login")) or ""


def _owner_closed(gh, since: str, owner: str | None = None) -> list[dict]:
    """Closed `owner-decides` / `needs/owner` issues since `since`. With `owner` (owner_answers.enabled),
    each record also carries its last `closed` event (actor, time, app) and the owner-login comments."""
    out, seen = [], set()
    for lb in ("owner-decides", "needs/owner"):
        for raw in gh.get_all("/repos/{repo}/issues", state="closed", labels=lb, since=since):
            if "pull_request" in raw or not raw.get("closed_at") or raw["number"] in seen:
                continue
            seen.add(raw["number"])
            rec = {"number": raw["number"], "closed_at": raw["closed_at"], "closed_by": _closer(gh, raw["number"])}
            if owner:
                rec.update(close_actor=None, close_at=None, performed_via_github_app=None, comments=[])
                for ev in gh.get_all(f"/repos/{{repo}}/issues/{raw['number']}/timeline"):
                    if ev.get("event") == "closed":
                        rec.update(close_actor=(ev.get("actor") or {}).get("login"), close_at=ev.get("created_at"),
                                   performed_via_github_app=app_slug(ev))
                    elif ev.get("event") == "commented":
                        who = (ev.get("user") or ev.get("actor") or {}).get("login", "")
                        if who.lower() == owner.lower():
                            rec["comments"].append({"author": who, "body": ev.get("body") or "",
                                                    "created_at": ev.get("created_at"),
                                                    "performed_via_github_app": app_slug(ev)})
            out.append(rec)
    return out


MAX_CHANGED_FILES = 3000  # GitHub's own cap for the pull request files list


def _changed_paths(gh, number: int, sha: str, info) -> list[str] | None:
    """File names changed by the PR at `sha`, or None when they cannot be trusted: unreadable, malformed,
    truncated (fewer files than `changed_files`, or over the bound), or the head moved while reading.
    A confirmed empty list is a known result."""
    def head_state(d):
        if not isinstance(d, dict) or not isinstance((d.get("head") or {}).get("sha"), str):
            return None
        n = d.get("changed_files")
        return (d["head"]["sha"], n) if isinstance(n, int) and not isinstance(n, bool) and n >= 0 else None
    before = head_state(info)
    if before is None or before[0] != sha or before[1] > MAX_CHANGED_FILES:
        return None
    try:
        files = gh.get_all(f"/repos/{{repo}}/pulls/{number}/files", max_items=MAX_CHANGED_FILES)
        if head_state(gh.get(f"/repos/{{repo}}/pulls/{number}")) != before:
            return None
    except ghmod.GitHubError:
        return None
    if (not isinstance(files, list) or len(files) != before[1]
            or not all(isinstance(f, dict) and isinstance(f.get("filename"), str) for f in files)):
        return None
    paths = [f["filename"] for f in files]
    for f in files:  # a rename also touches the old path
        if isinstance(f.get("previous_filename"), str):
            paths.append(f["previous_filename"])
    return paths


def load_snapshot(gh, cfg: dict, now: datetime) -> dict:
    board_n, codex_n = cfg["board_issue"], cfg["codex_issue"]
    special = {board_n, cfg["ledger_issue"], codex_n}
    board = gh.get(f"/repos/{{repo}}/issues/{board_n}")
    st = read_state(board.get("body") or "")
    codex = gh.get(f"/repos/{{repo}}/issues/{codex_n}")
    board_comments = [{"author": c["user"]["login"], "body": c.get("body") or "", "created_at": c["created_at"]}
                      for c in gh.get_all(f"/repos/{{repo}}/issues/{board_n}/comments", since=iso(now - timedelta(hours=6)))
                      if ghmod.is_trusted(c["user"]["login"])]
    # Runs in flight first: a build that finishes and opens its PR while the lists below load must be seen
    # as a PR, not missed as both a finished run and an absent PR.
    flight = []
    for wf in (BUILD_WF, ARCH_WF):
        for r in gh.get(f"/repos/{{repo}}/actions/workflows/{wf}/runs", per_page=100).get("workflow_runs", []):
            if r.get("status") in IN_FLIGHT:
                flight.append({"workflow": wf, "display_title": r.get("display_title") or "",
                               "status": r["status"], "created_at": r.get("created_at"), "id": r.get("id")})
    names = lambda obj: [lb["name"] for lb in obj.get("labels", [])]  # noqa: E731
    issues = []
    for raw in gh.get_all("/repos/{repo}/issues", state="open"):
        if "pull_request" in raw or raw["number"] in special:
            continue
        labels = names(raw)
        issue = {"number": raw["number"], "title": raw["title"], "body": raw.get("body") or "", "labels": labels,
                 "author": raw["user"]["login"], "updated_at": raw["updated_at"],
                 "created_at": raw.get("created_at"), "comments": [], "label_since": {}, "last_comment": None, "ready_actor": None, "comments_loaded": False}
        if ("status/ready" in labels or "status/in-progress" in labels or "owner-decides" in labels
                or any(lb.startswith("needs/") for lb in labels)):
            issue["label_since"], issue["comments"], issue["last_comment"], issue["ready_actor"] = _timeline(gh, raw["number"])
            issue["comments_loaded"] = True
        issues.append(issue)
    prs = []
    for raw in gh.get_all("/repos/{repo}/pulls", state="open"):
        labels, author, ref = names(raw), raw["user"]["login"], raw["head"]["ref"]
        m = _CLOSES.search(raw.get("body") or "")
        pr = {"number": raw["number"], "title": raw["title"], "body": raw.get("body") or "", "labels": labels,
              "author": author, "head_ref": ref, "head_sha": raw["head"]["sha"], "draft": raw.get("draft", False),
              "same_repo": ((raw["head"].get("repo") or {}).get("full_name") or "").lower() == gh.repo.lower(),
              "updated_at": raw["updated_at"], "task_issue": int(m.group(1)) if m else None,
              "comments": [], "label_since": {}, "last_comment": None, "runs": [], "head_pushed_at": None,
              "verdict": None, "mergeable_state": None, "approval_carry": None, "changed_paths": None,
              "content_carry": None}
        tracked = ghmod.is_trusted(author) and pr["same_repo"] and ref.startswith(("task/", "architect/", "lead/"))
        verdict_only = ghmod.is_trusted(author) and pr["same_repo"] and not tracked
        events = list(gh.get_all(f"/repos/{{repo}}/issues/{raw['number']}/timeline")) if (tracked or verdict_only) else None
        if tracked or any(lb.startswith("needs/") for lb in labels):
            pr["label_since"], pr["comments"], pr["last_comment"], _ = _timeline(gh, raw["number"], events)
        if tracked or verdict_only:
            sha = pr["head_sha"]
            info = gh.get(f"/repos/{{repo}}/pulls/{raw['number']}")
            pr["mergeable_state"] = info.get("mergeable_state")
            pr["runs"] = [{k: r.get(k) for k in ("id", "name", "status", "conclusion", "run_attempt", "created_at",
                                                 "html_url", "event")}
                          for r in gh.get_all("/repos/{repo}/actions/runs", head_sha=sha)]
            pr["head_pushed_at"] = gh.get(f"/repos/{{repo}}/git/commits/{sha}")["committer"]["date"]
            pr["changed_paths"] = _changed_paths(gh, raw["number"], sha, info)
            pr["review_evidence"] = _review_evidence(gh, raw["number"], events, sha, pr["head_pushed_at"])
            status = gh.get(f"/repos/{{repo}}/commits/{sha}/status")
            cur = next((s for s in status.get("statuses", []) if s.get("context") == "lab/verdict"), None)
            pr["verdict"] = {"state": cur["state"], "description": cur.get("description"),
                             "since": cur.get("updated_at") or cur.get("created_at")} if cur else None
            appr = [c for c in pr["comments"] if _APPROVAL.match(c["body"])]
            if appr and "architect-approved" in labels:
                sha7 = _APPROVAL.match(max(appr, key=lambda c: c["created_at"])["body"]).group(1)
                if not sha.startswith(sha7):
                    try:
                        pr["approval_carry"] = approval_carries(gh.get(f"/repos/{{repo}}/compare/{sha7}...{sha}"), sha, sha7)
                    except ghmod.GitHubError as e:
                        if e.status not in (404, 422):
                            raise
                        pr["approval_carry"] = False
            # 0040 section 3 step 5: one compare per new head, from the content head, only when the head moved.
            rec = (st.get("content_head") or {}).get(str(raw["number"]))
            if isinstance(rec, dict) and rec.get("seen") != sha and isinstance(rec.get("head"), str) \
                    and rec["head"] != sha:
                try:
                    pr["content_carry"] = approval_carries(
                        gh.get(f"/repos/{{repo}}/compare/{rec['head']}...{sha}"), sha, rec["head"])
                except Exception:  # never raises: an API error is no carry
                    pr["content_carry"] = False
        prs.append(pr)
    main = _main_facts(gh, prs)
    # WH1 (#1382): main's head and each red run's failing job and first error line; never raises.
    reads = health.read(gh, cfg, prs, main.get("main"), (st.get("health") or {}).get("red_cache")
                        if isinstance(st.get("health"), dict) else None, now)
    # A reset (`Released: reset`) on the task of an open tracked PR must be seen whatever the issue's status.
    for pr in prs:
        issue = next((i for i in issues if i["number"] == pr["task_issue"]), None)
        if (issue and not issue["comments_loaded"] and ghmod.is_trusted(pr["author"]) and pr["same_repo"]
                and pr["head_ref"].startswith("task/")):
            issue["label_since"], issue["comments"], issue["last_comment"], issue["ready_actor"] = _timeline(gh, issue["number"])
            issue["comments_loaded"] = True
    _read_requested(gh, st, issues)
    urgent = _urgent_read(gh, cfg, issues)
    open_numbers = {i["number"] for i in issues} | {p["number"] for p in prs} | special
    deps = {}
    for issue in issues:
        b, _ = block.parse_block(issue["body"])
        for d in (b.depends if b else []):
            if d not in open_numbers and str(d) not in deps:
                try:
                    info = gh.get(f"/repos/{{repo}}/issues/{d}")
                    deps[str(d)] = {"state": info["state"], "state_reason": info.get("state_reason")}
                except ghmod.GitHubError as e:
                    if e.status not in (404, 410):
                        raise
                    deps[str(d)] = {"state": "missing", "state_reason": None}
    owner_closed = []
    if (st.get("flags") or {}).get("queue_exhausted") and os.environ.get("OWNER_LOGIN"):
        owner_closed = _owner_closed(gh, st.get("queue_exhausted_since") or iso(now - timedelta(days=1)),
                                     os.environ["OWNER_LOGIN"] if owner_answers_on(cfg) else None)
    last_tick = ts(st.get("last_tick"))
    # A usage period not yet backfilled needs the whole ledger once (same periods as fold_ledger).
    saved = {**(st.get("checkpoints") or {}), None: st.get("since") or {}}
    backfill = any((saved.get(name) or {}).get("start") != when
                   or (name and meter_scan_due(saved[name])) for name, when in usage_periods(cfg)) \
        or archive_due(cfg, st, now)
    lines = ledger.read(gh, iso(last_tick - timedelta(hours=6)) if last_tick and not backfill else None)
    extra = {"surfaces": _read_surfaces(gh, cfg, st)} if surfaces_on(cfg) else {}
    return {**extra, **main, "owner_login": os.environ.get("OWNER_LOGIN", ""), "trusted_logins": sorted(ghmod.trusted_logins()),
            "board": {"number": board_n, "body": board.get("body") or "", "labels": names(board)},
            "board_comments": board_comments, "owner_closed": owner_closed, "codex_line": ((codex.get("body") or "").splitlines() or [""])[0],
            "issues": issues, "prs": prs, "deps": deps, "runs_in_flight": flight, "ledger": lines,
            "health_reads": reads, **({"urgent_label": urgent} if urgent else {})}


def _own_latest(runs: list[dict]) -> dict[str, dict]:
    """TICK-EV (A254 follow-up): latest run per workflow, counting only runs the head's own code produced
    (event pull_request, push or workflow_dispatch). Foreign runs (a `pull_request_target` wake that ends
    `startup_failure`) are never red evidence. verdict.compute does not use this."""
    return verdict.latest_runs([r for r in runs if r.get("event") in OWN_EVENTS])


def _main_facts(gh, prs: list[dict]) -> dict:
    """W3e (#1338): for task PRs with a red check, main's head (sha, date), the latest completed run per workflow
    on main, and each such PR's `behind_by`. Nothing is read (and {} returned) when no task PR is red."""
    red = [p for p in prs if p["head_ref"].startswith("task/") and p["runs"] and any(
        r.get("status") == "completed" and r.get("conclusion") in verdict.RED
        for r in _own_latest(p["runs"]).values())]
    if not red:
        return {}
    head = gh.get("/repos/{repo}/commits/main")
    main = {"sha": head.get("sha"), "date": ((head.get("commit") or {}).get("committer") or {}).get("date")}
    main_runs: dict[str, dict] = {}
    for r in gh.get("/repos/{repo}/actions/runs", branch="main", status="completed",
                    per_page=100).get("workflow_runs", []):
        if r.get("event") == "pull_request":
            continue
        name = r.get("name") or ""
        if name not in main_runs or (r.get("created_at") or "") > (main_runs[name].get("created_at") or ""):
            main_runs[name] = {k: r.get(k) for k in ("id", "name", "conclusion", "created_at", "html_url")}
    for p in red:
        if not main["sha"]:
            break
        try:
            p["behind_by"] = gh.get(f"/repos/{{repo}}/compare/{main['sha']}...{p['head_sha']}").get("behind_by")
        except ghmod.GitHubError as e:
            if e.status not in (404, 422):
                raise
    return {"main": main, "main_runs": main_runs}


def _read_surfaces(gh, cfg: dict, st: dict) -> dict:
    """The comments of each surface issue newer than its cursor, and its body. A failed read is recorded
    as `failed: HTTP <status>` and reads nothing; decide then keeps the previous state."""
    scfg, saved, out = cfg.get("surfaces") or {}, st.get("surfaces") or {}, {}
    for key, cfg_key, prefix in SURFACES:
        n = scfg.get(cfg_key)
        rec = {"number": n, "prefix": prefix, "comments": [], "body": None, "scan": "ok"}
        since = entries.since_param(load_surface(saved.get(key)))
        try:
            rec["comments"] = [{"id": c["id"], "user": {"login": (c.get("user") or {}).get("login")},
                                "body": c.get("body") or "", "created_at": c.get("created_at"),
                                "html_url": c.get("html_url")}
                               for c in gh.get_all(f"/repos/{{repo}}/issues/{n}/comments",
                                                   **({"since": since} if since else {}))]
            rec["body"] = gh.get(f"/repos/{{repo}}/issues/{n}").get("body") or ""
        except ghmod.GitHubError as e:
            rec.update(comments=[], body=None,
                       scan="failed: read truncated" if isinstance(e, ghmod.TruncatedRead) else f"failed: HTTP {e.status}")
        out[key] = rec
    return out


# ---------- network: apply ----------

def _compact(a: dict) -> dict:
    out = {"op": a["op"]}
    for k in ("number", "pr", "label", "labels", "to", "state", "run_id", "workflow", "text"):
        if k in a:
            out[k] = a[k]
    for k in ("issue", "mode", "role", "reason", "model"):
        if k in a.get("inputs", {}):
            out[k] = a["inputs"][k]
    for k, v in (a.get("why") or {}).items():  # A281: why a Lead run started, for the window report
        out[k] = v
    return out


def apply_one(gh, a: dict, cfg: dict) -> None:
    op, repo = a["op"], "/repos/{repo}"
    if op == "add_labels":
        gh.post(f"{repo}/issues/{a['number']}/labels", {"labels": a["labels"]})
    elif op == "remove_label":
        try:
            gh.delete(f"{repo}/issues/{a['number']}/labels/{urllib.parse.quote(a['label'], safe='')}")
        except ghmod.GitHubError as e:
            if e.status != 404:
                raise
    elif op == "swap_status":
        for lb in gh.get(f"{repo}/issues/{a['number']}/labels"):
            if lb["name"].startswith("status/") and lb["name"] != a["to"]:
                apply_one(gh, {"op": "remove_label", "number": a["number"], "label": lb["name"]}, cfg)
        gh.post(f"{repo}/issues/{a['number']}/labels", {"labels": [a["to"]]})
    elif op == "comment":
        gh.post(f"{repo}/issues/{a['number']}/comments", {"body": a["body"]})
    elif op == "set_status":
        body = {"state": a["state"], "description": a["description"], "context": "lab/verdict"}
        if a.get("target_url"):
            body["target_url"] = a["target_url"]
        gh.post(f"{repo}/statuses/{a['sha']}", body)
    elif op == "update_branch":
        gh.put(f"{repo}/pulls/{a['pr']}/update-branch", {"expected_head_sha": a["expected_head_sha"]})
    elif op == "merge":
        gh.put(f"{repo}/pulls/{a['pr']}/merge", {"sha": a["sha"], "merge_method": cfg.get("merge_method", "squash"),
                                                 "commit_title": a["title"]})
    elif op == "rerun_failed":
        gh.post(f"{repo}/actions/runs/{a['run_id']}/rerun-failed-jobs")
    elif op == "dispatch":
        gh.post(f"{repo}/actions/workflows/{a['workflow']}/dispatches", {"ref": "main", "inputs": a["inputs"]})
    elif op == "board":
        gh.patch(f"{repo}/issues/{cfg['board_issue']}", {"body": a["body"]})
    elif op == "issue_body":
        gh.patch(f"{repo}/issues/{a['number']}", {"body": a["body"]})
    elif op != "note":
        raise ValueError(f"unknown op {op}")


def expected_conflict(a: dict, err: str | None) -> bool:
    """An `update_branch` that GitHub refused with HTTP 422 because main conflicts with the branch. The
    recovery in write_board (a fixer next tick) handles it, so it is a diagnostic, not a failed run."""
    return bool(err) and a.get("op") == "update_branch" and "HTTP 422" in err and "merge conflict" in err.lower()


def apply(gh, actions: list[dict], cfg: dict | None = None) -> list[tuple[dict, str | None]]:
    """Run the actions in order; a failure is recorded and the rest continue. Returns (action, error)."""
    cfg = cfg or block.load_config()
    results, prev_ok = [], True
    for a in actions:
        if a.get("needs_prev") and not prev_ok:
            err = "skipped: the action before it failed"
        else:
            try:
                apply_one(gh, a, cfg)
                err = None
            except (ghmod.GitHubError, ValueError, OSError) as e:
                err = str(e)[:300]
        prev_ok = err is None
        results.append((a, err))
    errors = [{**_compact(a), "error": e} for a, e in results if e]
    for e in errors:
        summary(f"- action failed: `{json.dumps(e)}`")
    if any(a["op"] != "board" for a in actions):
        line = {"t": iso(datetime.now(timezone.utc)), "kind": "tick", "run": os.environ.get("GITHUB_RUN_ID") or None,
                "ops": [_compact(a) for a in actions if a["op"] != "board"]}
        if errors:
            line["error"] = errors
        try:
            ledger.append(gh, line)
        except ghmod.GitHubError as e:
            summary(f"- ledger append failed: HTTP {e.status}")
            results.append(({"op": "ledger"}, str(e)[:300]))
    return results


# Board-state fields other jobs (architect_apply.py) write; a concurrent change there wins.
_EXTERNAL = [("flags",)] + [(who, k) for who in ("architect", "reviewer", "review", "workflow")
                            for k in ("last_run_at", "seen", "missed", "dispatched_at")]


def _get(d: dict, path: tuple):
    for k in path:
        d = d.get(k) if isinstance(d, dict) else None
    return d


def merge_external(old: dict, fresh: dict, new: dict) -> dict:
    # Sightings an Architect run wrote while Tick ran: per key, so Tick's own sightings and pruning stay.
    fh, oh = fresh.get("architect_hist") or {}, old.get("architect_hist") or {}
    if fh != oh:
        merged = new.setdefault("architect_hist", {})
        for k, e in fh.items():
            if e != oh.get(k):
                merged[k] = e
    for path in _EXTERNAL:
        if _get(fresh, path) != _get(old, path):
            target = new
            for k in path[:-1]:
                target = target.setdefault(k, {})
            target[path[-1]] = _get(fresh, path)
    merge_requests(old, fresh, new)
    return new


def merge_requests(old: dict, fresh: dict, new: dict) -> None:
    """WH5: dispatch requests architect_apply.py added while Tick ran are kept; those Tick served or dropped are not
    brought back."""
    listed = lambda st: [r for r in st.get("dispatch_requests") or [] if isinstance(r, dict)] \
        if isinstance(st.get("dispatch_requests"), list) else []  # noqa: E731
    known = {r.get("id") for r in listed(old)}
    added = [r for r in listed(fresh) if r.get("id") not in known]
    if added:
        mine = new.setdefault("dispatch_requests", [])
        ids = {r.get("id") for r in mine if isinstance(r, dict)}
        mine.extend(r for r in added if r.get("id") not in ids)


def write_board(gh, cfg: dict, snap: dict, md: str, new_state: dict, results) -> str | None:
    retry = reconcile_dispatches(gh, cfg, new_state, results)
    if retry:
        md += "\n### Dispatch failed, retry next tick\n" + "\n".join(retry)
    for a, err in results:
        key = str(a.get("pr"))
        if a["op"] == "merge":
            fails = new_state.setdefault("merge_failures", {})
            if err:
                fails[key] = fails.get(key, 0) + 1
            else:
                fails.pop(key, None)
        elif a["op"] == "update_branch" and err:
            new_state["updating"] = {}
            if (new_state.get("merge_main") or {}).pop(key, None) is not None:
                # A `Merge main:` update that failed (a conflict): the next tick sends a fixer.
                (new_state.get("fix_dispatched") or {}).pop(key, None)
    fresh = gh.get(f"/repos/{{repo}}/issues/{cfg['board_issue']}").get("body") or ""
    merge_external(read_state(snap["board"]["body"]), read_state(fresh), new_state)
    body = render_body(md, new_state)
    if body == fresh:
        return None
    return apply(gh, [{"op": "board", "body": body}], cfg)[0][1]


# ---------- doctor, summary, main ----------

def summary(text: str) -> None:
    path = os.environ.get("GITHUB_STEP_SUMMARY")
    if path:
        with open(path, "a", encoding="utf-8") as f:
            f.write(text + "\n")


def doctor(gh, cfg: dict, write: bool, has_claude_token: bool) -> int:
    checks: list[tuple[bool | None, str]] = []

    def check(name: str, fn):
        try:
            checks.append((fn() is not False, name))
        except ghmod.GitHubError as e:
            checks.append((False, f"{name}: HTTP {e.status}"))

    check("token works (GET repo)", lambda: bool(gh.get("/repos/{repo}").get("full_name")))
    checks.append((bool(os.environ.get("OWNER_LOGIN")) and bool(os.environ.get("APP_SLUG")), "OWNER_LOGIN and APP_SLUG set"))
    check("read issues", lambda: gh.get("/repos/{repo}/issues", per_page=1) is not None)
    check("read pull requests", lambda: gh.get("/repos/{repo}/pulls", per_page=1) is not None)
    check("read Actions runs", lambda: gh.get("/repos/{repo}/actions/runs", per_page=1) is not None)
    check("read commit statuses", lambda: gh.get("/repos/{repo}/commits/main/status") is not None)
    for label, n in (("board", cfg["board_issue"]), ("ledger", cfg["ledger_issue"]), ("codex", cfg["codex_issue"])):
        def issue_ok(n=n):
            i = gh.get(f"/repos/{{repo}}/issues/{n}")
            return i["state"] == "open" and ghmod.is_trusted(i["user"]["login"])
        check(f"{label} issue #{n} open and authored by a trusted login", issue_ok)
    try:
        paused = "agents/paused" in [lb["name"] for lb in gh.get(f"/repos/{{repo}}/issues/{cfg['board_issue']}")["labels"]]
        checks.append((None, f"agents/paused is {'ON' if paused else 'off'}"))
    except ghmod.GitHubError as e:
        checks.append((False, f"board labels: HTTP {e.status}"))
    for wf in (BUILD_WF, ARCH_WF):
        check(f"{wf} on main", lambda wf=wf: bool(gh.get(f"/repos/{{repo}}/contents/.github/workflows/{wf}", ref="main")))
    settings_lines: list[str] = []
    doctor_settings.run_checks(gh, cfg["doctor_expect"], out=settings_lines.append)
    for line in settings_lines:
        checks.append((None if "UNKNOWN: needs an admin read" in line else not line.startswith("FAIL"), line))
    if write:
        def write_check():
            c = gh.post(f"/repos/{{repo}}/issues/{cfg['ledger_issue']}/comments", {"body": "doctor write check (deleted)"})
            gh.delete(f"/repos/{{repo}}/issues/comments/{c['id']}")
        check("write check (post and delete a ledger comment)", write_check)
    checks.append((has_claude_token, "Claude token secret present"))
    lines = ["### Tick doctor"] + [f"{'ℹ️' if ok is None else '✅' if ok else '❌'} {name}" for ok, name in checks]
    print("\n".join(lines))
    summary("\n".join(lines))
    return 1 if any(ok is False for ok, _ in checks) else 0


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description="Tick: read GitHub, decide, act (proposal 0027).")
    p.add_argument("--mode", choices=("run", "dry-run", "doctor"), default="dry-run")
    p.add_argument("--no-write", action="store_true", help="doctor: skip the write check")
    p.add_argument("--has-claude-token", choices=("true", "false"), default="false",
                   help="doctor: whether the workflow sees the Claude token secret")
    args = p.parse_args(argv)
    cfg = block.load_config()
    gh = ghmod.GitHub()
    if args.mode == "doctor":
        return doctor(gh, cfg, not args.no_write, args.has_claude_token == "true")
    now = datetime.now(timezone.utc)
    snap = load_snapshot(gh, cfg, now)
    shadow = shadow_read(gh, cfg, snap, now, int(os.environ.get("GITHUB_RUN_NUMBER") or 0))
    if shadow is not None:
        snap["shadow"] = shadow
        for line in shadow["lines"]:
            print(f"Shadow: {line}")
    actions, md, new_state = decide(snap, cfg, now)
    if args.mode == "dry-run":
        out = json.dumps(actions, indent=1) + "\n\n" + md
        print(out)
        summary("### Tick dry run\n```json\n" + json.dumps(actions, indent=1) + "\n```\n\n" + md)
        return 0
    results = apply(gh, actions, cfg)
    board_err = write_board(gh, cfg, snap, md, new_state, results)
    failed = [e for a, e in results if e and not expected_conflict(a, e)] + ([board_err] if board_err else [])
    summary(f"Tick: {len(actions)} actions, {len(failed)} failed.")
    print(f"Tick: {len(actions)} actions, {len(failed)} failed.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
