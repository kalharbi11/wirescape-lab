# SPDX-License-Identifier: GPL-3.0-only
"""Board state: JSON kept in the board issue body between `<!-- lab-state` and `-->`."""
import json

START = "<!-- lab-state"
END = "-->"


def read_state(body: str) -> dict:
    body = body or ""
    i = body.rfind(START)  # the last marker: the state block is always written at the end
    if i < 0:
        return {}
    j = body.find(END, i + len(START))
    if j < 0:
        return {}
    try:
        state = json.loads(body[i + len(START):j])
    except ValueError:
        return {}
    return state if isinstance(state, dict) else {}


def human_part(body: str) -> str:
    body = body or ""
    i = body.rfind(START)
    return (body[:i] if i >= 0 else body).rstrip()


def render_body(human_markdown: str, state: dict) -> str:
    # ">" occurs only inside JSON strings, so escaping it keeps any "-->" from ending the comment.
    text = json.dumps(state, indent=1, sort_keys=True, ensure_ascii=False).replace(">", "\\u003e")
    return f"{human_markdown.rstrip()}\n\n{START}\n{text}\n{END}\n"
