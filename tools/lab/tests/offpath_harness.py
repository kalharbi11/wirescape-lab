# SPDX-License-Identifier: GPL-3.0-only
"""Deterministic inputs for the architect_pack off-path byte test (#1235).

`run(module, role)` runs `module.main` against fake GitHub data, a fixed clock and a fixed config, and
returns {relative path: text} for every file written. fixtures/offpath_pack/ was produced by running
the PRE-CHANGE architect_pack.py through this function (see fixtures/offpath_pack/NOTE.md). It must never
be regenerated from the changed code."""
import json
import os
import subprocess
import tempfile
from datetime import datetime, timezone
from unittest import mock

import block
from state import render_body

FIXED_NOW = datetime(2026, 12, 2, 12, 0, 0, tzinfo=timezone.utc)
WORK = "/fixture/work"
OUT_TOKEN = "<OUT>"
SHA = "a" * 40
TASK_BODY = ("Task text.\n\n## Task block\n\n```\npaths: engine/a/**\neffort: standard\nmerge: lead\ndepends: none\n"
             "release: auto\nrunner: any\n```\n")
BOARD_STATE = {"architect": {"last_run_at": "2026-12-02T08:00:00Z"}, "lead": {"failed_launches": 0}}
CODEX_LINE = "codex: state=online; last_seen=2026-12-02T11:58:00Z"


def user(login="owner"):
    return {"login": login}


def label(*names):
    return [{"name": n} for n in names]


ISSUES = [
    {"number": 1, "title": "Board", "body": "", "labels": [], "user": user(), "created_at": "2026-12-01T00:00:00Z"},
    {"number": 10, "title": "Task ten", "body": TASK_BODY, "labels": label("status/review"), "user": user(),
     "created_at": "2026-12-01T09:00:00Z"},
    {"number": 11, "title": "Question for the Architect", "body": "Please decide A or B.\n",
     "labels": label("needs/architect"), "user": user(), "created_at": "2026-12-02T09:00:00Z"},
    {"number": 12, "title": "W: ten", "body": "Closes #10\n", "labels": label("needs/architect", "fix-round/1"),
     "user": user(), "created_at": "2026-12-02T10:00:00Z", "pull_request": {}},
    {"number": 13, "title": "Lead item", "body": "x", "labels": label("needs/lead"), "user": user(),
     "created_at": "2026-12-02T10:30:00Z"},
]
PR12 = {"number": 12, "head": {"sha": SHA, "ref": "task/10-ten", "repo": {"full_name": "o/r"}},
        "base": {"repo": {"full_name": "o/r"}}, "mergeable_state": "clean", "user": user(),
        "body": "Closes #10\n"}
COMMENTS = {
    11: [{"id": 501, "body": "Handoff: nothing.", "user": user(), "created_at": "2026-12-02T09:30:00Z"}],
    12: [{"id": 502, "body": "**Handoff** (head aaaa)\n\n**Status:** done", "user": user(),
          "created_at": "2026-12-02T10:10:00Z"},
         {"id": 503, "body": "note from a stranger", "user": user("stranger"), "created_at": "2026-12-02T10:20:00Z"}],
    2: [{"id": 601, "body": '```json\n{"kind":"job","role":"builder","issue":10,"t":"2026-12-02T09:00:00Z","model":"sonnet","num_turns":7,"tokens":{"input":100,"output":50},"cost_usd":0.25,"outcome":"done"}\n```',
         "user": user(), "created_at": "2026-12-02T09:00:00Z"}],
}


class Fake:
    def get(self, path, **kw):
        if path.endswith("/issues/1"):
            return {"number": 1, "body": render_body("# Board\n\nOne open item.", BOARD_STATE), "user": user(),
                    "labels": []}
        if path.endswith("/issues/3"):
            return {"number": 3, "body": CODEX_LINE + "\nmore", "user": user(), "labels": []}
        if path.endswith("/issues/10"):
            return {"number": 10, "title": "Task ten", "body": TASK_BODY, "user": user(), "labels": []}
        if path == "/repos/{repo}/pulls":
            return [{"number": 12, "updated_at": "2026-12-02T10:20:00Z"}]
        if path.endswith("/pulls/12"):
            return PR12
        if path.endswith(f"/commits/{SHA}/status"):
            return {"statuses": [{"context": "lab/verdict", "state": "pending", "description": "waiting"}]}
        raise AssertionError("unexpected get " + path)

    def get_all(self, path, **kw):
        if path.endswith("/issues") and kw.get("state") == "open":
            return ISSUES
        if path.endswith("/actions/runs"):
            return [{"name": "lab", "status": "completed", "conclusion": "success", "created_at": "2026-12-02T10:05:00Z"}]
        if path.endswith("/pulls/12/files"):
            return [{"filename": "tools/lab/x.py", "additions": 3, "deletions": 1}]
        for n, rows in COMMENTS.items():
            if path.endswith(f"/issues/{n}/comments"):
                return rows
        return []


class Clock(datetime):
    @classmethod
    def now(cls, tz=None):
        return FIXED_NOW


def config(**extra):
    c = dict(block.load_config(), board_issue=1, ledger_issue=2, codex_issue=3, **extra)
    c["surfaces"] = {"enabled": False}
    c["architect"] = {"model": "opus", "max_turns": 50, "budget_usd": 5}
    c["lead"] = {"enabled": False, "model": "sonnet", "max_turns": 100, "budget_usd": 10}
    return c


def run(module, role):
    """Run module.main for `role`; every file written under out/ (and the prompt) as {rel path: text}."""
    failed = subprocess.CompletedProcess([], 1, b"", b"")
    with tempfile.TemporaryDirectory() as out, mock.patch.object(module.ghmod, "GitHub", return_value=Fake()), \
            mock.patch.object(module.block, "load_config", return_value=config()), \
            mock.patch.dict(os.environ, {"OWNER_LOGIN": "owner", "APP_SLUG": "lab-app"}), \
            mock.patch.object(module, "datetime", Clock), mock.patch.object(module, "git", return_value=failed):
        module.main(["--out", out, "--work", WORK, "--role", role, "--reason", "fixture"])
        files = {}
        for root, _, names in os.walk(out):
            for name in names:
                path = os.path.join(root, name)
                with open(path, encoding="utf-8") as handle:
                    files[os.path.relpath(path, out).replace(os.sep, "/")] = handle.read().replace(out, OUT_TOKEN)
        return files


def dump(files, dest):
    for rel, text in files.items():
        path = os.path.join(dest, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="") as handle:
            handle.write(text)
    with open(os.path.join(dest, "FILES.json"), "w", encoding="utf-8") as handle:
        json.dump(sorted(files), handle, indent=1)
        handle.write("\n")
