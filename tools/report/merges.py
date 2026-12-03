# SPDX-License-Identifier: GPL-3.0-only
"""RB-2a: lab merged-PR collector. Contract: docs/workflow/OWNER_BOARD.md section 3 (`merges`).

Reads GitHub's pulls listing (state=closed, sort=updated, direction=desc) through a caller-supplied
`fetch(page, per_page)` that returns the decoded JSON list for that page. Facts only: `merged_at` and the
merge sha; closure and model text are never used. Category is RB-2b: here it is null (unknown) and the
summary is the PR title. State between runs is the last published `merges` section (its `cursor`).
"""
from datetime import datetime, timedelta, timezone

from tools.report import model

PER_PAGE = 100
LISTING_CAP = 1000  # GitHub serves at most 1000 items of a listing
OVERLAP = timedelta(hours=2)
COLD_START = timedelta(days=30)
SOURCE_ID = "merges"


def _parse(ts):
    return datetime.strptime(ts, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc)


def _fmt(dt):
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def _record(repo, pr):
    return {
        "id": model.format_id(repo, pr["number"]), "title": pr["title"], "summary": pr["title"],
        "merged_at": pr["merged_at"], "merge_sha": pr.get("merge_commit_sha"), "category": None,
        "url": pr.get("html_url"),
    }


def collect(fetch, previous=None, now=None, repo="lab"):
    """Return {"section": ..., "source": ...} for the merges section.

    previous: the last published `merges` section (or None on a cold start, which rebuilds 30 days).
    A failed fetch gives source ok false, section `stale`, previous items and cursor kept.
    Reaching the 1000-item cap before the window start gives `partial` and keeps the old cursor so the
    next run retries the same window.
    """
    now = now or _fmt(datetime.now(timezone.utc))
    prev_items = list((previous or {}).get("items") or [])
    prev_cursor = (previous or {}).get("cursor")
    start = _parse(prev_cursor) - OVERLAP if prev_cursor else _parse(now) - COLD_START

    found, newest, reached_start, seen = {}, None, False, 0
    try:
        for page in range(1, LISTING_CAP // PER_PAGE + 1):
            prs = fetch(page, PER_PAGE)
            for pr in prs:
                seen += 1
                updated = _parse(pr["updated_at"])
                if newest is None or updated > newest:
                    newest = updated
                if updated < start:
                    reached_start = True
                    break
                if pr.get("merged_at"):
                    found[pr["number"]] = _record(repo, pr)
            if reached_start or len(prs) < PER_PAGE:
                reached_start = True
                break
    except Exception as e:  # any fetch or decoding failure: keep what was published
        err = "%s: %s" % (type(e).__name__, e)
        return {
            "section": {"status": "stale", "fresh_at": (previous or {}).get("fresh_at"),
                        "items": prev_items, "cursor": prev_cursor},
            "source": model.source(SOURCE_ID, fresh_at=(previous or {}).get("fresh_at"), ok=False, error=err[:200]),
        }

    by_id = {i["id"]: i for i in prev_items}
    for rec in found.values():
        by_id[rec["id"]] = rec
    items = sorted(by_id.values(), key=lambda i: (i["merged_at"], i["id"]), reverse=True)
    if reached_start:
        status = "ok"
        cursor = _fmt(newest) if newest else prev_cursor
    else:
        status, cursor = "partial", prev_cursor
    return {
        "section": {"status": status, "fresh_at": now, "items": items, "cursor": cursor},
        "source": model.source(SOURCE_ID, fresh_at=now, ok=True),
    }
