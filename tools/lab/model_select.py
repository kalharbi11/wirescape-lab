# SPDX-License-Identifier: GPL-3.0-only
"""The Lead's model rule (0034 §6.4, narrowed by 0040 §3 step 3): a fixed rule picks Sonnet or Opus for a
lead run. No AI router (C4).

Pure functions, never raise. Tick calls `lead_model` from `lead_pack_model`.
"""
from __future__ import annotations


def _lead_cfg(cfg) -> dict:
    lead = cfg.get("lead") if isinstance(cfg, dict) else None
    return lead if isinstance(lead, dict) else {}


def _name(v, default: str) -> str:
    return v if isinstance(v, str) and v.strip() else default


def lead_model(*, attempts=0, fix_rounds=0, effort=None, escalate=False, item_class=None,
               cfg=None) -> tuple[str, str | None]:
    """(model, reason). 0040 §3 step 3 (A275): the Lead goes to Opus only on purpose. The first true reason
    wins: heavy effort, then a trusted `escalate: opus`. Attempts, fix rounds and stale or failed items no
    longer escalate; the arguments stay so callers and the recorded reason keep one shape."""
    lead = _lead_cfg(cfg)
    base = _name(lead.get("model"), "sonnet")
    opus = _name(lead.get("escalation_model"), "opus")
    if isinstance(effort, str) and effort.strip().lower() == "heavy":
        return opus, "heavy"
    if escalate is True:
        return opus, "escalate"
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
