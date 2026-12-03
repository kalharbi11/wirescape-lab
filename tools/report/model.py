# SPDX-License-Identifier: GPL-3.0-only
"""owner-board/v1 model: envelope, records, repo-qualified IDs, validation.

Contract: docs/workflow/OWNER_BOARD.md sections 1-3. Unknown is None (JSON null), never 0.
Pure functions, no network, no import of tools/lab.
"""
import json
import os
import re

SCHEMA_VERSION = "owner-board/v1"
SECTION_NAMES = (
    "owner_actions", "development", "merges", "milestones", "builds", "owner_tests",
    "local_requests", "modules", "workflow", "usage", "decisions", "resources",
)
STATUSES = ("ok", "partial", "stale", "not_implemented")
OWNER_ACTION_TYPES = ("decision", "testing", "approval", "setup", "deferred", "unknown")
MERGE_CATEGORIES = ("product", "docs", "evidence", "workflow")
TOP_KEYS = ("schema_version", "snapshot_id", "generated_at", "repo_sha", "last_tick", "sources", "sections")
# Top-level keys that must be present but may be null (unknown).
NULLABLE_TOP = ("last_tick",)

_CONFIG_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "config.json")
_ID_RE = re.compile(r"^([a-z][a-z0-9_-]*)#([1-9][0-9]*)$")
_config = None


class ValidationError(ValueError):
    """The document or record breaks the owner-board/v1 contract."""


def load_config(path=None):
    global _config
    if path is not None:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    if _config is None:
        with open(_CONFIG_PATH, encoding="utf-8") as f:
            _config = json.load(f)
    return _config


def repos():
    return load_config()["repos"]


def repo_slug(key):
    try:
        return repos()[key]
    except KeyError:
        raise ValidationError("unknown repo key: %r" % (key,)) from None


def format_id(key, number):
    repo_slug(key)  # rejects unknown keys
    if isinstance(number, bool) or not isinstance(number, int) or number < 1:
        raise ValidationError("issue/PR number must be a positive integer: %r" % (number,))
    return "%s#%d" % (key, number)


make_id = format_id


def parse_id(text):
    """'lab#123' -> ('lab', 123). Rejects malformed text and repo keys not in config."""
    m = _ID_RE.match(text) if isinstance(text, str) else None
    if not m:
        raise ValidationError("malformed id: %r" % (text,))
    repo_slug(m.group(1))
    return m.group(1), int(m.group(2))


def _check_id(value):
    parse_id(value)
    return value


def _one_of(value, allowed, what):
    if value not in allowed:
        raise ValidationError("%s must be one of %s, got %r" % (what, ", ".join(allowed), value))
    return value


# ---- record helpers (section 3 item fields); unknown optional fields default to None ----

def owner_action(id, title, url, type, urgent=None, since=None, conflict=None):
    if urgent not in (True, None):
        raise ValidationError("urgent is true or null, never false or 0")
    return {
        "id": _check_id(id), "title": title, "url": url,
        "type": _one_of(type, OWNER_ACTION_TYPES, "type"),
        "urgent": urgent, "since": since,
        "conflict": [list(p) for p in (conflict or [])],
    }


def merge(id, title, summary, merged_at, merge_sha, category, url):
    return {
        "id": _check_id(id), "title": title, "summary": summary, "merged_at": merged_at,
        "merge_sha": merge_sha, "category": _one_of(category, MERGE_CATEGORIES, "category"), "url": url,
    }


def build(alias, candidate=None, device_tested=None, owner_confirmed=None, relay=None, conflicts=None):
    if alias not in load_config()["devices"]:
        raise ValidationError("unknown device alias: %r" % (alias,))
    return {
        "device": alias, "candidate": candidate, "device_tested": device_tested,
        "owner_confirmed": owner_confirmed, "relay": relay, "conflicts": list(conflicts or []),
    }


def source(id, fresh_at=None, ok=True, error=None):
    return {"id": id, "fresh_at": fresh_at, "ok": ok, "error": error}


def section(status, items=None, fresh_at=None):
    return {"status": _one_of(status, STATUSES, "status"), "fresh_at": fresh_at, "items": list(items or [])}


def document(generated_at, repo_sha, last_tick=None, sources=None, sections=None):
    return {
        "schema_version": SCHEMA_VERSION,
        "snapshot_id": "%s-%s" % (generated_at, repo_sha[:7]),
        "generated_at": generated_at, "repo_sha": repo_sha, "last_tick": last_tick,
        "sources": list(sources or []), "sections": dict(sections or {}),
    }


# ---- validation ----

def _has_zero(value):
    if isinstance(value, bool):
        return False
    if isinstance(value, (int, float)):
        return value == 0
    if isinstance(value, dict):
        return any(_has_zero(v) for v in value.values())
    if isinstance(value, (list, tuple)):
        return any(_has_zero(v) for v in value)
    return False


def validate(doc):
    """Raise ValidationError on the first contract break; return doc when it is valid.

    Failed-source rule: a section is 'affected' when its name or its optional `sources` list names a
    source with ok == false, or when its status is `stale`. An affected section must not carry a 0
    anywhere in its items (unknown is null), and a failed-source section cannot be `ok` with no items.
    """
    if not isinstance(doc, dict):
        raise ValidationError("document must be an object")
    for k in TOP_KEYS:
        if k not in doc:
            raise ValidationError("missing top-level key: %s" % k)
        if doc[k] is None and k not in NULLABLE_TOP:
            raise ValidationError("%s must not be null" % k)
    if doc["schema_version"] != SCHEMA_VERSION:
        raise ValidationError("schema_version must be %r, got %r" % (SCHEMA_VERSION, doc["schema_version"]))
    if not isinstance(doc["sources"], list) or not isinstance(doc["sections"], dict):
        raise ValidationError("sources must be a list and sections an object")

    failed = set()
    for s in doc["sources"]:
        if not isinstance(s, dict) or not isinstance(s.get("id"), str) or not isinstance(s.get("ok"), bool):
            raise ValidationError("each source needs a string id and a boolean ok")
        for k in ("fresh_at", "error"):
            if k not in s:
                raise ValidationError("source %s missing %s" % (s["id"], k))
        if not s["ok"]:
            failed.add(s["id"])
            if not s["error"]:
                raise ValidationError("failed source %s needs a non-empty error" % s["id"])

    for name, sec in doc["sections"].items():
        if name not in SECTION_NAMES:
            raise ValidationError("unknown section name: %r" % (name,))
        if not isinstance(sec, dict):
            raise ValidationError("section %s must be an object" % name)
        _one_of(sec.get("status"), STATUSES, "section %s status" % name)
        for k in ("fresh_at", "items"):
            if k not in sec:
                raise ValidationError("section %s missing %s" % (name, k))
        if not isinstance(sec["items"], list):
            raise ValidationError("section %s items must be a list" % name)
        hit = failed & ({name} | set(sec.get("sources") or []))
        if hit and sec["status"] == "ok" and not sec["items"]:
            raise ValidationError("section %s is ok but empty although source %s failed" % (name, sorted(hit)[0]))
        if (hit or sec["status"] == "stale") and _has_zero(sec["items"]):
            raise ValidationError("section %s has 0 where a source failed or data is stale; use null" % name)
    return doc
