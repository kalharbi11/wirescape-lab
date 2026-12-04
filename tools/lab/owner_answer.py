# SPDX-License-Identifier: GPL-3.0-only
"""Decide whether a comment or a close came from the owner's own hand (0034 section 6.2).

Pure functions over raw REST comments and timeline events. Nothing calls this yet.
"""
import re
from datetime import datetime

ON_BEHALF_PREFIX = "Recorded on behalf of the owner"
SIGNED_RE = re.compile(r"(?m)^\s*Signed:\s*\S")
QUESTION_PREFIX = "Owner question:"

# Copied as literals (not imported) from tick.PR_PREFIXES and architect_apply.CONTROL_PREFIXES.
# Control prefixes are matched case-insensitively, as architect_apply does; the rest exactly.
_CONTROL_LOWER = ("approved for merge", "changes requested:", "infra:", "unrelated:",
                  "claimed:", "released:", "lead claim:", "handoff:", "**handoff",
                  "dispatch request", "workflow report")  # WH5: Dispatch requested/dropped, Workflow report (...)
GENERATED_PREFIXES = ("Approved for merge", "Changes requested:", "INFRA:", "UNRELATED:",
                      "Review prep:", "Reviewed ", "Owner question:", "Merge main:", "New:",
                      "Update IB-", "Update WA-", "Claim:")


def _login(obj):
    return ((obj or {}).get("login") or "").lower()


def _app(obj):
    return bool((obj or {}).get("performed_via_github_app"))


def _generated(body):
    text = body.lstrip()
    return text.startswith(GENERATED_PREFIXES) or text.lower().startswith(_CONTROL_LOWER)


def classify(comment, owner_login):
    """First match wins: other_author, app, on_behalf, signed, generated, owner."""
    if _login(comment.get("user")) != (owner_login or "").lower():
        return "other_author"
    if _app(comment):
        return "app"
    body = comment.get("body") or ""
    if body.startswith(ON_BEHALF_PREFIX):
        return "on_behalf"
    if SIGNED_RE.search(body):
        return "signed"
    if _generated(body):
        return "generated"
    return "owner"


def is_owner_typed(comment, owner_login):
    return classify(comment, owner_login) == "owner"


def is_owner_direction(comment, owner_login):
    return classify(comment, owner_login) == "on_behalf"


def _trusted(comment, trusted):
    if callable(trusted):
        return bool(trusted(comment))
    return _login(comment.get("user")) in {str(x).lower() for x in (trusted or ())}


def answers_owner_question(comment, earlier_comments, owner_login, trusted):
    """True when `comment` is owner-typed and the latest earlier trusted `Owner question:` comment
    has no owner-typed comment between it and this one. `trusted` is a collection of logins or a
    predicate over a comment."""
    if not is_owner_typed(comment, owner_login):
        return False
    ordered = sorted(earlier_comments, key=lambda c: c.get("created_at") or "")
    for i in range(len(ordered) - 1, -1, -1):
        c = ordered[i]
        if (c.get("body") or "").startswith(QUESTION_PREFIX) and _trusted(c, trusted):
            return not any(is_owner_typed(x, owner_login) for x in ordered[i + 1:])
    return False


def _ts(s):
    return datetime.fromisoformat(s.replace("Z", "+00:00"))


def is_owner_close(event, comments, owner_login, window_seconds):
    """True for a timeline `closed` event made by the owner by hand: actor is the owner, no app on
    the event, and no owner-login comment within the window is app, signed or generated."""
    if event.get("event") not in (None, "closed"):
        return False
    if _login(event.get("actor")) != (owner_login or "").lower() or _app(event):
        return False
    when = _ts(event["created_at"])
    for c in comments:
        if _login(c.get("user")) != (owner_login or "").lower() or not c.get("created_at"):
            continue
        if abs((_ts(c["created_at"]) - when).total_seconds()) <= window_seconds \
                and classify(c, owner_login) in ("app", "signed", "generated"):
            return False
    return True
