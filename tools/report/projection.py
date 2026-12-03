# SPDX-License-Identifier: GPL-3.0-only
"""RB-4a: `development` and `workflow` sections from the board lab-state and snapshot.summarize output.

Contract: docs/workflow/OWNER_BOARD.md section 3. Pure functions, no network. Reads tools/lab read-only.
Unknown is None, never 0. A last_tick over STALE_MINUTES old (or unknown) marks both sections `stale`.
"""
import os
import sys
from datetime import datetime, timezone

_LAB = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools", "lab")
if _LAB not in sys.path:
    sys.path.insert(0, _LAB)
import state as labstate  # noqa: E402

from . import model  # noqa: E402

STALE_MINUTES = 60
STALLED_MINUTES = 1440  # a waiting item older than a day counts as stalled
STATUSES = ("status/queued", "status/ready", "status/in-progress", "status/review", "status/blocked")


def _ts(value):
    if not isinstance(value, str):
        return None
    try:
        t = datetime.fromisoformat(value.replace("Z", "+00:00"))
    except ValueError:
        return None
    return t if t.tzinfo else t.replace(tzinfo=timezone.utc)


def _iso(now):
    return now.strftime("%Y-%m-%dT%H:%M:%SZ")


def _tick_age(last_tick, now):
    t = _ts(last_tick)
    return None if t is None else round((now - t).total_seconds() / 60, 1)


def _num(value):
    """A count from the source, or None when it is missing or not a plain integer."""
    return value if isinstance(value, int) and not isinstance(value, bool) else None


def _counts(snap):
    if not isinstance(snap, dict) or not isinstance(snap.get("counts"), dict):
        return {s: None for s in STATUSES}
    return {s: _num(snap["counts"].get(s)) for s in STATUSES}


def project(board_body, snapshot, now):
    """Return {"ok", "error", "last_tick", "sources", "sections"}.

    ok is False when the body carries no lab-state: both sections are then `stale` with no items.
    `snapshot` is snapshot.summarize output, or None when it could not be built (sections `partial`).
    """
    st = labstate.read_state(board_body)
    snap_ok = isinstance(snapshot, dict)
    if not st:
        err = "board body has no readable lab-state"
        srcs = [model.source("lab-state", None, False, err),
                model.source("snapshot", _iso(now) if snap_ok else None, snap_ok, None if snap_ok else "snapshot not provided")]
        secs = {n: model.section("stale", [], None) for n in ("development", "workflow")}
        return {"ok": False, "error": err, "last_tick": None, "sources": srcs, "sections": secs}

    last_tick = st.get("last_tick") if _ts(st.get("last_tick")) else None
    age = _tick_age(last_tick, now)
    stale = age is None or age > STALE_MINUTES
    status = "stale" if stale else ("ok" if snap_ok else "partial")
    fresh = last_tick
    srcs = [model.source("lab-state", fresh, True, None),
            model.source("snapshot", _iso(now) if snap_ok else None, snap_ok, None if snap_ok else "snapshot not provided")]

    snap = snapshot if snap_ok else {}
    prs = [{"kind": "pr", "id": model.format_id("lab", p["number"]), "title": p.get("title"),
            "head": p.get("head_sha"), "verdict": p.get("verdict"), "review": p.get("review"),
            "draft": p.get("draft")}
           for p in (snap.get("prs") or []) if isinstance(p, dict) and isinstance(p.get("number"), int)]
    needs = [n for n in (snap.get("needs") or []) if isinstance(n, dict) and isinstance(n.get("number"), int)]
    stalled = [{"kind": "stalled", "id": model.format_id("lab", n["number"]), "title": n.get("title"),
                "label": n.get("label"), "age_min": n.get("age_min")}
               for n in needs if isinstance(n.get("age_min"), (int, float)) and n["age_min"] >= STALLED_MINUTES]
    dev_items = [{"kind": "counts", "by_status": _counts(snap if snap_ok else None)}] + prs + stalled

    by_label = None
    if snap_ok and isinstance(snap.get("needs"), list):
        by_label = {}
        for n in needs:
            by_label[n.get("label")] = by_label.get(n.get("label"), 0) + 1
    wf_items = [{
        "kind": "tick", "last_tick": last_tick, "age_min": age, "stale_after_min": STALE_MINUTES,
        "failed_dispatches": _num(st.get("failed_dispatches")),
        "main_ci_failures": _num(st.get("main_ci_failures")),
        "waiting_by_label": by_label,
    }]
    secs = {"development": model.section(status, dev_items, fresh),
            "workflow": model.section(status, wf_items, fresh)}
    return {"ok": True, "error": None, "last_tick": last_tick, "sources": srcs, "sections": secs}
