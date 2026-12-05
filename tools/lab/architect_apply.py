# SPDX-License-Identifier: GPL-3.0-only
"""After an Architect, Lead or reviewer run: validate and apply actions.json, open the docs PR, clear the lock.

Runs in job 2 with the App token. Everything from job 1 (actions.json, report.md, summary.md,
usage.json, handoff.md, pack/items.json) is untrusted data: every action is validated against
GitHub's current state before any is applied, and the pack's item set is re-derived from GitHub.
The ledger line, the board state and the lock removal happen even when an earlier step fails.
"""
import argparse
import os
import re
import sys
from collections import Counter
from datetime import datetime, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import architect_pack  # noqa: E402
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import ledger  # noqa: E402
import verdict  # noqa: E402
from paths_check import check as paths_outside  # noqa: E402
from prepare import first_closes  # noqa: E402
from publish import (ATTENTION_LABEL, HEALTH_ISSUE, health_issue, neutralise, pr_body_text,  # noqa: E402
                     report_attention, sanitise_usage)
from safeio import (add_labels, changed_files, comment, et_date, history_files, now_iso, push_head,  # noqa: E402
                    read_capped, read_json_capped, remove_label, summary, swap_status)
from state import human_part, read_state, render_body  # noqa: E402

CAPS = {"actions": 500_000, "report": 20_000, "summary": 1_000, "handoff": 20_000, "usage": 200_000,
        "items": 500_000}
MAX_BODY, MAX_ACTIONS, MAX_TITLE = 20_000, 100, 200
SHA40 = re.compile(r"^[0-9a-f]{40}$")
# Comments Tick or the scripts read as commands; only the matching action may write them.
CONTROL_PREFIXES = ("approved for merge", "claimed:", "released:", "infra:", "unrelated:", "changes requested:",
                    "lead claim:", "handoff:", "**handoff", "dispatch request", "workflow report",
                    "urgent acknowledged")
ARCHITECT_OPS = {"approve", "request_changes", "comment", "set_labels", "create_issue", "update_issue",
                 "close_issue", "reset_attempts", "set_flag", "report_attention"}
LEAD_OPS = ARCHITECT_OPS
# The Architect's own ops (0037 §2, §4): a request Tick serves first on its next pass; in an urgent run, taking
# responsibility for the incident (WH3).
ARCHITECT_ONLY_OPS = {"dispatch", "ack_urgent"}
URGENT_LABEL = "urgent-architect"
RECOVERING = "health/recovering"
MAX_INCIDENT = 200
DISPATCH_ROLES = ("builder", "fixer", "lead", "reviewer", "review", "workflow", "architect")
MAX_DISPATCH, MAX_REASON, MAX_PENDING = 10, 500, 20
REVIEWER_OPS = {"comment", "set_labels", "create_issue", "request_changes", "report_attention"}
# The Workflow Reviewer (0037 §3, WH4): one assessment and the state label on the health issue, and report acks.
WORKFLOW_OPS = {"comment", "set_labels", "ack_attention"}
HEALTH_LABELS = ("health/stable", "health/degraded", "health/critical", "health/recovering")
ACK_PREFIX = "Workflow report acknowledged"  # a control prefix ("workflow report"): only ack_attention writes it
REVIEWER_ADD = {"needs/owner", "needs/architect", "design-reviewed"}
REVIEWER_REMOVE = {"needs/design-review"}
REVIEWER_CREATE_LABELS = {"owner-reviews", "owner-decides", "needs/owner", "design-proposal"}
ARCHITECT_CREATE_EXTRA = {"owner-reviews", "owner-decides", "design-proposal"}
# The Lead never adds needs/lead and never removes needs/architect (0034 §3.2, §6.4).
LEAD_ADD = {"needs/architect", "needs/owner", "needs/design-review"}
LEAD_REMOVE = {"needs/lead"}
# A Lead approval is held when its own batch also routes the PR to someone else (review of #1187).
LEAD_HOLDS = {"needs/architect", "needs/owner", "needs/design-review"}
OWNER_MERGE_PATHS = [".github/**", ".claude/**", "docs/roles/**", "AGENTS.md", "CLAUDE.md", "CODEX.md"]
DESIGN_RECORD_PATHS = ["proposals/**", "docs/workflow/STANDING.md", "docs/context/CONSTRAINTS.md",
                       "docs/workflow/milestones/**"]
LEAD_DOC_PATHS = ["docs/workflow/TASKS.md", "docs/workflow/CURRENT.md", "facts/**"]
MAX_PR_FILES = 3000
# A PR the Lead or Architect may close as superseded (A241): its head ref starts with one of these.
CLOSABLE_PR_REFS = ("lead/run-", "architect/run-")
# Only the apply step writes this line, on an approval; model-written text that holds it is refused.
ROLE_MARKER = "Lab role: "
MARKER_TEXT = re.compile(r"(?im)^\s*lab[ -]?role\s*:")
ROLE_LINE = re.compile(r"^Lab role: ([a-z]+)$")
TASK_HEADING = re.compile(r"(?im)^\s*##\s*task block\s*$")
SIGNERS = {"architect": "claude-architect", "lead": "claude-lead", "reviewer": "claude-reviewer",
           "review": "claude-review", "workflow": "claude-workflow-reviewer"}
REVIEW_OPS = {"review", "prep", "report_attention"}
REVIEWED_LINE = re.compile(r"^Reviewed ([0-9a-f]{7}): ok$")
NUMBERED_LIST = re.compile(r"\A[ \t]*\r?\n(?:[ \t]*\r?\n)*[ \t]*1[.)][ \t]+\S")
_MARKER_LINE = re.compile(r"^Reviewed ([0-9a-f]{7,40}): (ok|changes requested)$")


def review_marker(body, head) -> str | None:
    """The one parser of the independent-review marker (W2o). `"ok"` or `"changes"` when `body` holds
    `Reviewed <sha7>: ok` / `Reviewed <sha7>: changes requested` on a line of its own for the exact head
    `head`, else None. A line inside a `>` quote or a code fence never counts. The caller has already
    checked the author is trusted. The last matching line wins."""
    found, fence = None, None
    for line in (body or "").splitlines():
        s = line.strip()
        if fence:
            if s and set(s) == {fence[0]} and len(s) >= len(fence):
                fence = None
            continue
        if s.startswith(("```", "~~~")):
            fence = s[:len(s) - len(s.lstrip(s[0]))]
            continue
        if s.startswith(">"):
            continue
        m = _MARKER_LINE.match(line.rstrip())
        if m and head and head.startswith(m.group(1)):
            found = "ok" if m.group(2) == "ok" else "changes"
    return found


def duplicate_review(gh, a, ctx) -> str | None:
    """Just before a `review` or `prep` post (W2o): re-read the item; a reason to skip when a passing,
    changes-requested or prep comment for the same head is already there, else None."""
    import tick  # lazily: tick imports this module
    if a["op"] == "prep":
        since, comments, _, _ = tick._timeline(gh, a["number"])
        held = [since.get(lb) or "" for lb in ctx["info"][a["number"]]["labels"] if lb in ("needs/architect", "needs/lead")]
        if tick.issue_prepped(max(held, default=""), comments):
            return f"prep: #{a['number']} already has a Review prep: comment"
        return None
    head = ctx["info"][a["pr"]]["head_sha"]
    comments = tick._timeline(gh, a["pr"])[1]
    pushed = gh.get(f"/repos/{{repo}}/git/commits/{head}")["committer"]["date"]
    if tick.head_reviewed(head, pushed, comments):
        return f"review: #{a['pr']} already has a review for {head[:7]}"
    return None


# Pure validation --------------------------------------------------------------------------------

def _int(v):
    return v if isinstance(v, int) and not isinstance(v, bool) and v > 0 else None


def _body(v, required=True):
    if v is None and not required:
        return ""
    if not isinstance(v, str) or (required and not v.strip()):
        return None
    return v if len(v) <= MAX_BODY else None


def _title(v):
    return v.strip() if isinstance(v, str) and v.strip() and "\n" not in v and len(v) <= MAX_TITLE else None


def _labels(v):
    if v is None:
        return []
    if not isinstance(v, list) or len(v) > 10 or not all(isinstance(x, str) and 0 < len(x) <= 50 for x in v):
        return None
    return list(dict.fromkeys(v))


def _control(text):
    return text.lstrip().lower().startswith(CONTROL_PREFIXES)


def check_action(a, role, pack, ctx, done):
    """One action -> (normalised action, None) or (None, reason). `done` tracks per-PR verdict ops."""
    if not isinstance(a, dict) or not isinstance(a.get("op"), str):
        return None, "not an object with an op"
    op = a["op"]
    allowed = {"architect": ARCHITECT_OPS | ARCHITECT_ONLY_OPS, "lead": LEAD_OPS, "reviewer": REVIEWER_OPS,
               "review": REVIEW_OPS, "workflow": WORKFLOW_OPS}.get(role, set())  # an unknown role gets nothing (F15)
    if op not in allowed:
        return None, f"op {op[:30]!r} is not allowed for the {str(role)[:30]}"
    for key in ("body", "note", "comment", "reason", "evidence", "plan", "incident"):
        if isinstance(a.get(key), str) and MARKER_TEXT.search(a[key]):
            return None, f"{op}: model-written text may not hold a `{ROLE_MARKER.strip()}` line"
    special = ctx["special"]

    def target(key, kind=None, in_pack=False):
        n = _int(a.get(key))
        if n is None:
            return None, f"{op}: bad {key}"
        if n in special:
            return None, f"{op}: #{n} is the board, ledger or Codex issue"
        info = ctx["info"].get(n)
        if not info:
            return None, f"{op}: #{n} not found"
        if kind == "pr" and not info["is_pr"]:
            return None, f"{op}: #{n} is not a pull request"
        if kind == "issue" and info["is_pr"]:
            return None, f"{op}: #{n} is a pull request"
        if in_pack and n not in pack:
            return None, f"{op}: #{n} is not an item of this run"
        return info, None

    if role == "workflow":
        return check_workflow_reviewer(a, op, target, ctx, done)
    if op in ("dispatch", "report_attention"):
        return check_workflow_op(a, op, role, target, ctx, done)
    if op == "ack_urgent":
        return check_ack(a, ctx, done)
    if role == "review":
        return check_review(a, op, target, done)
    if op == "approve":
        info, err = target("pr", "pr", in_pack=True)
        if err:
            return None, err
        sha, note = a.get("sha"), _body(a.get("note"), required=False)
        if note is None:
            return None, "approve: bad note"
        if info["state"] != "open" or not info["trusted"]:
            return None, f"approve: #{info['number']} is not an open PR by a trusted author"
        if not isinstance(sha, str) or not SHA40.match(sha) or sha != info["head_sha"]:
            return None, f"approve: #{info['number']} sha is not the current head"
        if not info["green"]:
            return None, f"approve: #{info['number']} verdict is not green"
        if role == "lead":
            err = lead_approve_refusal(info, ctx)
            if err:
                return None, err
        if info["number"] in done:
            return None, f"approve: #{info['number']} already has a verdict action in this run"
        done.add(info["number"])
        return {"op": op, "pr": info["number"], "sha": sha, "note": note}, None
    if op == "request_changes":
        info, err = target("pr", "pr", in_pack=True)
        if err:
            return None, err
        body = _body(a.get("body"))
        if body is None:
            return None, "request_changes: bad body"
        if info["state"] != "open" or not info["trusted"]:
            return None, f"request_changes: #{info['number']} is not an open PR by a trusted author"
        if role == "reviewer" and (info["review"] != "design-gate" or "design-changes" in info["labels"]):
            return None, f"request_changes: #{info['number']} is not a gate PR without design-changes"
        if info["number"] in done:
            return None, f"request_changes: #{info['number']} already has a verdict action in this run"
        done.add(info["number"])
        return {"op": op, "pr": info["number"], "body": body}, None
    if op == "comment":
        info, err = target("number", in_pack=role == "reviewer")
        if err:
            return None, err
        body = _body(a.get("body"))
        if body is None or _control(body):
            return None, "comment: bad body (empty, too long, or a control prefix)"
        if role not in ("architect", "lead") and body.lstrip().lower().startswith("merge main:"):
            return None, "comment: `Merge main:` is the Architect's or the Lead's"
        return {"op": op, "number": info["number"], "body": body}, None
    if op == "set_labels":
        info, err = target("number", in_pack=role == "reviewer")
        if err:
            return None, err
        add, remove = _labels(a.get("add")), _labels(a.get("remove"))
        if add is None or remove is None or not (add or remove):
            return None, "set_labels: bad add/remove lists"
        if role == "architect":
            if not all(x.startswith(("status/", "needs/")) for x in add + remove):
                return None, "set_labels: only status/* and needs/* labels"
        elif role == "lead":
            if not all(x in LEAD_ADD or x.startswith("status/") for x in add) or \
                    not all(x in LEAD_REMOVE or x.startswith("status/") for x in remove):
                return None, "set_labels: label not allowed for the lead"
        elif not set(add) <= REVIEWER_ADD | ({"needs/lead"} if ctx.get("reviewer_needs_lead") else set()) \
                or not set(remove) <= REVIEWER_REMOVE:
            return None, "set_labels: label not allowed for the reviewer"
        statuses = [x for x in add if x.startswith("status/")]
        if len(statuses) > 1 or set(add) & set(remove):
            return None, "set_labels: more than one status, or a label both added and removed"
        return {"op": op, "number": info["number"], "add": add, "remove": remove, "labels": info["labels"]}, None
    if op == "create_issue":
        title, body, labels = _title(a.get("title")), _body(a.get("body")), _labels(a.get("labels"))
        if title is None or body is None or labels is None:
            return None, "create_issue: bad title, body or labels"
        if role == "reviewer":
            if not set(labels) <= REVIEWER_CREATE_LABELS:
                return None, "create_issue: label not allowed for the reviewer"
            if not title.startswith(("Owner review:", "Design proposal:")):
                return None, "create_issue: title must start with Owner review: or Design proposal:"
            if TASK_HEADING.search(body):
                return None, "create_issue: the reviewer cannot file a task block"
        else:
            if not all(x in ("status/queued", "status/ready", "status/blocked") or x.startswith("needs/") or x in ARCHITECT_CREATE_EXTRA
                       for x in labels):
                return None, "create_issue: label not allowed"
            if len([x for x in labels if x.startswith("status/")]) > 1:
                return None, "create_issue: more than one status label"
            if any(x.startswith("status/") for x in labels):
                _, errors = block.parse_block(body)
                if errors:
                    return None, "create_issue: invalid task block: " + "; ".join(errors)[:150]
        return {"op": op, "title": title, "body": body, "labels": labels}, None
    if op == "update_issue":
        info, err = target("number", "issue")
        if err:
            return None, err
        title = _title(a.get("title")) if a.get("title") is not None else ""
        body = _body(a.get("body")) if a.get("body") is not None else ""
        if title is None or body is None or not (title or body):
            return None, "update_issue: bad or missing title/body"
        if not info["trusted"]:
            return None, f"update_issue: #{info['number']} author is not trusted"
        if body and any(x.startswith("status/") for x in info["labels"]):
            _, errors = block.parse_block(body)
            if errors:
                return None, "update_issue: the body must keep a valid task block: " + "; ".join(errors)[:150]
        out = {"op": op, "number": info["number"]}
        out.update({k: v for k, v in (("title", title), ("body", body)) if v})
        return out, None
    if op == "close_issue":
        info, err = target("number")
        if err:
            return None, err
        if info["is_pr"] and not (info["trusted"] and str(info.get("head_ref") or "").startswith(CLOSABLE_PR_REFS)):
            return None, f"{op}: #{info['number']} is a pull request"
        reason, note = a.get("reason"), _body(a.get("comment"), required=False)
        if reason not in ("completed", "not_planned") or note is None or (note and _control(note)):
            return None, "close_issue: bad reason or comment"
        if info["state"] != "open":
            return None, f"close_issue: #{info['number']} is not open"
        return {"op": op, "number": info["number"], "reason": reason, "comment": note}, None
    if op == "reset_attempts":
        info, err = target("number", "issue")
        if err:
            return None, err
        if info["state"] != "open" or not info["trusted"]:
            return None, f"reset_attempts: #{info['number']} is not an open trusted issue"
        return {"op": op, "number": info["number"], "labels": info["labels"]}, None
    # set_flag
    if a.get("name") != "queue_exhausted" or not isinstance(a.get("value"), bool):
        return None, "set_flag: only queue_exhausted with a true/false value"
    return {"op": op, "name": "queue_exhausted", "value": a["value"]}, None


def lead_approve_refusal(info, ctx):
    """Why the Lead may not approve this PR, or None (0034 §6.4): Architect-only items, protected or design-record files."""
    n = info["number"]
    if "needs/architect" in info["labels"]:
        return f"approve: #{n} carries needs/architect (the Architect's)"
    files = info.get("files")
    if not isinstance(files, list):
        return f"approve: #{n} changed files could not be read in full"
    for name, globs in (("protected", ctx.get("owner_merge_paths", OWNER_MERGE_PATHS)),
                        ("design record", ctx.get("design_record_paths", DESIGN_RECORD_PATHS))):
        hit = sorted(f for f in files if any(block.glob_match(f, g) for g in globs))
        if hit:
            return f"approve: #{n} changes {name} file(s), the Lead may not approve: " + \
                ", ".join(f"`{f.replace('`', '')[:100]}`" for f in hit[:5])
    return None


def check_workflow_op(a, op, role, target, ctx, done):
    """`dispatch` (the Architect's) and `report_attention` (every hosted role) (0037 §2, §7).
    `done` takes ("dispatch", role, n) and ("attention", n) keys beside the verdict ops' numbers."""
    if op == "report_attention":
        health = ctx.get("health_issue", HEALTH_ISSUE)
        if _int(a.get("number")) == health:
            return None, f"report_attention: never on the health issue #{health}"
        info, err = target("number", in_pack=role in ("reviewer", "review"))
        if err:
            return None, err
        n, evidence = info["number"], _body(a.get("evidence"))
        if evidence is None:
            return None, "report_attention: bad evidence (empty or too long)"
        if info["state"] != "open":
            return None, f"report_attention: #{n} is not open"
        if ("attention", n) in done:
            return None, f"report_attention: #{n} already has a report in this run"
        done.add(("attention", n))
        return {"op": op, "number": n, "evidence": evidence}, None
    kind, reason = a.get("role"), a.get("reason")
    if kind not in DISPATCH_ROLES:
        return None, "dispatch: role must be one of " + ", ".join(DISPATCH_ROLES)
    reason = " ".join(reason.split()) if isinstance(reason, str) else ""
    if not reason or len(reason) > MAX_REASON:
        return None, f"dispatch: bad reason (empty or over {MAX_REASON} characters)"
    # A builder starts a task issue and a fixer works on a PR; the other runs only name the item they are for.
    info, err = target("number", {"builder": "issue", "fixer": "pr"}.get(kind))
    if err:
        return None, err
    n = info["number"]
    if info["state"] != "open":
        return None, f"dispatch: #{n} is not open"
    if not info["trusted"]:
        return None, f"dispatch: #{n} author is not trusted"
    if ("dispatch", kind, n) in done:
        return None, f"dispatch: {kind} for #{n} is already requested in this run"
    if sum(1 for x in done if isinstance(x, tuple) and x[0] == "dispatch") >= MAX_DISPATCH:
        return None, f"dispatch: more than {MAX_DISPATCH} requests in one run"
    done.add(("dispatch", kind, n))
    return {"op": op, "role": kind, "number": n, "reason": reason}, None


def check_workflow_reviewer(a, op, target, ctx, done):
    """The Workflow Reviewer's ops (0037 §3, WH4): `comment` and `set_labels` on the health issue only, and
    `ack_attention` on an open item that carries `workflow/attention`. One assessment comment a run; the
    `health/*` labels with exactly one kept, and `urgent-architect` added, never removed; one ack per item."""
    health = ctx.get("health_issue", HEALTH_ISSUE)
    if op == "ack_attention":
        info, err = target("number")
        if err:
            return None, err
        n, note = info["number"], _body(a.get("note"))
        if note is None or _control(note):
            return None, "ack_attention: bad note (empty, too long, or a control prefix)"
        if info["state"] != "open":
            return None, f"ack_attention: #{n} is not open"
        if ATTENTION_LABEL not in info["labels"]:
            return None, f"ack_attention: #{n} does not carry `{ATTENTION_LABEL}`"
        if ("ack", n) in done:
            return None, f"ack_attention: #{n} is already acknowledged in this run"
        done.add(("ack", n))
        return {"op": op, "number": n, "note": note}, None
    if _int(a.get("number")) != health:
        return None, f"{op}: the Workflow Reviewer acts only on the health issue #{health}"
    info, err = target("number")
    if err:
        return None, err
    if op == "comment":
        body = _body(a.get("body"))
        if body is None or _control(body) or body.lstrip().lower().startswith("merge main:"):
            return None, "comment: bad body (empty, too long, or a control prefix)"
        if ("assessment",) in done:
            return None, "comment: one assessment per run"
        done.add(("assessment",))
        return {"op": op, "number": info["number"], "body": body}, None
    add, remove = _labels(a.get("add")), _labels(a.get("remove"))
    if add is None or remove is None or not (add or remove):
        return None, "set_labels: bad add/remove lists"
    if not set(add) <= set(HEALTH_LABELS) | {URGENT_LABEL} or not set(remove) <= set(HEALTH_LABELS):
        return None, "set_labels: label not allowed for the Workflow Reviewer (`health/*`, adding `urgent-architect`)"
    if set(add) & set(remove):
        return None, "set_labels: a label both added and removed"
    kept = [x for x in HEALTH_LABELS if x in (set(info["labels"]) | set(add)) - set(remove)]
    if len(kept) != 1:
        return None, f"set_labels: exactly one `health/*` label must remain on #{health} (this leaves {len(kept)})"
    return {"op": op, "number": info["number"], "add": add, "remove": remove, "labels": info["labels"]}, None

def check_ack(a, ctx, done):
    """`ack_urgent` {incident, plan} (WH3, 0037 §4): only in a run Tick started in mode `urgent`, while
    `urgent-architect` is on the health issue; once per run."""
    if ctx.get("mode") != "urgent":
        return None, "ack_urgent: only in an urgent run (Tick's mode `urgent`)"
    incident, plan = a.get("incident"), _body(a.get("plan"))
    if not isinstance(incident, str) or not incident.strip() or "\n" in incident or len(incident) > MAX_INCIDENT:
        return None, f"ack_urgent: bad incident (one line, at most {MAX_INCIDENT} characters)"
    if plan is None:
        return None, "ack_urgent: bad plan (empty or too long)"
    n = ctx.get("health_issue", HEALTH_ISSUE)
    info = ctx["info"].get(n)
    if not info:
        return None, f"ack_urgent: the health issue #{n} not found"
    if URGENT_LABEL not in info["labels"]:
        return None, f"ack_urgent: `{URGENT_LABEL}` is not on #{n}"
    if ("ack",) in done:
        return None, "ack_urgent: already acknowledged in this run"
    done.add(("ack",))
    return {"op": "ack_urgent", "number": n, "incident": incident.strip(), "plan": plan,
            "labels": list(info["labels"])}, None


def check_review(a, op, target, done):
    """The independent review role: `review` on a PR, `prep` on an issue; nothing else."""
    body = _body(a.get("body"))
    if body is None:
        return None, f"{op}: bad body"
    if op == "prep":
        info, err = target("number", "issue", in_pack=True)
        if err:
            return None, err
        if info["state"] != "open" or not info["trusted"]:
            return None, f"prep: #{info['number']} is not an open issue by a trusted author"
        if not body.startswith("Review prep:"):
            return None, "prep: the comment must start with `Review prep:`"
        if info["number"] in done:
            return None, f"prep: #{info['number']} already has a comment in this run"
        done.add(info["number"])
        return {"op": op, "number": info["number"], "body": body}, None
    info, err = target("pr", "pr", in_pack=True)
    if err:
        return None, err
    if info["state"] != "open" or not info["trusted"]:
        return None, f"review: #{info['number']} is not an open PR by a trusted author"
    head, sha = info["head_sha"] or "", a.get("sha")
    if sha is not None and (not isinstance(sha, str) or len(sha) < 7 or not head.startswith(sha)):
        return None, f"review: #{info['number']} sha is not the current head"
    if body.startswith("Changes requested:"):
        if not NUMBERED_LIST.match(body[len("Changes requested:"):]):
            return None, "review: `Changes requested:` must be followed by a numbered list"
    else:
        lines = [ln for ln in body.rstrip().splitlines() if ln.strip()]
        while lines and lines[-1].startswith("Signed:"):
            lines.pop()
        m = REVIEWED_LINE.match(lines[-1].strip()) if lines else None
        if not m or m.group(1) != head[:7]:
            return None, "review: the comment must end with `Reviewed <head sha7>: ok` or start with `Changes requested:`"
        if _control(body):
            return None, "review: bad body (a control prefix)"
    if info["number"] in done:
        return None, f"review: #{info['number']} already has a comment in this run"
    done.add(info["number"])
    return {"op": op, "pr": info["number"], "body": body}, None


def validate(actions, role, pack_items, ctx):
    """Pure. -> (valid normalised actions, skipped [(index, reason)])."""
    if not isinstance(actions, list):
        return [], [(None, "actions.json is not a JSON list")]
    valid, skipped, done = [], [], set()
    held = lead_held(actions) if role == "lead" else set()
    for i, a in enumerate(actions):
        if i >= MAX_ACTIONS:
            skipped.append((i, f"more than {MAX_ACTIONS} actions: the rest are skipped"))
            break
        if isinstance(a, dict) and a.get("op") == "approve" and _int(a.get("pr")) in held:
            skipped.append((i, f"approve: #{_int(a.get('pr'))} held by a set_labels in this run"))
            continue
        norm, reason = check_action(a, role, pack_items, ctx, done)
        if norm:
            valid.append(norm)
        else:
            skipped.append((i, reason))
    return valid, skipped


def lead_held(actions):
    """PR numbers a set_labels in the raw batch routes away (adds a LEAD_HOLDS label), valid or not, any order."""
    held = set()
    for a in actions[:MAX_ACTIONS]:
        if isinstance(a, dict) and a.get("op") == "set_labels" and _int(a.get("number")) \
                and isinstance(a.get("add"), list) and LEAD_HOLDS & {x for x in a["add"] if isinstance(x, str)}:
            held.add(a["number"])
    return held


def labels_after(labels, a):
    """The label set a validated set_labels leaves, as apply_action changes it."""
    out = set(labels)
    status = next((x for x in a["add"] if x.startswith("status/")), None)
    if status:
        out -= {x for x in a["labels"] if x.startswith("status/") and x != status}
    return (out | set(a["add"])) - set(a["remove"])


def pack_items_from(entries, current):
    """items.json entries (untrusted) kept only where the number is a current item of the role."""
    numbers = {i["number"] for i in current}
    out = {}
    for e in entries if isinstance(entries, list) else []:
        if isinstance(e, dict) and _int(e.get("number")) in numbers and isinstance(e.get("key"), str) \
                and len(e["key"]) <= 200:
            out[e["number"]] = e["key"]
    return out


def pack_decision(rows):
    """The row the pack wrote for apply (W2n): {"lead_live": bool|None, "entries": [keys], "failed_scans": [..]}.
    Untrusted like the rest of items.json: anything malformed counts as absent."""
    row = next((e for e in rows if isinstance(e, dict) and e.get("pack") is True), None) \
        if isinstance(rows, list) else None
    if not row:
        return {"lead_live": None, "entries": [], "failed_scans": []}
    keys = [k for k in row.get("entries") or [] if isinstance(k, str) and len(k) <= 200] \
        if isinstance(row.get("entries"), list) else []
    failed = [k for k in row.get("failed_scans") or [] if isinstance(k, str)] \
        if isinstance(row.get("failed_scans"), list) else []
    live = row.get("lead_live")
    return {"lead_live": live if isinstance(live, bool) else None, "entries": sorted(set(keys))[:200],
            "failed_scans": failed[:10]}


def signed(body, role):
    lines = body.rstrip().splitlines()
    if lines and lines[-1].startswith("Signed:"):
        return body.rstrip()
    return f"{body.rstrip()}\n\nSigned: {SIGNERS[role]}, {et_date()}"


def approval_role(body):
    """Pure, for Tick (W2): the role on an approval's last non-empty line `Lab role: <role>`, or None."""
    if not isinstance(body, str):
        return None
    lines = [ln for ln in body.splitlines() if ln.strip()]
    m = ROLE_LINE.match(lines[-1].rstrip()) if lines else None
    return m.group(1) if m else None


def report_text(role, reason, report, counts, skipped, docs, run_url):
    name = {"architect": "Architect", "lead": "Lead", "review": "Review",
            "workflow": "Workflow Reviewer"}.get(role, "Reviewer")
    head = [f"**{name} run** ({reason}; {run_url})", ""]
    body = (report or "(no report.md)").strip().splitlines()[:45]
    tail = ["", "Actions applied: " + (", ".join(f"{k} {v}" for k, v in sorted(counts.items())) or "none")]
    tail += [f"Skipped: #{i if i is not None else '-'}: {r}" for i, r in skipped[:8]]
    if len(skipped) > 8:
        tail.append(f"Skipped: {len(skipped) - 8} more (see the ledger line)")
    tail.append(f"Docs: {docs}")
    return neutralise("\n".join(head + body + tail))


# I/O --------------------------------------------------------------------------------------------

def pr_files(gh, n, expected):
    """Every path the PR changes, a rename's old path included; None when the list is unreadable or short."""
    try:
        raw = gh.get_all(f"/repos/{{repo}}/pulls/{n}/files", max_items=MAX_PR_FILES)
    except ghmod.GitHubError:
        return None
    if not isinstance(raw, list) or not isinstance(expected, int) or isinstance(expected, bool) \
            or len(raw) != expected:
        return None
    out = set()
    for f in raw:
        if not isinstance(f, dict) or not isinstance(f.get("filename"), str):
            return None
        out.add(f["filename"])
        if isinstance(f.get("previous_filename"), str):
            out.add(f["previous_filename"])
    return sorted(out)


def lead_recheck(gh, a, info, labels, ctx):
    """Re-read a PR just before a Lead approval is applied (0034 §6.4, ruling A202). `labels` is the set read at
    validation as changed by this batch's applied set_labels on the PR. -> a refusal, or None."""
    n = a["pr"]
    try:
        raw = gh.get(f"/repos/{{repo}}/issues/{n}")
        pr = gh.get(f"/repos/{{repo}}/pulls/{n}")
        state, now_labels = raw.get("state"), {lb["name"] for lb in raw.get("labels", [])}
        head = pr["head"]["sha"]
        files = pr_files(gh, n, pr.get("changed_files"))
    except Exception as exc:  # any failure to read refuses
        return f"approve: #{n} could not be read again before applying ({type(exc).__name__})"
    if state != "open" or pr.get("state", "open") != "open":
        return f"approve: #{n} is not open any more"
    if head != a["sha"] or head != info["head_sha"]:
        return f"approve: #{n} head changed since validation"
    before = info.get("files")
    if files is None or not isinstance(before, list) or files != sorted(set(before)):
        return f"approve: #{n} changed files differ from validation or could not be read in full"
    if now_labels != set(labels):
        return f"approve: #{n} labels changed outside this run"
    return lead_approve_refusal({"number": n, "labels": sorted(now_labels), "files": files}, ctx)


def item_info(gh, cfg, n, now, role=None):
    try:
        raw = gh.get(f"/repos/{{repo}}/issues/{n}")
    except ghmod.GitHubError as exc:
        if exc.status in (404, 410):
            return None
        raise
    info = {"number": n, "is_pr": "pull_request" in raw, "state": raw.get("state"),
            "trusted": ghmod.is_trusted((raw.get("user") or {}).get("login")),
            "labels": [lb["name"] for lb in raw.get("labels", [])], "head_sha": None, "green": False, "review": "none"}
    if info["is_pr"]:
        pr = gh.get(f"/repos/{{repo}}/pulls/{n}")
        sha = pr["head"]["sha"]
        same_repo = ((pr["head"].get("repo") or {}).get("full_name") or "").lower() == gh.repo.lower()
        info["trusted"] = info["trusted"] and same_repo
        info["head_sha"] = sha
        info["head_ref"] = pr["head"].get("ref")
        runs = gh.get_all("/repos/{repo}/actions/runs", head_sha=sha)
        pushed = gh.get(f"/repos/{{repo}}/commits/{sha}")["commit"]["committer"]["date"]
        info["green"] = verdict.compute(runs, pushed, now, cfg)[0] == "success"
        task_no = first_closes(pr.get("body"))
        if task_no and info["trusted"]:
            t = gh.get(f"/repos/{{repo}}/issues/{task_no}")
            if ghmod.is_trusted((t.get("user") or {}).get("login")):
                blk, _ = block.parse_block(t.get("body") or "")
                info["review"] = blk.review if blk else "none"
        if role == "lead":  # the Lead's approve checks every changed file (§6.4)
            info["files"] = pr_files(gh, n, pr.get("changed_files"))
    return info


def build_ctx(gh, cfg, actions, now, role=None):
    special = {cfg["board_issue"], cfg["ledger_issue"], cfg["codex_issue"]}
    numbers = set()
    for a in (actions if isinstance(actions, list) else [])[:MAX_ACTIONS]:
        if isinstance(a, dict):
            for key in ("pr", "number"):
                n = _int(a.get(key))
                if n and n not in special:
                    numbers.add(n)
            if a.get("op") == "ack_urgent":  # the label it removes is on the health issue
                numbers.add(health_issue(cfg))
    return {"special": special,
            "info": {n: item_info(gh, cfg, n, now, role=role) for n in sorted(numbers)},
            "owner_merge_paths": cfg.get("owner_merge_paths", OWNER_MERGE_PATHS),
            "design_record_paths": cfg.get("design_record_paths", DESIGN_RECORD_PATHS),
            "reviewer_needs_lead": bool(cfg.get("reviewer_needs_lead", False)),
            "health_issue": health_issue(cfg)}


def apply_action(gh, a, role, created, cfg=None):
    """Apply one validated action. -> None, or why it was refused at the source (a report inside its 6 h)."""
    sig = SIGNERS[role]
    op = a["op"]
    if op == "approve":
        marker = f"\n{ROLE_MARKER}{role}" if (cfg or {}).get("approval_role_marker", False) else ""
        comment(gh, a["pr"], f"Approved for merge {a['sha'][:7]}\n\n{a['note']}".rstrip()
                + f"\n\nSigned: {sig}, {et_date()}" + marker)
        add_labels(gh, a["pr"], ["architect-approved"])
        remove_label(gh, a["pr"], "needs/architect")
    elif op == "request_changes":
        comment(gh, a["pr"], f"Changes requested:\n\n{a['body'].strip()}\n\nSigned: {sig}, {et_date()}")
        if role == "reviewer":
            add_labels(gh, a["pr"], ["design-changes", "changes-requested"])
        else:
            add_labels(gh, a["pr"], ["changes-requested"])
            remove_label(gh, a["pr"], "needs/architect")
            remove_label(gh, a["pr"], "architect-approved")
    elif op == "review":
        comment(gh, a["pr"], signed(a["body"], role))
    elif op == "prep":
        comment(gh, a["number"], signed(a["body"], role))
    elif op == "comment":
        comment(gh, a["number"], signed(a["body"], role))
    elif op == "set_labels":
        status = next((x for x in a["add"] if x.startswith("status/")), None)
        if status:
            swap_status(gh, a["number"], status, a["labels"])
        add_labels(gh, a["number"], [x for x in a["add"] if x != status])
        for x in a["remove"]:
            remove_label(gh, a["number"], x)
    elif op == "create_issue":
        created.append(gh.post("/repos/{repo}/issues", {"title": a["title"], "body": a["body"],
                                                        "labels": a["labels"]})["number"])
    elif op == "update_issue":
        gh.patch(f"/repos/{{repo}}/issues/{a['number']}", {k: a[k] for k in ("title", "body") if k in a})
    elif op == "close_issue":
        if a["comment"]:
            comment(gh, a["number"], signed(a["comment"], role))
        gh.patch(f"/repos/{{repo}}/issues/{a['number']}", {"state": "closed", "state_reason": a["reason"]})
    elif op == "reset_attempts":
        comment(gh, a["number"], "Released: reset")
        swap_status(gh, a["number"], "status/ready", a["labels"])
    elif op == "dispatch":
        # The audit comment; main records the request in the board state only once this is posted.
        comment(gh, a["number"], f"Dispatch requested: {a['role']} for #{a['number']}. Tick serves it ahead of "
                f"its queue, or says here why it cannot start.\n\nReason: {neutralise(a['reason'])}"
                f"\n\nSigned: {sig}, {et_date()}")
    elif op == "report_attention":
        return report_attention(gh, a["number"], role, a["evidence"], sig, cfg)
    elif op == "ack_attention":  # the note first: if it fails, the report stays open
        comment(gh, a["number"], f"{ACK_PREFIX}: {neutralise(a['note'].strip())}\n\nSigned: {sig}, {et_date()}")
        remove_label(gh, a["number"], ATTENTION_LABEL)

    elif op == "ack_urgent":
        # The run takes responsibility: the comment, then exactly one health/* label, `health/recovering`.
        n = a["number"]
        comment(gh, n, f"Urgent acknowledged: {neutralise(a['incident'])}\n\nPlan: {neutralise(a['plan'].strip())}"
                f"\n\nSigned: {sig}, {et_date()}")
        remove_label(gh, n, URGENT_LABEL)
        for x in a["labels"]:
            if x.startswith("health/") and x != RECOVERING:
                remove_label(gh, n, x)
        add_labels(gh, n, [RECOVERING])
    return None


def docs_pr(gh, cfg, role, work, summary_line, run_id, token):
    """The docs PR for the model's committed edits. Returns a one-line status for the report."""
    files = changed_files(work)
    if not files:
        return "no doc edits"
    if role not in ("architect", "lead"):
        return f"{len(files)} changed file(s) ignored (the reviewer opens no docs PR)"
    key = f"{role}_doc_paths"
    allowed = cfg["architect_doc_paths"] if role == "architect" else cfg.get(key, LEAD_DOC_PATHS)
    # Every commit on the docs branch is pushed: check each path any of them touches, renames split.
    bad = paths_outside(sorted(set(files) | set(history_files(work, "origin/main"))), allowed)
    if bad:
        return f"no docs PR: outside {key}: " + ", ".join(f"`{f.replace('`', '')[:100]}`" for f in bad[:10])
    if not (run_id or "").isdigit():
        return "no docs PR: no run id"
    name = "Architect" if role == "architect" else "Lead"
    branch = f"{role}/run-{run_id}"
    if push_head(work, branch, token, gh.repo, os.environ.get("GITHUB_SERVER_URL", "https://github.com")) != "ok":
        return f"no docs PR: push to {branch} was rejected"
    title = f"{name} run {et_date()}: {neutralise(summary_line or 'docs')}"[:200]
    # File names are the model's: no mentions or closing keywords in the body.
    body = f"Doc edits from an automated {name} run.\n\nFiles:\n" + pr_body_text(
        "\n".join("- `" + " ".join(f.replace("`", "").split())[:200] + "`" for f in files[:50]))
    pr = gh.post("/repos/{repo}/pulls", {"title": title, "head": branch, "base": "main", "body": body, "draft": False})
    return f"docs PR #{pr['number']} ({len(files)} files)"


def update_board(gh, cfg, role, seen, flags, limited, undelivered=False, requests=()):
    board_n = cfg["board_issue"]
    body = gh.get(f"/repos/{{repo}}/issues/{board_n}").get("body") or ""
    st = read_state(body)
    sect = st.setdefault(role, {})
    sect.update({"last_run_at": now_iso(), "seen": seen, "dispatched_at": None})
    if role == "architect":
        sect["missed"] = limited
        if undelivered and not limited:
            # Tick marked every entry older than the dispatch as seen; a scan that failed delivered none, so
            # the delivered keys (sightings, below) replace that mark and the undelivered entries wake again.
            sect.pop("last_dispatch_at", None)
        if not limited:
            import tick  # sightings count once per run, whichever of this write and Tick's ledger fold comes first
            tick.record_sightings(st, seen, now_iso(), os.environ.get("GITHUB_RUN_ID") or None)
    if flags:
        st.setdefault("flags", {}).update(flags)
    if requests:  # Tick serves and removes them; the newest MAX_PENDING are kept
        pending = st.get("dispatch_requests")
        st["dispatch_requests"] = ((pending if isinstance(pending, list) else []) + list(requests))[-MAX_PENDING:]
    gh.patch(f"/repos/{{repo}}/issues/{board_n}", {"body": render_body(human_part(body), st)})


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--role", choices=tuple(SIGNERS), default="architect")
    ap.add_argument("--reason", default="manual")
    ap.add_argument("--pack", required=True, help="the folder holding pack/items.json (from job 1)")
    ap.add_argument("--lab-out", required=True, help="the folder holding actions.json, report.md, summary.md")
    ap.add_argument("--work", required=True, help="fresh clone; HEAD = the model's committed doc edits")
    ap.add_argument("--usage", required=True, help="usage.json; handoff.md is read from the same folder")
    args = ap.parse_args(argv)
    role, reason = args.role, " ".join(args.reason.split())[:80] or "manual"
    gh, cfg, now = ghmod.GitHub(), block.load_config(), datetime.now(timezone.utc)
    run_id = os.environ.get("GITHUB_RUN_ID", "")
    run_url = f"{os.environ.get('GITHUB_SERVER_URL', 'https://github.com')}/{gh.repo}/actions/runs/{run_id}"
    usage = sanitise_usage(read_json_capped(args.usage, CAPS["usage"], dict))
    limited = usage["limit"]["hit"]
    counts, skipped, seen, flags, docs, outcome = Counter(), [], [], {}, "not checked", "ok"
    requests = []  # audited dispatch requests, for the board state
    undelivered = False
    report = read_capped(os.path.join(args.lab_out, "report.md"), CAPS["report"]) or \
        read_capped(os.path.join(os.path.dirname(os.path.abspath(args.usage)), "handoff.md"), CAPS["handoff"])
    try:
        if limited:
            outcome, docs = "limited", "not checked (limit hit)"
            skipped.append((None, "limit hit: no actions applied"))
        else:
            rows = read_json_capped(os.path.join(args.pack, "pack", "items.json"), CAPS["items"], list)
            decision = pack_decision(rows)
            # The pack's live/fallback decision, not the board as it is now (W2n).
            # A review dispatch's named item (#1409, A250) comes from the board state, never from items.json.
            board = read_state(gh.get(f"/repos/{{repo}}/issues/{cfg['board_issue']}").get("body") or "") \
                if role in architect_pack.tick.REVIEW_REQUEST_ROLES else None
            current = architect_pack.load_items(gh, cfg, role, board, live=decision["lead_live"])
            pack = pack_items_from(rows, current)
            undelivered = bool(decision["failed_scans"])
            seen = sorted(set(pack.values()) | set(decision["entries"]))
            path = os.path.join(args.lab_out, "actions.json")
            actions = read_json_capped(path, CAPS["actions"], list)
            if actions is None:
                actions = []
                if os.path.lexists(path):
                    skipped.append((None, "actions.json unreadable (not a regular file, too large, or not a list)"))
            # The run's mode is its reason (WH3): `ack_urgent` is accepted only in an urgent run.
            ctx = {**build_ctx(gh, cfg, actions, now, role=role), "mode": architect_pack.run_mode(reason)}
            valid, bad = validate(actions, role, pack, ctx)
            skipped += bad
            created, touched, expected = [], set(), {}
            for a in valid:
                if a["op"] == "set_flag":
                    flags[a["name"]] = a["value"]
                    counts[a["op"]] += 1
                    continue
                try:
                    if role == "lead" and a["op"] == "approve":
                        info = ctx["info"][a["pr"]]
                        err = lead_recheck(gh, a, info, expected.get(a["pr"], set(info["labels"])), ctx)
                        if err:
                            skipped.append((None, err))
                            continue
                    if role == "review" and a["op"] in ("review", "prep"):
                        dup = duplicate_review(gh, a, ctx)
                        if dup:
                            skipped.append((a.get("pr") or a.get("number"), dup))
                            continue
                    refused = apply_action(gh, a, role, created, cfg)
                    if refused:
                        skipped.append((a["number"], refused))
                        continue
                    counts[a["op"]] += 1
                    if a["op"] == "dispatch":
                        requests.append({"id": f"{run_id or now_iso()}-{len(requests) + 1}", "role": a["role"],
                                         "number": a["number"], "reason": a["reason"], "at": now_iso(),
                                         "run": run_id or None})
                    if a["op"] == "set_labels":
                        expected[a["number"]] = labels_after(expected.get(a["number"], a["labels"]), a)
                    if a["op"] in ("comment", "request_changes"):
                        touched.add(a.get("number") or a.get("pr"))
                except ghmod.GitHubError as exc:
                    skipped.append((None, f"{a['op']} failed: HTTP {exc.status}"))
            if role == "reviewer":
                # A reviewed item leaves the reviewer's queue whether or not the model asked.
                for item in current:
                    if item["number"] in touched and item["number"] in pack:
                        remove_label(gh, item["number"], "needs/design-review")
                        if item["kind"] == "pr":
                            add_labels(gh, item["number"], ["design-reviewed"])
            summary_line = (read_capped(os.path.join(args.lab_out, "summary.md"), CAPS["summary"]) or "")
            summary_line = " ".join((summary_line.strip().splitlines() or [""])[0].split())[:100]
            docs = docs_pr(gh, cfg, role, args.work, summary_line, run_id, os.environ.get("GH_TOKEN", ""))
    except Exception as exc:  # report it; the lock, ledger and board state still follow
        outcome = "error"
        skipped.append((None, f"error: {type(exc).__name__}: {str(exc)[:200]}"))
        summary(f"❌ architect_apply: {type(exc).__name__}: {str(exc)[:300]}")
    finally:
        steps = [
            ("board report", lambda: comment(gh, cfg["board_issue"],
                                             report_text(role, reason, report, counts, skipped, docs, run_url))),
            ("ledger line", lambda: ledger.append(gh, {
                "t": now_iso(), "kind": "architect", "role": role, "engine": "claude", "reason": reason,
                "outcome": outcome, "run": run_id or None, "seen": seen, "actions": dict(counts),
                "skipped": [r[:200] for _, r in skipped[:20]], "docs": docs[:200], **usage})),
            ("board state", lambda: update_board(gh, cfg, role, seen, flags, limited, undelivered,
                                                 requests=requests)),
        ]
        if role == "architect":
            steps.append(("lock", lambda: remove_label(gh, cfg["board_issue"], "architect-ready")))
        for name, step in steps:
            try:
                step()
            except Exception as exc:
                outcome = "error"
                summary(f"❌ architect_apply: {name} failed: {type(exc).__name__}")
    summary(f"architect_apply: {role} {reason} → {outcome}; actions {dict(counts)}; skipped {len(skipped)}; {docs}")
    return 1 if outcome == "error" else 0


if __name__ == "__main__":
    sys.exit(main())
