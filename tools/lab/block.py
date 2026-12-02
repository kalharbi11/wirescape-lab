# SPDX-License-Identifier: GPL-3.0-only
"""The task block (proposal 0027 §3), path globs, and config loading."""
import copy
import json
import os
import re
from dataclasses import dataclass, field

_CONFIG_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "config.json")
_CONFIG: dict | None = None
_ENV_OVERRIDES = {"AGENT_SLOTS": ("slots", int), "AGENT_WEEKLY_TOKEN_CAP": ("weekly_token_cap", int),
                  "AGENT_MAX_JOBS_PER_DAY": ("max_jobs_per_day", int)}


def load_config() -> dict:
    """config.json plus the positive AGENT_* environment overrides."""
    global _CONFIG
    if _CONFIG is None:
        with open(_CONFIG_PATH, encoding="utf-8") as f:
            cfg = json.load(f)
        for env, (key, kind) in _ENV_OVERRIDES.items():
            value = os.environ.get(env, "").strip()
            if value and kind(value) > 0:  # an empty, zero or negative override means: use config
                cfg[key] = kind(value)
        _CONFIG = cfg
    return copy.deepcopy(_CONFIG)


ENUMS = {"effort": ("light", "standard", "heavy"), "merge": ("lead", "architect"),
         "release": ("auto", "architect", "owner"), "runner": ("any", "cloud", "local", "pi", "windows"),
         "review": ("none", "design", "design-gate")}
LIST_KEYS = ("paths", "read_first", "inputs")
KEYS = set(ENUMS) | set(LIST_KEYS) | {"must_pass", "done_when", "depends", "order"}
REQUIRED = ("paths", "effort", "merge")
_HEADING = re.compile(r"^##\s+task block\s*$", re.I)
_FENCE = re.compile(r"^\s*(```+|~~~+)")
# A comment is "#" after whitespace; "#12" (an issue reference) is not a comment.
_COMMENT = re.compile(r"\s+#(?!\d).*$")
_DEP = re.compile(r"^#?(\d+)$")


@dataclass
class Block:
    paths: list[str]
    read_first: list[str] = field(default_factory=list)
    must_pass: list[str] = field(default_factory=list)
    done_when: str = ""
    effort: str = "standard"
    merge: str = "architect"
    depends: list[int] = field(default_factory=list)
    release: str = "auto"
    runner: str = "any"
    order: int = 500
    inputs: list[str] = field(default_factory=list)
    review: str = "none"


_VENUES = {"local": "windows", "windows": "windows", "pi": "pi", "cloud": "hosted", "any": "any"}


def venue_of(runner: str) -> str:
    """Where a runner value runs: local is the old name for windows."""
    return _VENUES[runner]


def _block_lines(body: str) -> list[str] | None:
    lines = (body or "").splitlines()
    for i, line in enumerate(lines):
        if not _HEADING.match(line.strip()):
            continue
        for j in range(i + 1, len(lines)):
            m = _FENCE.match(lines[j])
            if not m:
                continue
            fence = m.group(1)
            for k in range(j + 1, len(lines)):
                if lines[k].strip().startswith(fence[0] * len(fence)):
                    return lines[j + 1:k]
            return None  # unclosed fence
        return None
    return None


def _python_list(value: str) -> bool:
    """A Python-list form for a list key: '[...]' or quoted items (#965; run 85 stuck #961 and #962 on it)."""
    items = [v.strip() for v in value.split(",")]
    return value.strip().startswith("[") or any(len(v) > 1 and v[0] in "'\"" and v[-1] == v[0] for v in items)


def parse_block(body: str) -> tuple[Block | None, list[str]]:
    lines = _block_lines(body)
    if lines is None:
        return None, ["no task block (a fenced block under '## Task block')"]
    errors: list[str] = []
    config = load_config()
    worker_on = bool(config.get("worker", {}).get("enabled", False))
    values: dict = {"must_pass": []}
    for raw in lines:
        if not raw.strip() or raw.lstrip().startswith("#"):
            continue
        key, sep, value = raw.partition(":")
        key = re.sub(r"[\s_]+", "_", key.strip().lower())
        if not sep or key not in KEYS:
            errors.append(f"unknown key: {raw.strip()[:60]}")
            continue
        if key == "must_pass":
            if value.strip().startswith(("['", '["')):
                errors.append(f"bad {key}: write plain comma-separated values, not a list")
                continue
            if value.strip():
                values["must_pass"].append(value.strip())
            continue
        if key in values:
            errors.append(f"duplicate key: {key}")
            continue
        value = _COMMENT.sub("", value).strip()
        if key in ENUMS:
            value = value.lower()
            if value not in ENUMS[key]:
                errors.append(f"bad {key}: {value!r} (one of {', '.join(ENUMS[key])})")
                continue
            if key == "runner" and value in ("pi", "windows") and not worker_on:
                errors.append(f"runner {value} needs the worker (Stage 6)")
                continue
        elif key in LIST_KEYS:
            if _python_list(value):
                errors.append(f"bad {key}: write plain comma-separated values, not a list")
                continue
            value = [v.strip() for v in value.split(",") if v.strip()]
        elif key == "depends":
            deps = []
            for item in ([] if value.lower() in ("", "none") else value.split(",")):
                m = _DEP.match(item.strip())
                if m:
                    deps.append(int(m.group(1)))
                else:
                    errors.append(f"bad depends item: {item.strip()!r}")
            value = deps
        elif key == "order":
            try:
                value = int(value)
            except ValueError:
                errors.append(f"bad order: {value!r}")
                continue
        values[key] = value
    for key in REQUIRED:
        if key not in values and not any(e.startswith(f"bad {key}") for e in errors):
            errors.append(f"missing key: {key}")
    if "paths" in values and not values["paths"]:
        errors.append("empty paths")
    if errors:
        return None, errors
    block = Block(**values)
    if touches(block.paths, config["control_paths"]) and block.merge != "architect":
        return None, ["control paths need merge: architect"]
    return block, []


def _glob_re(pattern: str) -> re.Pattern:
    out, i = "", 0
    while i < len(pattern):
        if pattern.startswith("**/", i):
            out, i = out + "(?:.*/)?", i + 3
        elif pattern.startswith("**", i):
            out, i = out + ".*", i + 2
        elif pattern[i] == "*":
            out, i = out + "[^/]*", i + 1
        elif pattern[i] == "?":
            out, i = out + "[^/]", i + 1
        else:
            out, i = out + re.escape(pattern[i]), i + 1
    return re.compile(out + r"\Z")


def glob_match(path: str, pattern: str) -> bool:
    return bool(_glob_re(pattern).match(path))


def _literal_prefix(glob: str) -> str:
    m = re.search(r"[*?\[]", glob)
    return glob[:m.start()] if m else glob


def _pair_overlap(x: str, y: str) -> bool:
    px, py = _literal_prefix(x), _literal_prefix(y)
    return x == y or px.startswith(py) or py.startswith(px)


def paths_overlap(a: list[str], b: list[str]) -> bool:
    """Conservative: true when the two glob sets could name a common file."""
    return any(_pair_overlap(x, y) for x in a for y in b)


def touches(paths: list[str], patterns: list[str]) -> bool:
    return paths_overlap(paths, patterns)
