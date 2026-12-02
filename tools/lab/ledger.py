# SPDX-License-Identifier: GPL-3.0-only
"""The ledger: one JSON line per comment on the ledger issue."""
import hashlib
import json
import os
import re

import block
from gh import is_trusted

LEDGER_MAX = 20_000
_LINE = re.compile(r"```json\s*\n(.*?)\n\s*```", re.S)


def _issue() -> int:
    return int(block.load_config()["ledger_issue"])


def dispatched_by(env=None, default: str = "tick") -> str | None:
    """Who started this run, from the Actions environment: schedule, workflow_dispatch:<actor>, or `default`
    for any other event (Tick's own event-driven runs). None outside Actions (no GITHUB_EVENT_NAME)."""
    env = os.environ if env is None else env
    event = env.get("GITHUB_EVENT_NAME") or ""
    if not event:
        return None
    if event == "schedule":
        return "schedule"
    if event == "workflow_dispatch":
        return f"workflow_dispatch:{env.get('GITHUB_ACTOR') or '?'}"
    return default


ATTEMPT_ROLES = ("build", "fix", "builder", "fixer")
USAGE_FIELDS = ("tokens",)


def reported_number(value):
    """A reported usage number (zero counts), or None for missing, null, bool or non-numeric values."""
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return None
    return value


def sum_reported(values):
    """Sum the reported numbers only. None when nothing was reported, so it never reads as a measured 0."""
    nums = [n for n in map(reported_number, values) if n is not None]
    return sum(nums) if nums else None


def _usage_value(value):
    """Keep the shape: a number stays a number, a dict keeps its keys with each value a number or null."""
    if isinstance(value, dict):
        return {k: reported_number(v) for k, v in value.items()}
    return reported_number(value)


def normalize_usage(line: dict, fields=USAGE_FIELDS) -> dict:
    """Copy of `line` where each usage field is a reported number, a dict of reported numbers/nulls,
    or an explicit null (never a silent 0)."""
    return {**line, **{f: _usage_value(line.get(f)) for f in fields}}


def _fallback_id(line: dict) -> str:
    """Stable ID for a record without a run ID, from the saved record (not the env, not the post time)."""
    body = {k: v for k, v in line.items() if k not in ("v", "event_id", "dispatched_by") and not k.startswith("_")}
    text = json.dumps(body, sort_keys=True, separators=(",", ":"), ensure_ascii=False, default=str)
    return "rec-" + hashlib.sha256(text.encode("utf-8")).hexdigest()[:16]


def event_id(line: dict, run_id=None) -> str:
    """`<run>:<attempt>` for build/fix jobs with an attempt, else `<run>:<role>` (Tick's role is `tick`).
    `run_id` overrides line["run"] (a saved local run). Without any run ID the ID is a hash of the saved
    record. A retry of the same record gives the same ID; distinct runs never share one."""
    if line.get("event_id"):
        return str(line["event_id"])
    run = run_id if run_id not in (None, "") else line.get("run")
    if run in (None, ""):
        return _fallback_id(line)
    role = line.get("role") or line.get("kind") or "tick"
    attempt = line.get("attempt")
    if role in ATTEMPT_ROLES and attempt is not None:
        return f"{run}:{attempt}"
    return f"{run}:{role}"


def to_v2(line: dict, run_id=None, fields=USAGE_FIELDS) -> dict:
    """The v2 form of a line: `v: 2`, `event_id`, and nullable usage. Idempotent; pure."""
    out = normalize_usage(line, fields)
    out["event_id"] = event_id(line, run_id)
    out["v"] = 2
    return out


def append(gh, line: dict) -> None:
    """Post one line as v2 (`v`, `event_id`, nullable usage). A line without `dispatched_by` gets it from the
    environment (omitted when unknown)."""
    if "dispatched_by" not in line:
        who = dispatched_by()
        if who:
            line = {**line, "dispatched_by": who}
    line = to_v2(line)
    text = json.dumps(line, separators=(",", ":"), ensure_ascii=False)
    gh.post(f"/repos/{{repo}}/issues/{_issue()}/comments", {"body": "```json\n" + text + "\n```"})


def parse_comment(comment: dict) -> dict | None:
    """The ledger line in one comment, or None (untrusted author, no JSON, not an object)."""
    author = (comment.get("user") or {}).get("login", "")
    if not is_trusted(author):
        return None
    m = _LINE.search(comment.get("body") or "")
    if not m:
        return None
    try:
        line = json.loads(m.group(1))
    except ValueError:
        return None
    if not isinstance(line, dict):
        return None
    line.update(_comment_id=comment["id"], _author=author, _created_at=comment.get("created_at"))
    return line


def read(gh, since_iso: str | None = None) -> list[dict]:
    params = {"since": since_iso} if since_iso else {}
    # The ledger outgrows the default 1000-item cap within weeks; reading only the oldest 1000 would
    # drop the newest lines (the last day, the current week).
    comments = gh.get_all(f"/repos/{{repo}}/issues/{_issue()}/comments", max_items=LEDGER_MAX, **params)
    lines = [ln for ln in map(parse_comment, comments) if ln is not None]
    if since_iso:  # the API filters on updated_at; keep only lines created since
        lines = [ln for ln in lines if (ln["_created_at"] or "") >= since_iso]
    return sorted(lines, key=lambda ln: ln["_comment_id"])
