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


def _safe_time(iso: str | None) -> datetime | None:
    try:
        return parse_time(iso)
    except (ValueError, AttributeError, TypeError):
        return None


def _expected_optional(latest: dict, cfg, changed_paths, optional_paths) -> tuple[list[str], list[str], bool]:
    """Return (optional names to require, names expected but missing, paths_known)."""
    configured = cfg.get("verdict_optional_workflows", [])
    if not isinstance(changed_paths, (list, tuple)) or not isinstance(optional_paths, dict):
        return [n for n in configured if n in latest], [], False
    from block import glob_match
    names: list[str] = []
    missing: list[str] = []
    for name in configured:
        globs = optional_paths.get(name)
        if globs is None:  # no path map for this workflow: keep selection by existing run
            if name in latest:
                names.append(name)
            continue
        if any(glob_match(p, g) for p in changed_paths for g in globs):
            names.append(name)
            if name not in latest:
                missing.append(name)
    return names, missing, True


def compute(runs: list[dict], head_pushed_at: str, now: datetime, cfg,
            changed_paths: list[str] | None = None, optional_paths: dict | None = None) -> tuple[str, str]:
    """changed_paths: None when unknown, a list (maybe empty) when known.
    optional_paths: {workflow name: [glob, ...]} of the paths that trigger each optional workflow."""
    latest = latest_runs(runs)
    required = cfg["verdict_required_workflow"]
    optional, missing, known = _expected_optional(latest, cfg, changed_paths, optional_paths)
    names = [required] + [n for n in optional if n in latest]
    for name in names:
        run = latest.get(name)
        if run and run.get("status") == "completed" and run.get("conclusion") in RED:
            return "failure", _cut(f"{name}: {run['conclusion']}")
    req = latest.get(required)
    if not req:
        return "pending", _cut(f"waiting for {required}")
    for name in missing:
        return "pending", _cut(f"waiting for {name}")
    for name in names:
        run = latest[name]
        if run.get("status") != "completed":
            return "pending", _cut(f"{name}: {run.get('status') or 'unknown'}")
        if run.get("conclusion") != "success":
            return "pending", _cut(f"{name}: {run.get('conclusion')}")
    if not known:
        created = _safe_time(req.get("created_at"))
        settle = cfg.get("verdict_settle_seconds", 180)
        if created is None:
            return "pending", _cut(f"{required} passed; no run timestamp to settle from")
        if (now - created).total_seconds() < settle:
            return "pending", _cut(f"{required} passed; settling for {settle}s after the run started")
    return "success", _cut(f"{required} and {len(names) - 1} optional workflow(s) passed")
