# SPDX-License-Identifier: GPL-3.0-only
"""owner-board/v1 `owner_actions` section (RB-3).

Input is a recorded list of open issues and PRs (no network here). Each item is a dict:
  repo (key in config, default "lab"), number, title, url, labels (names), is_pr (bool),
  protected_path (bool, a PR touching a protected path), created_at (ISO or None).
Type comes from existing labels (A228); `owner/*` labels only add type or urgency, nothing else.
Unknown is None, never 0. Two type labels that disagree give type `unknown` and are listed in
`conflict`; nothing is resolved. Contract: docs/workflow/OWNER_BOARD.md.
"""
from . import model

# label -> type, in report order
LABEL_TYPES = (
    ("owner-decides", "decision"),
    ("owner-reviews", "testing"),
    ("needs/owner", "approval"),
    ("owner/setup", "setup"),
    ("owner/deferred", "deferred"),
)
URGENT_LABEL = "owner/urgent"


def _type_labels(labels, is_pr, protected):
    """Return [(label, type)] for every type signal on the item."""
    out = []
    for label, typ in LABEL_TYPES:
        if label not in labels:
            continue
        # needs/owner is approval only on a PR or a protected-path change; else no type of its own
        if label == "needs/owner" and not (is_pr or protected):
            continue
        out.append((label, typ))
    return out


def _classify(labels, is_pr, protected):
    signals = _type_labels(labels, is_pr, protected)
    types = {t for _, t in signals}
    if not signals:
        return "unknown", []
    if len(types) == 1:
        return signals[0][1], []
    pairs = [[a[0], b[0]] for i, a in enumerate(signals) for b in signals[i + 1:] if a[1] != b[1]]
    return "unknown", pairs


def build_owner_actions(items, v3_entries=None):
    """Return the list of owner_action records, deduplicated by ID, in first-seen order.

    v3_entries: optional recorded v3 owner entries [{"id": "lab#N", "urgent": true}]; an entry
    with urgent true sets urgent. Anything else leaves urgency unknown (None).
    """
    v3_urgent = {e.get("id") for e in (v3_entries or []) if e.get("urgent") is True}
    merged = {}
    for it in items or []:
        iid = model.format_id(it.get("repo", "lab"), it["number"])
        cur = merged.setdefault(iid, {
            "id": iid, "title": it.get("title"), "url": it.get("url"), "labels": set(),
            "is_pr": False, "protected": False, "since": None,
        })
        cur["labels"].update(it.get("labels") or [])
        cur["is_pr"] = cur["is_pr"] or bool(it.get("is_pr"))
        cur["protected"] = cur["protected"] or bool(it.get("protected_path"))
        since = it.get("created_at")
        if since and (cur["since"] is None or since < cur["since"]):
            cur["since"] = since
    out = []
    for iid, c in merged.items():
        typ, conflict = _classify(c["labels"], c["is_pr"], c["protected"])
        urgent = True if (URGENT_LABEL in c["labels"] or iid in v3_urgent) else None
        out.append(model.owner_action(iid, c["title"], c["url"], typ, urgent, c["since"], conflict))
    return out


def owner_actions_section(items, v3_entries=None, fresh_at=None, ok=True):
    """Section wrapper: a failed source makes it `stale`, never a silent empty `ok`."""
    if not ok:
        return model.section("stale", [], fresh_at)
    return model.section("ok", build_owner_actions(items, v3_entries), fresh_at)
