# SPDX-License-Identifier: GPL-3.0-only
"""RB-4b: `usage` and `resources` sections (Owner Board, section 3).

Contract: docs/workflow/OWNER_BOARD.md sections 1-3. Pure functions, no network. Reads tools/lab read-only.
`usage` copies the meters lab-state publishes; nothing is computed or summed. A missing figure is None
(JSON null), never 0. A last_tick over STALE_MINUTES old (or unknown) marks `usage` `stale`, and a stale
section carries null for every figure. `resources` is a fixed list of links; a repo-relative link whose
file is missing in the checkout is dropped and the section becomes `partial`.
"""
import os
import sys
from datetime import datetime, timezone

_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
_LAB = os.path.join(_ROOT, "tools", "lab")
if _LAB not in sys.path:
    sys.path.insert(0, _LAB)
import state as labstate  # noqa: E402

from . import model  # noqa: E402

STALE_MINUTES = 60
WEEK_FIELDS = ("jobs", "tokens", "cache_read", "output", "cost_usd", "start")
DAY_FIELDS = ("architect_runs", "review_runs", "reviewer_runs", "jobs", "date")
CHECKPOINT_FIELDS = ("jobs", "tokens", "cache_read", "output", "start", "meter")
# Resource links: (title, repo-relative path or None for an external URL, target when external).
EXTERNAL_CI = ("Lab CI runs on main",
               "https://github.com/kalharbi11/wirescape-lab/actions/workflows/ci.yml?query=branch%3Amain")
FILE_LINKS = (
    ("Owner test plan", "docs/workflow/OWNER_TEST_PLAN.md"),
    ("Install guide", "docs/INSTALL.md"),
    ("Build preparation", "docs/workflow/OWNER_BOARD.md", "5-build-preparation-owner-q10-for-a-cli-agent-eg-haiku"),
)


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


def _figure(value):
    """A figure from the source as is, or None when it is missing or not a plain number/string/bool."""
    if value is None or isinstance(value, (dict, list)):
        return None
    return value


def _pick(record, fields, live):
    """Copy `fields` from `record`; every value is None when the meter is not live (stale)."""
    if not isinstance(record, dict):
        record = {}
    return {f: (_figure(record.get(f)) if live else None) for f in fields}


def _usage_items(st, live):
    items = [{"kind": "week", **_pick(st.get("week"), WEEK_FIELDS, live)},
             {"kind": "day", **_pick(st.get("day"), DAY_FIELDS, live)}]
    cps = st.get("checkpoints")
    if isinstance(cps, dict):
        for name in sorted(k for k in cps if isinstance(k, str)):
            items.append({"kind": "checkpoint", "name": name, **_pick(cps[name], CHECKPOINT_FIELDS, live)})
    return items


def usage(board_body, now):
    """Return (section, lab-state source, last_tick). Section `usage` depends on source `lab-state`."""
    st = labstate.read_state(board_body)
    if not st:
        err = "board body has no readable lab-state"
        src = model.source("lab-state", None, False, err)
        sec = model.section("stale", [], None)
        sec["sources"] = ["lab-state"]
        return sec, src, None

    last_tick = st.get("last_tick") if _ts(st.get("last_tick")) else None
    t = _ts(last_tick)
    age = None if t is None else (now - t).total_seconds() / 60
    live = age is not None and age <= STALE_MINUTES
    sec = model.section("ok" if live else "stale", _usage_items(st, live), last_tick)
    sec["sources"] = ["lab-state"]
    return sec, model.source("lab-state", last_tick, True, None), last_tick


def _blob_url(path, anchor=None):
    url = "https://github.com/%s/blob/main/%s" % (model.repo_slug("lab"), path)
    return url + ("#" + anchor if anchor else "")


def resources(root=_ROOT):
    """The fixed link list. Repo-relative links are kept only when the file exists under `root`."""
    items, dropped = [], 0
    for link in FILE_LINKS:
        title, path = link[0], link[1]
        anchor = link[2] if len(link) > 2 else None
        if not os.path.isfile(os.path.join(root, *path.split("/"))):
            dropped += 1
            continue
        items.append({"kind": "link", "title": title, "path": path, "anchor": anchor,
                      "url": _blob_url(path, anchor)})
    items.append({"kind": "link", "title": EXTERNAL_CI[0], "path": None, "anchor": None, "url": EXTERNAL_CI[1]})
    return model.section("partial" if dropped else "ok", items, None)


def project(board_body, now, root=_ROOT):
    """Return {"ok", "error", "last_tick", "sources", "sections"} for `usage` and `resources`."""
    usage_sec, src, last_tick = usage(board_body, now)
    res_sec = resources(root)
    return {"ok": src["ok"], "error": src["error"], "last_tick": last_tick,
            "sources": [src], "sections": {"usage": usage_sec, "resources": res_sec}}
