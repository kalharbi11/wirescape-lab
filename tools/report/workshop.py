# SPDX-License-Identifier: GPL-3.0-only
"""RB-10a: `modules` section from wirescape-test module PRs. Contract: docs/workflow/OWNER_BOARD.md.

Read-only. Two injected callables (no network here):
  fetch_prs(page, per_page) -> decoded JSON list of the pulls listing (state=all, sort=updated, desc)
  fetch_files(number)       -> changed paths of one PR (strings, or objects with `filename`)
One item per PR that changes modules/** and is open or merged in the last 30 days. Nothing else is read.
"""
from datetime import datetime, timedelta, timezone

from tools.report import model

REPO = "test"
SOURCE_ID = "modules"
PER_PAGE = 100
MAX_PAGES = 10
WINDOW = timedelta(days=30)


def _parse(ts):
    return datetime.strptime(ts, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc)


def _fmt(dt):
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")


def _path(f):
    return f.get("filename") if isinstance(f, dict) else f


def _module(paths):
    """First segment under modules/ when all module paths share it, else None."""
    mods = set()
    for p in paths:
        parts = p.split("/") if isinstance(p, str) else []
        if len(parts) >= 2 and parts[0] == "modules" and parts[1]:
            mods.add(parts[1])
    return (next(iter(mods)) if len(mods) == 1 else None), bool(mods)


def _status(pr):
    if pr.get("merged_at"):
        return "merged"
    if pr.get("state") != "open":
        return None
    return "draft" if pr.get("draft") else "open"


def collect(fetch_prs, fetch_files, now=None):
    """Return {"section": ..., "source": ...} for the modules section."""
    now = now or _fmt(datetime.now(timezone.utc))
    cutoff = _parse(now) - WINDOW
    items = []
    try:
        for page in range(1, MAX_PAGES + 1):
            prs = fetch_prs(page, PER_PAGE)
            for pr in prs:
                status = _status(pr)
                if status is None:
                    continue
                if status == "merged" and _parse(pr["merged_at"]) < cutoff:
                    continue
                module, has_module = _module([_path(f) for f in fetch_files(pr["number"])])
                if not has_module:
                    continue
                items.append({
                    "id": model.format_id(REPO, pr["number"]), "title": pr.get("title"),
                    "url": pr.get("html_url"), "status": status, "module": module,
                })
            if len(prs) < PER_PAGE:
                break
    except Exception as e:  # any fetch or decoding failure: stale, no figures
        err = " ".join(("%s: %s" % (type(e).__name__, e)).split())
        return {
            "section": {"status": "stale", "fresh_at": None, "items": []},
            "source": model.source(SOURCE_ID, fresh_at=None, ok=False, error=err[:200]),
        }
    items.sort(key=lambda i: int(i["id"].split("#")[1]), reverse=True)
    return {
        "section": {"status": "ok", "fresh_at": now, "items": items},
        "source": model.source(SOURCE_ID, fresh_at=now, ok=True),
    }
