# SPDX-License-Identifier: GPL-3.0-only
"""Snapshot builders for the tick tests (plain data, no network)."""
import os
import sys
from datetime import datetime, timedelta, timezone
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import block  # noqa: E402
import state as statemod  # noqa: E402
import tick  # noqa: E402

NOW = datetime(2026, 11, 25, 15, 0, tzinfo=timezone.utc)  # a Wednesday, 10:00 ET
OWNER, APP = "owner", "lab-app[bot]"
BOARD = 855
HEAD = "a" * 40
TRUST_KEYS = ("OWNER_LOGIN", "APP_SLUG", "AGENT_APP_SLUG")


def fixture_trust(testcase, owner: str = OWNER, slug: str = "lab") -> None:
    """Pin the trust settings to the fixture's values for one test, whatever the caller's environment holds.

    The real OWNER_LOGIN / APP_SLUG (set in Lab CI) must not leak into tests that build fixtures around
    `owner`. The environment is restored after the test.
    """
    p = mock.patch.dict(os.environ, {"OWNER_LOGIN": owner, "APP_SLUG": slug})
    p.start()
    testcase.addCleanup(p.stop)
    for k in TRUST_KEYS:
        if k not in ("OWNER_LOGIN", "APP_SLUG"):
            os.environ.pop(k, None)


def shipped_cfg() -> dict:
    """The config file as shipped, unpinned."""
    return block.load_config()


def cfg() -> dict:
    """The shipped config with the Workflow Reviewer pinned off, so a scenario sees no reviewer wake; the reviewer's
    own tests turn it on explicitly."""
    c = block.load_config()
    c["workflow_reviewer"] = {**(c.get("workflow_reviewer") or {}), "enabled": False}
    return c


def pre_v3_cfg() -> dict:
    """The shipped config with every v3 flag explicitly off (the pre-v3 baseline)."""
    import copy
    c = copy.deepcopy(cfg())
    for k in ("surfaces", "lead", "owner_answers", "merge_check"):
        c.setdefault(k, {})["enabled"] = False
    c["approval_role_marker"] = False
    c["reviewer_needs_lead"] = False
    return c


def t(minutes_ago: float) -> str:
    return tick.iso(NOW - timedelta(minutes=minutes_ago))


def block_body(paths="engine/a/**", effort="standard", merge="lead", depends="none", release="auto",
               runner="any", order=None, review=None) -> str:
    lines = [f"paths: {paths}", f"effort: {effort}", f"merge: {merge}", f"depends: {depends}",
             f"release: {release}", f"runner: {runner}"]
    if order is not None:
        lines.append(f"order: {order}")
    if review:
        lines.append(f"review: {review}")
    return "Do the thing.\n\n## Task block\n```\n" + "\n".join(lines) + "\n```\n"


def comment(body: str, minutes_ago: float = 5, author: str = APP) -> dict:
    return {"author": author, "body": body, "created_at": t(minutes_ago)}


def issue(n, status="status/ready", body=None, labels=(), author=OWNER, comments=(), label_since=None,
          title=None, updated_minutes_ago=60, last_comment=None, **block_kw) -> dict:
    return {"number": n, "title": title or f"Task {n}", "body": body if body is not None else block_body(**block_kw),
            "labels": ([status] if status else []) + list(labels), "author": author,
            "updated_at": t(updated_minutes_ago), "comments": list(comments), "label_since": label_since or {},
            "last_comment": last_comment, "ready_actor": OWNER,
            # load_snapshot reads comments only for these issues
            "comments_loaded": status in ("status/ready", "status/in-progress")
            or any(lb.startswith("needs/") for lb in labels)}


def run(name="Lab CI", status="completed", conclusion="success", minutes_ago=30, run_id=1) -> dict:
    return {"id": run_id, "name": name, "status": status, "conclusion": conclusion if status == "completed" else None,
            "run_attempt": 1, "created_at": t(minutes_ago), "html_url": f"https://x/runs/{run_id}", "event": "push"}


def pr(n, task_issue, head=HEAD, ref=None, labels=(), runs=None, mergeable="clean", verdict=None, comments=(),
       pushed_minutes_ago=60, author=APP, approval_carry=None, label_since=None, last_comment=None) -> dict:
    return {"number": n, "title": f"PR {n}", "body": f"Closes #{task_issue}" if task_issue else "",
            "labels": list(labels), "author": author, "head_ref": ref or f"task/{task_issue}-x", "head_sha": head,
            "draft": False, "same_repo": True, "updated_at": t(10), "task_issue": task_issue,
            "comments": list(comments), "label_since": label_since or {}, "last_comment": last_comment,
            "runs": [run()] if runs is None else runs, "head_pushed_at": t(pushed_minutes_ago),
            "verdict": verdict, "mergeable_state": mergeable, "approval_carry": approval_carry}


def snapshot(issues=(), prs=(), board_labels=(), state=None, ledger=(), flight=(), deps=None,
             codex_line="", board_comments=()) -> dict:
    return {"owner_login": OWNER, "trusted_logins": [OWNER, APP],
            "board": {"number": BOARD, "body": statemod.render_body("board", state or {}), "labels": list(board_labels)},
            "board_comments": list(board_comments), "codex_line": codex_line, "issues": list(issues),
            "prs": list(prs), "deps": deps or {}, "runs_in_flight": list(flight), "ledger": list(ledger)}


def flight(title: str, workflow=tick.BUILD_WF, status="in_progress") -> dict:
    return {"workflow": workflow, "display_title": title, "status": status, "created_at": t(5)}


def green_status() -> dict:
    return {"state": "success", "description": "Lab CI and 0 optional workflow(s) passed"}


def ops(actions, op=None) -> list[dict]:
    return [a for a in actions if op is None or a["op"] == op]


def labels_added(actions, number=None) -> list[str]:
    return [lb for a in actions if a["op"] == "add_labels" and (number is None or a["number"] == number)
            for lb in a["labels"]]


def apply_to_snapshot(snap: dict, actions: list[dict], new_state: dict, md: str) -> dict:
    """What the snapshot looks like after `apply` ran: labels, comments, statuses, runs, board state."""
    items = {i["number"]: i for i in snap["issues"] + snap["prs"]}
    items[BOARD] = snap["board"]
    for a in actions:
        op = a["op"]
        if op == "add_labels":
            items[a["number"]]["labels"] = sorted(set(items[a["number"]]["labels"]) | set(a["labels"]))
        elif op == "remove_label":
            items[a["number"]]["labels"] = [lb for lb in items[a["number"]]["labels"] if lb != a["label"]]
        elif op == "swap_status":
            item = items[a["number"]]
            item["labels"] = [lb for lb in item["labels"] if not lb.startswith("status/")] + [a["to"]]
        elif op == "comment":
            c = comment(a["body"], 0)
            if a["number"] == BOARD:
                snap["board_comments"].append(c)
            else:
                items[a["number"]].setdefault("comments", []).append(c)
                items[a["number"]]["last_comment"] = {"author": APP, "created_at": c["created_at"]}
        elif op == "set_status":
            for p in snap["prs"]:
                if p["head_sha"] == a["sha"]:
                    p["verdict"] = {"state": a["state"], "description": a["description"]}
        elif op == "dispatch":
            i = a["inputs"]
            title = (f"{i['mode']} #{i['issue']}" + (f" pr {i['pr']}" if i.get("pr") else "")
                     if i.get("mode") in ("build", "fix") else i.get("mode") or f"{i['role']} {i['reason']}")
            if a["workflow"] == tick.ARCH_WF:
                title = f"{i['role']} {i['reason']}"
            snap["runs_in_flight"].append(flight(title, a["workflow"], "queued"))
    snap["board"]["body"] = statemod.render_body(md, new_state)
    return snap
