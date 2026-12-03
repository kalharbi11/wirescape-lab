# SPDX-License-Identifier: GPL-3.0-only
"""Build records from `Testing build: <alias> <sha|tag> [level]` comment lines (OWNER_BOARD.md 3, 5).

Only comments whose author login equals the owner login are trusted. A comment with the Claude Code
session footer is a relay. Unknown aliases and disagreeing lines are flagged, never guessed. Nothing
but a validated alias or ref is copied from a line. Unknown is None, never 0. Pure, no network.
"""
import re

from tools.report import model

LEVELS = ("candidate", "device_tested", "owner_confirmed")
_LINE_RE = re.compile(r"^\s*(?:[-*>]\s*)?Testing build:\s+(\S+)\s+(\S+)(?:\s+(\S+))?", re.IGNORECASE)
_SHA_RE = re.compile(r"^[0-9a-fA-F]{7,40}$")
_TAG_RE = re.compile(r"^v?[0-9]+(?:\.[0-9]+)*(?:-[A-Za-z0-9]+(?:\.[A-Za-z0-9]+)*)?$")
_ALIAS_RE = re.compile(r"^[a-z0-9][a-z0-9-]*$")
_FOOTER_RE = re.compile(r"claude\.ai/code|Generated with \[?Claude Code", re.IGNORECASE)


def has_session_footer(body):
    return bool(_FOOTER_RE.search(body or ""))


def _norm_level(word):
    if word is None:
        return "candidate"
    w = word.lower().replace("-", "_")
    return w if w in LEVELS else None


def _norm_ref(ref):
    if _SHA_RE.match(ref):
        return ref.lower()
    if _TAG_RE.match(ref):
        return ref
    return None


def parse_lines(body):
    """Yield (alias, ref, level) per matching line; ref/level None when invalid."""
    for line in (body or "").splitlines():
        m = _LINE_RE.match(line)
        if not m:
            continue
        alias, ref, level_word = m.groups()
        yield alias, _norm_ref(ref), _norm_level(level_word)


def build_records(comments, owner_login, devices=None):
    """comments: iterable of {"author": login, "body": text}.

    Returns {"builds": [build record per configured device], "flags": [{"flag", "device"?}]}.
    Flags: unknown_alias (alias not copied), invalid_ref, unknown_level, conflict (also in the record).
    """
    devices = list(devices if devices is not None else model.load_config()["devices"])
    seen = {d: {} for d in devices}       # device -> level -> set of refs
    relay = {d: None for d in devices}
    flags = []
    for c in comments:
        if not owner_login or (c.get("author") or "") != owner_login:
            continue
        body = c.get("body") or ""
        is_relay = has_session_footer(body)
        for alias, ref, level in parse_lines(body):
            if alias not in seen:
                flags.append({"flag": "unknown_alias"})
                continue
            if ref is None:
                flags.append({"flag": "invalid_ref", "device": alias})
                continue
            if level is None:
                flags.append({"flag": "unknown_level", "device": alias})
                continue
            seen[alias].setdefault(level, []).append(ref)
            relay[alias] = bool(relay[alias]) or is_relay
    records = []
    for d in devices:
        values, conflicts = {}, []
        for level in LEVELS:
            refs = sorted(set(seen[d].get(level, [])))
            if len(refs) == 1:
                values[level] = refs[0]
            elif refs:
                values[level] = None
                conflicts.append("%s: %s" % (level, " vs ".join(refs)))
                flags.append({"flag": "conflict", "device": d})
        records.append(model.build(d, relay=relay[d], conflicts=conflicts, **values))
    return {"builds": records, "flags": flags}
