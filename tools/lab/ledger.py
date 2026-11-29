# SPDX-License-Identifier: GPL-3.0-only
"""The ledger: one JSON line per comment on the ledger issue."""
import json
import re

import block
from gh import is_trusted

LEDGER_MAX = 20_000
_LINE = re.compile(r"```json\s*\n(.*?)\n\s*```", re.S)


def _issue() -> int:
    return int(block.load_config()["ledger_issue"])


def append(gh, line: dict) -> None:
    text = json.dumps(line, separators=(",", ":"), ensure_ascii=False)
    gh.post(f"/repos/{{repo}}/issues/{_issue()}/comments", {"body": "```json\n" + text + "\n```"})


def parse_comment(comment: dict) -> dict | None:
    """The ledger line in one comment, or None (untrusted author, no JSON, not an object)."""
    author = (comment.get("user") or {}).get("login", "")
    if not is_trusted(author):
        return None
    m = _LINE.search(comment.get("body") or "")
    if not m:
        return None
    try:
        line = json.loads(m.group(1))
    except ValueError:
        return None
    if not isinstance(line, dict):
        return None
    line.update(_comment_id=comment["id"], _author=author, _created_at=comment.get("created_at"))
    return line


def read(gh, since_iso: str | None = None) -> list[dict]:
    params = {"since": since_iso} if since_iso else {}
    # The ledger outgrows the default 1000-item cap within weeks; reading only the oldest 1000 would
    # drop the newest lines (the last day, the current week).
    comments = gh.get_all(f"/repos/{{repo}}/issues/{_issue()}/comments", max_items=LEDGER_MAX, **params)
    lines = [ln for ln in map(parse_comment, comments) if ln is not None]
    if since_iso:  # the API filters on updated_at; keep only lines created since
        lines = [ln for ln in lines if (ln["_created_at"] or "") >= since_iso]
    return sorted(lines, key=lambda ln: ln["_comment_id"])
