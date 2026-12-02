# SPDX-License-Identifier: GPL-3.0-only
"""The Lead's model rule (0034 §6.4): a fixed rule picks Sonnet or Opus for a lead run. No AI router (C4).

Pure functions, never raise. Nothing calls this yet (W2 wires it).
"""
from __future__ import annotations


def _count(v) -> int:
    """A non-negative int; None, bool, negative and non-numbers count as 0."""
    if isinstance(v, bool) or not isinstance(v, int):
        return 0
    return max(v, 0)


def _lead_cfg(cfg) -> dict:
    lead = cfg.get("lead") if isinstance(cfg, dict) else None
    return lead if isinstance(lead, dict) else {}


def _name(v, default: str) -> str:
    return v if isinstance(v, str) and v.strip() else default


def lead_model(*, attempts=0, fix_rounds=0, effort=None, escalate=False, item_class=None,
               cfg=None) -> tuple[str, str | None]:
    """(model, reason). The first true reason wins: attempts, fix_rounds, heavy, escalate, stale, failed."""
    lead = _lead_cfg(cfg)
    base = _name(lead.get("model"), "sonnet")
    opus = _name(lead.get("escalation_model"), "opus")
    t = lead.get("opus_after", 2)
    threshold = t if isinstance(t, int) and not isinstance(t, bool) and t >= 1 else 2
    cls = item_class.lower() if isinstance(item_class, str) else None
    if _count(attempts) >= threshold:
        return opus, "attempts"
    if _count(fix_rounds) >= threshold:
        return opus, "fix_rounds"
    if isinstance(effort, str) and effort.strip().lower() == "heavy":
        return opus, "heavy"
    if escalate is True:
        return opus, "escalate"
    if cls in ("stale", "failed"):
        return opus, cls
    return base, None


def escalation_requested(comments, since, trusted) -> bool:
    """True when a trusted comment newer than `since` has a line that is exactly `escalate: opus`.

    `comments` are GitHub comment dicts (`user.login`, `created_at`, `body`). `since` is an ISO timestamp
    string or None (no lower bound). `trusted` is a callable login -> bool or a collection of logins.
    """
    try:
        if callable(trusted):
            is_ok = trusted
        else:
            allowed = {str(x).lower() for x in (trusted or ())}
            is_ok = lambda login: bool(login) and str(login).lower() in allowed  # noqa: E731
        for c in comments or ():
            if not isinstance(c, dict):
                continue
            user = c.get("user")
            login = user.get("login") if isinstance(user, dict) else None
            if not login or not is_ok(login):
                continue
            made = c.get("created_at")
            if isinstance(since, str) and since:
                if not isinstance(made, str) or made <= since:
                    continue
            body = c.get("body")
            if not isinstance(body, str):
                continue
            if any(line.strip().lower() == "escalate: opus" for line in body.splitlines()):
                return True
    except Exception:
        return False
    return False
