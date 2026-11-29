# SPDX-License-Identifier: GPL-3.0-only
"""The `lab/verdict` rule (proposal 0027 §4.6): green, red or pending for one head."""
from datetime import datetime

RED = {"failure", "timed_out", "cancelled", "startup_failure", "action_required"}


def parse_time(iso: str | None) -> datetime | None:
    if not iso:
        return None
    return datetime.fromisoformat(iso.replace("Z", "+00:00"))


def latest_runs(runs: list[dict]) -> dict[str, dict]:
    latest: dict[str, dict] = {}
    for run in runs:
        name = run.get("name") or ""
        if name not in latest or (run.get("created_at") or "") > (latest[name].get("created_at") or ""):
            latest[name] = run
    return latest


def _cut(text: str) -> str:
    return text if len(text) <= 120 else text[:117] + "..."


def compute(runs: list[dict], head_pushed_at: str, now: datetime, cfg) -> tuple[str, str]:
    latest = latest_runs(runs)
    required = cfg["verdict_required_workflow"]
    names = [required] + [n for n in cfg.get("verdict_optional_workflows", []) if n in latest]
    for name in names:
        run = latest.get(name)
        if run and run.get("status") == "completed" and run.get("conclusion") in RED:
            return "failure", _cut(f"{name}: {run['conclusion']}")
    req = latest.get(required)
    if not req:
        return "pending", _cut(f"waiting for {required}")
    for name in names:
        run = latest[name]
        if run.get("status") != "completed":
            return "pending", _cut(f"{name}: {run.get('status') or 'unknown'}")
        if run.get("conclusion") != "success":
            return "pending", _cut(f"{name}: {run.get('conclusion')}")
    pushed = parse_time(head_pushed_at) or parse_time(req.get("created_at"))
    settle = cfg.get("verdict_settle_seconds", 180)
    if pushed and (now - pushed).total_seconds() < settle:
        return "pending", _cut(f"{required} passed; settling for {settle}s after the push")
    return "success", _cut(f"{required} and {len(names) - 1} optional workflow(s) passed")
