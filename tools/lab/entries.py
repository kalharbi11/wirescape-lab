# SPDX-License-Identifier: GPL-3.0-only
"""Entries on the inbox (#265) and the workflow assessment issue (0034 section 5).

Pure functions over raw REST comments (`id`, `user.login`, `body`, `created_at`, `html_url`).
Nothing here touches the network. `parse` reads one comment, `fold` applies new comments to a
state dict, `render` prints the issue-body tables.
"""
from __future__ import annotations

import copy
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gh as ghmod  # noqa: E402

KINDS = ("question", "handoff", "flag")
ROLES = ("architect", "lead", "owner")
CLOSED_CAP = 20
UNPARSED_CAP = 50
EXCERPT = 100
_LINK = re.compile(r"^(https://\S+|#\d+)$")
_UPDATE = re.compile(r"^update\s+([a-z]+)-(\d+)\s*:\s*(resolved|deferred)\b\s*(.*)$", re.I)


def new_state() -> dict:
    return {"cursor": 0, "cursor_at": None, "open": {}, "closed": [], "closed_total": 0,
            "unparsed": [], "unparsed_total": 0, "ignored_untrusted": 0}


def _login(c: dict) -> str:
    return ((c.get("user") or {}).get("login")) or ""


def _unparsed(c: dict, reason: str) -> dict:
    first = (c.get("body") or "").strip().split("\n", 1)[0]
    return {"type": "unparsed", "id": c.get("id"), "author": _login(c), "created_at": c.get("created_at"),
            "url": c.get("html_url"), "reason": reason, "excerpt": first[:EXCERPT]}


def parse(comment: dict, prefix: str) -> dict:
    """Return an entry, an update or an unparsed record (`type` says which)."""
    body = (comment.get("body") or "").strip()
    first, _, rest = body.partition("\n")
    first = first.strip()
    low = first.lower()
    if low.startswith("update"):
        m = _UPDATE.match(first)
        if not m:
            return _unparsed(comment, "malformed update line")
        pre, num, status, link = m.group(1).upper(), int(m.group(2)), m.group(3).lower(), m.group(4).strip()
        if pre != prefix.upper():
            return _unparsed(comment, f"wrong prefix {pre}, expected {prefix.upper()}")
        if not _LINK.match(link):
            return _unparsed(comment, f"{status} without a link (https:// URL or #n)")
        return {"type": "update", "id": comment.get("id"), "target": num, "status": status, "link": link,
                "author": _login(comment), "created_at": comment.get("created_at"), "url": comment.get("html_url")}
    if low.startswith("new:"):
        tokens = first[4:].split()
        kind = role = refs = None
        urgent = False
        seen = set()
        if not tokens:
            return _unparsed(comment, "New: has no kind")
        for i, tok in enumerate(tokens):
            tl = tok.lower()
            key = "kind" if i == 0 else tl.split(":", 1)[0]
            if i == 0:
                if tl not in KINDS:
                    return _unparsed(comment, f"bad kind {tok!r}")
                kind = tl
            elif tl == "urgent":
                urgent = True
            elif tl.startswith("role:"):
                if tl[5:] not in ROLES:
                    return _unparsed(comment, f"bad role {tok!r}")
                role = tl[5:]
            elif tl.startswith("refs:"):
                parts = tl[5:].split(",")
                if not all(re.fullmatch(r"#\d+", p) for p in parts):
                    return _unparsed(comment, f"bad refs {tok!r}")
                refs = parts
            else:
                return _unparsed(comment, f"unknown token {tok!r}")
            if key in seen:
                return _unparsed(comment, f"duplicate token {key!r}")
            seen.add(key)
        if role is None:
            return _unparsed(comment, "missing role")
        return {"type": "entry", "id": comment.get("id"), "kind": kind, "role": role, "urgent": urgent,
                "refs": refs or [], "author": _login(comment), "created_at": comment.get("created_at"),
                "url": comment.get("html_url"), "text": rest.strip()[:EXCERPT]}
    return _unparsed(comment, "not an entry or update")


def _note_unparsed(st: dict, rec: dict) -> None:
    st["unparsed"].append(rec)
    st["unparsed_total"] += 1
    del st["unparsed"][:-UNPARSED_CAP]


def fold(state: dict, comments, prefix: str, trusted=None) -> dict:
    """Apply comments newer than `state["cursor"]`, in ID order. Returns a new state."""
    trusted = trusted or ghmod.is_trusted
    st = copy.deepcopy(state)
    for c in sorted((c for c in comments if c["id"] > st["cursor"]), key=lambda c: c["id"]):
        st["cursor"] = c["id"]
        st["cursor_at"] = c.get("created_at")
        if not trusted(_login(c)):
            st["ignored_untrusted"] += 1
            continue
        rec = parse(c, prefix)
        if rec["type"] == "entry":
            st["open"][rec["id"]] = rec
        elif rec["type"] == "update":
            if rec["target"] in st["open"]:
                del st["open"][rec["target"]]
                st["closed"].append({"id": rec["target"], "status": rec["status"], "link": rec["link"],
                                     "at": rec["created_at"]})
                st["closed_total"] += 1
                del st["closed"][:-CLOSED_CAP]
            else:
                rec = _unparsed(c, f"update for unknown or closed {prefix.upper()}-{rec['target']}")
                _note_unparsed(st, rec)
        else:
            _note_unparsed(st, rec)
    return st


def _cell(s) -> str:
    return str(s if s is not None else "").replace("|", "\\|").replace("\n", " ")


def render(state: dict, prefix: str) -> str:
    p = prefix.upper()
    out = ["### Open", ""]
    if state["open"]:
        out += ["| ID | Kind | Role | Urgent | Refs | Author | Opened | Text |", "|---|---|---|---|---|---|---|---|"]
        for e in sorted(state["open"].values(), key=lambda e: e["id"]):
            out.append(f"| [{p}-{e['id']}]({_cell(e['url'])}) | {e['kind']} | {e['role']} | "
                       f"{'yes' if e['urgent'] else ''} | {_cell(' '.join(e['refs']))} | {_cell(e['author'])} | "
                       f"{_cell(e['created_at'])} | {_cell(e['text'])} |")
    else:
        out.append("none")
    out += ["", "### Recently closed", ""]
    if state["closed"]:
        out += ["| ID | Status | Link | At |", "|---|---|---|---|"]
        for e in state["closed"]:
            out.append(f"| {p}-{e['id']} | {e['status']} | {_cell(e['link'])} | {_cell(e['at'])} |")
        extra = state.get("closed_total", len(state["closed"])) - len(state["closed"])
        if extra > 0:
            out += ["", f"{extra} older closed entries not shown ({state['closed_total']} in total)."]
    else:
        out.append("none")
    out += ["", "### Unparsed", ""]
    if state["unparsed"]:
        out += ["| Comment | Author | Reason | Starts with |", "|---|---|---|---|"]
        for u in state["unparsed"]:
            out.append(f"| [{u['id']}]({_cell(u['url'])}) | {_cell(u['author'])} | {_cell(u['reason'])} | {_cell(u['excerpt'])} |")
        extra = state["unparsed_total"] - len(state["unparsed"])
        if extra > 0:
            out += ["", f"{extra} older unparsed comments not shown ({state['unparsed_total']} in total)."]
    else:
        out.append("none")
    if state["ignored_untrusted"]:
        out += ["", f"{state['ignored_untrusted']} comments from untrusted authors ignored."]
    return "\n".join(out) + "\n"


def owner_entries(state: dict) -> list:
    return role_entries(state, "owner")


def role_entries(state: dict, role: str) -> list:
    return sorted((e for e in state["open"].values() if e["role"] == role), key=lambda e: e["id"])


def since_param(state: dict):
    """`created_at` of the cursor comment, for the API `since` parameter (None before any comment)."""
    return state.get("cursor_at")
