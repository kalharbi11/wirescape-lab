# SPDX-License-Identifier: GPL-3.0-only
"""After a builder, fixer or probe run: path check, push, PR, labels, ledger line.

Runs in job 2 with the App token. WORK is a fresh clone whose HEAD is the model's final commit.
task.json, usage.json and handoff.md come from job 1 and are untrusted: the task's facts (paths,
branch, PR) are re-derived from GitHub with prepare.py's checks; task.json only names the run.
"""
import argparse
import json
import os
import re
import sys
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import ledger  # noqa: E402
import prepare  # noqa: E402
from paths_check import check as paths_outside, normalise  # noqa: E402
from safeio import (SHA_RE, add_labels, changed_files, comment, et_date, git_out, history_files,  # noqa: E402
                    now_iso, push_head, read_capped, read_json_capped, summary, swap_status)

ROLES = {"build": "builder", "fix": "fixer", "probe": "probe"}
CAPS = {"task": 100_000, "usage": 200_000, "handoff": 20_000}
CLOSING = re.compile(r"(?i)\b(?:close[sd]?|fix(?:e[sd])?|resolve[sd]?)\b")
MENTION = re.compile(r"@(?=[A-Za-z0-9])")
# Local workflow reports (0037 §2, WH5): the `report_attention` op and a builder's `Workflow report:` handoff line.
ATTENTION_LABEL, ATTENTION_HOURS, ATTENTION_CAP = "workflow/attention", 6, 1000
REPORT_PREFIX = "Workflow report"
HEALTH_ISSUE = 1381  # the central health issue (0037 §3): never reported on; config `health.issue` overrides
_REPORT_LINE = re.compile(r"^\s*(?:[-*]\s+)?(?:\*\*)?workflow report:(?:\*\*)?(.*)$", re.I)


# Pure decisions ---------------------------------------------------------------------------------

def first_line(text):
    return next((ln.strip() for ln in (text or "").splitlines() if ln.strip()), "")


# Never pushed by the App, whatever the task's globs say: workflows, and the tree's Claude settings, hooks
# and MCP servers (0034 Stage 0, F6).
NEVER_PUSHED_DIRS = (".github/", ".claude/")
NEVER_PUSHED_FILES = (".mcp.json",)


def never_pushed(path):
    p = normalise(path)
    if p is None:  # an empty or unnormalisable name: refused, never pushed
        return True
    return p.startswith(NEVER_PUSHED_DIRS) or p in NEVER_PUSHED_FILES or p + "/" in NEVER_PUSHED_DIRS


def bad_files(files, globs):
    """Files outside the task's globs, plus anything the App never pushes (NEVER_PUSHED_*)."""
    outside = paths_outside(files, globs)
    return outside + [f for f in files if f not in outside and never_pushed(f)]


def decide_outcome(task, usage, new_commits, files, handoff="", touched=()):
    """-> {"outcome", "push", "bad_files"}. `new_commits` is the count since the start head.

    `files` is the branch's diff against main; `touched` is every path the new commits touch, one by one.
    A never-pushed path in `touched` is refused even when a later commit reverted it: those commits are pushed.
    """
    bad = bad_files(files, task["paths"]) if new_commits else []
    if new_commits:
        bad += [f for f in touched if never_pushed(f) and f not in bad]
    if bad:
        # Checked before the limit too: out-of-path work is never pushed, limit or not.
        return {"outcome": "out_of_path", "push": False, "bad_files": bad}
    if (usage.get("limit") or {}).get("hit"):
        return {"outcome": "limited", "push": new_commits > 0, "bad_files": []}
    head = first_line(handoff)
    if task["mode"] == "build" and head.lower().startswith("blocked:"):
        return {"outcome": "blocked", "push": new_commits > 0, "bad_files": []}
    if not new_commits:
        if task["mode"] == "fix":
            stripped = handoff.lstrip()
            if stripped.startswith("INFRA:"):
                return {"outcome": "infra", "push": False, "bad_files": []}
            if stripped.startswith("UNRELATED:"):
                return {"outcome": "unrelated", "push": False, "bad_files": []}
        return {"outcome": "no_commit", "push": False, "bad_files": []}
    return {"outcome": "pr_opened" if task["mode"] == "build" else "fix_pushed", "push": True, "bad_files": []}


def workflow_report(handoff):
    """The evidence on a handoff's first `Workflow report:` line, one line, capped; None when absent or `none`."""
    for ln in (handoff or "").splitlines():
        m = _REPORT_LINE.match(ln)
        if m:
            text = " ".join(m.group(1).replace("**", " ").split())
            return text[:ATTENTION_CAP] if text and text.lower() not in ("none", "n/a", "-") else None
    return None


def health_issue(cfg):
    got = (cfg or {}).get("health")
    n = got.get("issue") if isinstance(got, dict) else None
    return n if isinstance(n, int) and not isinstance(n, bool) and n > 0 else HEALTH_ISSUE


def _when(value):
    try:
        t = datetime.fromisoformat(str(value).replace("Z", "+00:00"))
    except ValueError:
        return None
    return t if t.tzinfo else t.replace(tzinfo=timezone.utc)


def attention_recent(gh, number, role, now):
    """True when a trusted `Workflow report (<role>):` comment on the item is younger than ATTENTION_HOURS."""
    since = now - timedelta(hours=ATTENTION_HOURS)
    head = f"{REPORT_PREFIX} ({role}):"
    for c in gh.get_all(f"/repos/{{repo}}/issues/{number}/comments", since=since.strftime("%Y-%m-%dT%H:%M:%SZ")):
        at = _when(c.get("created_at")) if isinstance(c, dict) else None
        if (at and at >= since and ghmod.is_trusted((c.get("user") or {}).get("login"))
                and (c.get("body") or "").startswith(head)):
            return True
    return False


def report_attention(gh, number, role, evidence, signer, cfg=None, now=None):
    """The `report_attention` op (0037 §2): the evidence comment, then `workflow/attention` on the item. At most one
    per item per role in ATTENTION_HOURS, never on the health issue. -> a refusal, or None once applied."""
    if number == health_issue(cfg):
        return f"report_attention: never on the health issue #{number}"
    if attention_recent(gh, number, role, now or datetime.now(timezone.utc)):
        return f"report_attention: #{number} already has a {role} report in the last {ATTENTION_HOURS} h"
    comment(gh, number, f"{REPORT_PREFIX} ({role}): {neutralise(evidence.strip())}\n\nSigned: {signer}, {et_date()}")
    add_labels(gh, number, [ATTENTION_LABEL])
    return None


def neutralise(text):
    """Model text posted by the App: no @-mentions."""
    return MENTION.sub("@\u200b", text)


def pr_body_text(text):
    """Model text in a PR body: no @-mentions and no closing keywords (only our `Closes #n` closes)."""
    return CLOSING.sub(lambda m: m.group(0)[0] + "\u200b" + m.group(0)[1:], neutralise(text))


def _num(value, kind=int):
    return value if isinstance(value, kind) and not isinstance(value, bool) else None


def _str(value, cap):
    return value[:cap] if isinstance(value, str) else None


def sanitise_usage(raw):
    """Keep only the known usage.json fields, with their types and sizes."""
    raw = raw if isinstance(raw, dict) else {}
    tok = raw.get("tokens") if isinstance(raw.get("tokens"), dict) else {}
    lim = raw.get("limit") if isinstance(raw.get("limit"), dict) else {}
    by_model = {}
    for model, row in list((raw.get("by_model") or {}).items())[:10] if isinstance(raw.get("by_model"), dict) else []:
        if isinstance(row, dict):
            by_model[str(model)[:80]] = {k: _num(row.get(k), (int, float)) or 0
                                         for k in ("input", "output", "cache_write", "cache_read", "cost_usd")}
    tools = raw.get("tools") if isinstance(raw.get("tools"), dict) else {}
    events = raw.get("rate_limit_events") if isinstance(raw.get("rate_limit_events"), list) else []
    events = [e for e in events[:5] if isinstance(e, dict) and len(json.dumps(e)) <= 1000]
    tier = raw.get("cache_write_tier") if isinstance(raw.get("cache_write_tier"), dict) else None
    last = raw.get("rate_limit_last") if isinstance(raw.get("rate_limit_last"), dict) else None
    return {
        "model": _str(raw.get("model"), 80),
        "num_turns": _num(raw.get("num_turns")),
        "duration_ms": _num(raw.get("duration_ms")),
        "duration_api_ms": _num(raw.get("duration_api_ms")),
        "subtype": _str(raw.get("subtype"), 40),
        "is_error": raw.get("is_error") is True,
        "cost_usd": _num(raw.get("cost_usd"), (int, float)) or 0,
        "tokens": {k: _num(tok.get(k)) or 0 for k in ("input", "output", "cache_write", "cache_read")},
        "by_model": by_model,
        "peak_context": _num(raw.get("peak_context")) or 0,
        "tools": {str(k)[:60]: v for k, v in list(tools.items())[:50] if _num(v) is not None},
        "bash_top": [w[:40] for w in raw.get("bash_top", [])[:8] if isinstance(w, str)]
        if isinstance(raw.get("bash_top"), list) else [],
        "subagents": _num(raw.get("subagents")) or 0,
        "rate_limit_events": events,
        "rate_limit_last": last if last is not None and len(json.dumps(last)) <= 1000 else None,
        "cache_write_tier": {k: _num(tier.get(k)) or 0 for k in ("5m", "1h")} if tier is not None else None,
        "limit": {"hit": lim.get("hit") is True, "text": _str(lim.get("text"), 200),
                  "resets_at": _str(lim.get("resets_at"), 40),
                  "kind": lim.get("kind") if lim.get("kind") in ("session", "weekly", "other") else None},
        "result_missing": raw.get("result_missing") is not False,
    }


def usage_line(usage):
    t = usage["tokens"]
    total = sum(t.values())
    return (f"Usage: {usage['num_turns']} turns, {total:,} tokens ({total - t['cache_read']:,} new, "
            f"{t['cache_read']:,} cache read, {t['output']:,} output); CLI cost estimate ${usage['cost_usd']:.2f}, not used")


def run_name(raw):
    """The run's identity from task.json: mode, issue, pr, tier, attempt, reason (types checked)."""
    raw = raw if isinstance(raw, dict) else {}
    mode = raw.get("mode") if raw.get("mode") in ROLES else None
    if mode is None:
        raise ValueError("task.json: bad or missing mode")
    issue, pr, attempt = _num(raw.get("issue")), _num(raw.get("pr")), _num(raw.get("attempt"))
    if mode != "probe" and not issue:
        raise ValueError("task.json: bad or missing issue")
    if mode == "fix" and not pr:
        raise ValueError("task.json: fix without pr")
    tier = raw.get("tier") if isinstance(raw.get("tier"), str) else ""
    reason = raw.get("reason") if raw.get("reason") in prepare.FIX_REASONS else "red"
    return {"mode": mode, "issue": issue, "pr": pr, "tier": tier, "attempt": attempt or 1, "reason": reason}


# I/O --------------------------------------------------------------------------------------------

def find_open_pr(gh, branch):
    owner = gh.repo.split("/")[0]
    pulls = gh.get("/repos/{repo}/pulls", head=f"{owner}:{branch}", state="open")
    return pulls[0] if pulls else None


RUN_TITLE = re.compile(r"^build #(\d+) \([A-Za-z0-9_-]{1,20}, attempt (\d+)\)$")
WORKFLOW_PATH = ".github/workflows/agent-build.yml"


def dispatched_attempt(gh, issue):
    """The attempt in this run's server-generated title (trusted); ValueError when unavailable or malformed."""
    run_id = os.environ.get("GITHUB_RUN_ID", "")
    if not run_id.isdigit():
        raise ValueError("GITHUB_RUN_ID is missing or malformed: dispatch identity unavailable")
    try:
        run = gh.get(f"/repos/{{repo}}/actions/runs/{run_id}")
    except ghmod.GitHubError as exc:
        raise ValueError(f"cannot read the Actions run record: {exc}") from exc
    run = run if isinstance(run, dict) else {}
    if not str(run.get("path") or "").split("@")[0].endswith(WORKFLOW_PATH):
        raise ValueError("the Actions run is not the agent-build workflow")
    m = RUN_TITLE.match(run.get("display_title") if isinstance(run.get("display_title"), str) else "")
    if not m or int(m.group(1)) != issue or int(m.group(2)) < 1:
        raise ValueError("the Actions run title does not name this build issue and a positive attempt")
    return int(m.group(2))


def check_build_claim(comments, issue, branch, run_attempt, local_branch):
    """Raise ValueError unless the newest trusted Claimed:/Released: is a builder/claude claim whose
    attempt is this run's and whose branch is both the prepared local branch and the push target."""
    if not branch or local_branch != branch:
        raise ValueError(f"prepared branch {local_branch!r} is not the push target {branch!r}")
    marks = [c for c in comments if ghmod.is_trusted((c.get("user") or {}).get("login"))
             and (c.get("body") or "").startswith(("Claimed:", "Released:"))]
    if not marks or not marks[-1]["body"].startswith("Claimed:"):
        raise ValueError(f"#{issue} has no live trusted claim (newest trusted marker is a release or absent)")
    claim = prepare.parse_claim(marks[-1]["body"])
    if claim["engine"] != "builder/claude" or claim["attempt"] is None or not claim["branch"]:
        raise ValueError("the live claim lacks builder/claude, an explicit attempt or an explicit branch")
    if claim["attempt"] != run_attempt:
        raise ValueError(f"the live claim is attempt {claim['attempt']}, the dispatched run is attempt {run_attempt}")
    if claim["branch"] != branch:
        raise ValueError(f"the live claim names branch {claim['branch']!r}, not {branch!r}")


def execute(gh, task, usage, decision, handoff, work, token, head):
    """Carry out a decision. Returns (outcome, pr number or None, links)."""
    outcome, issue, mode = decision["outcome"], task["issue"], task["mode"]
    pr = task["pr"]
    note = neutralise(handoff.strip()) or "(no handoff note)"
    sha7 = head[:7]
    header = f"**Handoff** (head {sha7}, {usage['model'] or task['model']}, attempt {task['attempt']})"
    full_note = f"{header}\n\n{note}\n\n{usage_line(usage)}"
    target = pr if mode == "fix" else issue

    if outcome == "out_of_path":
        files = neutralise(", ".join("`" + f.replace("`", "")[:120] + "`" for f in decision["bad_files"][:20]))
        more = f" (+{len(decision['bad_files']) - 20} more)" if len(decision["bad_files"]) > 20 else ""
        comment(gh, issue, f"Out of path: {files}{more}. Nothing was pushed.\n\nHandoff:\n\n{note}")
        swap_status(gh, issue, "status/blocked")
        add_labels(gh, issue, ["needs/lead"])
        return outcome, pr

    # N5: a non-done handoff holds the PR. An existing PR is labelled before anything is pushed.
    word = status_word(handoff) if outcome in ("pr_opened", "fix_pushed") else "done"
    held = word != "done"
    existing = find_open_pr(gh, task["branch"]) if outcome == "pr_opened" and mode == "build" else None
    if held and (existing or mode == "fix"):
        add_labels(gh, existing["number"] if existing else pr, ["needs/lead"])

    if decision["push"]:
        if push_head(work, task["branch"], token, gh.repo, os.environ.get("GITHUB_SERVER_URL", "https://github.com")) \
                == "rejected":
            comment(gh, target, f"Push rejected (not a fast-forward of `{task['branch']}`); nothing was pushed "
                                f"from head {sha7}.\n\n{full_note}")
            add_labels(gh, target, ["needs/lead"])
            return "push_rejected", pr

    if outcome == "limited":
        text = (usage["limit"]["text"] or "reset time unknown").replace("\n", " ")[:120]
        if mode == "build":
            comment(gh, issue, f"Released: Claude limit ({neutralise(text)}).")
            swap_status(gh, issue, "status/ready")
        else:
            # A fix stopped by a limit would leave the red PR waiting forever: hand it to the lead.
            comment(gh, pr, f"Claude limit ({neutralise(text)}) during the fix.\n\n{full_note}")
            add_labels(gh, pr, ["needs/lead"])
        return outcome, pr
    if outcome == "blocked":
        comment(gh, issue, f"Handoff: (head {sha7}, {usage['model'] or task['model']}, attempt {task['attempt']})"
                           f"\n\n{note}\n\n{usage_line(usage)}")
        swap_status(gh, issue, "status/blocked")
        add_labels(gh, issue, ["needs/lead"])
        return outcome, pr
    if outcome == "no_commit" and mode == "build":
        comment(gh, issue, f"Handoff: (no new commit, {usage['model'] or task['model']}, attempt "
                           f"{task['attempt']})\n\n{note}\n\n{usage_line(usage)}")
        return outcome, pr
    if outcome in ("infra", "unrelated"):
        comment(gh, pr, note)
        return outcome, pr
    if outcome == "no_commit":
        # Tick does not dispatch a second fixer for the same head: hand the PR to the lead.
        comment(gh, pr, full_note)
        add_labels(gh, pr, ["needs/lead"])
        return outcome, pr
    if outcome == "pr_opened":
        if existing:
            pr = existing["number"]
        else:
            body = f"Closes #{issue}\n\n" + pr_body_text(handoff.strip() or "(no handoff note)")
            created = gh.post("/repos/{repo}/pulls", {"title": task["title"], "head": task["branch"],
                                                      "base": "main", "body": body[:60000], "draft": held})
            pr = created["number"]
            if held:
                add_labels(gh, pr, ["needs/lead"])
        comment(gh, pr, full_note)
        held_comment(gh, pr, word)
        swap_status(gh, issue, "status/review")
        if held and not existing:
            mark_ready(gh, created.get("node_id"))  # last step: a failure leaves a labelled draft
        return outcome, pr
    comment(gh, pr, full_note)  # fix_pushed
    held_comment(gh, pr, word)
    return outcome, pr


def status_word(handoff):
    """The first word of the handoff's Status field, lower-cased, punctuation stripped; None when absent."""
    value = handoff_field(handoff or "", "Status")
    if value is None:
        return None
    words = value.split()
    return re.sub(r"[^\w]", "", words[0]).lower() if words else ""


READY_MUTATION = ("mutation($id: ID!) { markPullRequestReadyForReview(input: {pullRequestId: $id}) "
                  "{ pullRequest { isDraft } } }")


def mark_ready(gh, node_id):
    """A230: un-draft a held new PR once it is labelled and commented. Raises on any GraphQL error."""
    if not node_id:
        raise RuntimeError("the created PR has no node_id; it stays a labelled draft")
    resp = gh.post("/graphql", {"query": READY_MUTATION, "variables": {"id": node_id}})
    if (resp or {}).get("errors"):
        raise RuntimeError(f"markPullRequestReadyForReview failed: {str(resp['errors'])[:300]}")


def held_comment(gh, pr, word):
    """N5: the one "Held for the lead" comment, posted after needs/lead is on the PR. Nothing when `done`."""
    if word == "done":
        return
    what = f"Status `{neutralise(word)}`" if word else "no Status field"
    comment(gh, pr, f"Held for the lead: the handoff has {what}, not `done`. The verdict is unchanged.")


def handoff_field(handoff, name):
    """The text of `**<name>:**` in a handoff note, up to the next `**Label:**` line; None when absent."""
    out, found = [], False
    for ln in handoff.splitlines():
        m = re.match(r"^\s*\*\*([^*:]+):\*\*\s*(.*)$", ln)
        if m:
            if found:
                break
            if m.group(1).strip().lower() == name.lower():
                found = True
                out.append(m.group(2))
        elif found:
            out.append(ln)
    return " ".join(" ".join(out).split()) if found else None


def no_commit_reason(handoff):
    """`no_handoff` without a note, else `<Status value>: <first 160 characters of Done>`."""
    if not (handoff or "").strip():
        return "no_handoff"
    status = handoff_field(handoff, "Status") or "no_status"
    return f"{status}: {(handoff_field(handoff, 'Done') or '')[:160]}"


def handoff_report(gh, cfg, task, handoff):
    """A `Workflow report:` handoff line becomes `report_attention` on the run's issue (build) or PR (fix). Never fails
    the run: a refusal or an error is only written to the summary."""
    evidence = workflow_report(handoff)
    if not evidence:
        return
    target = task["pr"] if task["mode"] == "fix" else task["issue"]
    signer = f"builder/claude-{task.get('model') or 'unknown'}"
    try:
        err = report_attention(gh, target, ROLES[task["mode"]], evidence, signer, cfg)
    except Exception as exc:  # the job's outcome stands; the report is a signal only
        err = f"report_attention failed: {type(exc).__name__}"
    summary(f"publish: workflow report on #{target}: {err or 'posted'}")


def ledger_line(task, usage, outcome, pr, head, handoff=None):
    line = {"t": now_iso(), "kind": "job", "role": ROLES[task["mode"]], "engine": "claude",
            "issue": task.get("issue"), "pr": pr, "tier": task.get("tier"), "model": usage.get("model") or task.get("model"),
            "attempt": task.get("attempt"), "mode": task["mode"], "reason": task.get("reason"),
            "outcome": outcome, "head": head, "run": os.environ.get("GITHUB_RUN_ID") or None}
    line.update({k: v for k, v in usage.items() if k != "model"})
    if outcome == "no_commit":
        line["no_commit_reason"] = no_commit_reason(handoff)
    return line


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--task", required=True, help="task.json from job 1 (untrusted)")
    ap.add_argument("--usage", required=True, help="usage.json from job 1; handoff.md is read from the same folder")
    ap.add_argument("--work", required=True, help="fresh clone; HEAD = the model's final commit")
    ap.add_argument("--start-head", required=True, help="the branch head before the model ran")
    ap.add_argument("--issue", type=int, help="cross-check: the dispatched issue (from the workflow input)")
    ap.add_argument("--mode", choices=tuple(ROLES), help="cross-check: the dispatched mode")
    ap.add_argument("--pr", type=int, help="cross-check: the dispatched PR (mode fix)")
    args = ap.parse_args(argv)
    gh = ghmod.GitHub()
    usage = sanitise_usage(read_json_capped(args.usage, CAPS["usage"], dict))
    handoff = read_capped(os.path.join(os.path.dirname(os.path.abspath(args.usage)), "handoff.md"),
                          CAPS["handoff"]) or ""
    task, head, outcome, pr = {"mode": args.mode or "build", "issue": args.issue, "pr": args.pr}, None, "error", None
    try:
        task = run_name(read_json_capped(args.task, CAPS["task"], dict))
        # A probe is dispatched with issue = the board issue (agent-build.yml requires a number), and
        # its task.json names no issue: only the mode is cross-checked for it.
        for key in ("mode",) if task["mode"] == "probe" else ("issue", "mode", "pr"):
            if getattr(args, key) is not None and getattr(args, key) != task[key]:
                raise ValueError(f"task.json {key} does not match the dispatch input")
        if task["mode"] == "probe":
            ok = re.search(r"(?i)\bok\b", handoff) and not usage["limit"]["hit"]
            outcome = "ok" if ok else ("limited" if usage["limit"]["hit"] else "error")
            ledger.append(gh, ledger_line({**task, "tier": "probe", "model": None}, usage, outcome, None, None))
            summary(f"publish: probe → {outcome}")
            return 0
        cfg = block.load_config()
        # Build: the attempt comes from the trusted claim; fix: task.json's number (ledger text only).
        task, _, comments, _ = prepare.load(gh, cfg, task["mode"], task["issue"], task["pr"], task["tier"],
                                     task["attempt"] if task["mode"] == "fix" else None, task["reason"])
        if not SHA_RE.match(args.start_head):
            raise ValueError("--start-head is not a full sha")
        if task["mode"] == "build":
            check_build_claim(comments, task["issue"], task["branch"], dispatched_attempt(gh, task["issue"]),
                              git_out(args.work, "rev-parse", "--abbrev-ref", "HEAD").strip())
        head = git_out(args.work, "rev-parse", "HEAD").strip()
        new = int(git_out(args.work, "rev-list", "--count", f"{args.start_head}..HEAD").strip())
        files = changed_files(args.work)
        touched = history_files(args.work, args.start_head)
        decision = decide_outcome(task, usage, new, files, handoff, touched)
        outcome, pr = execute(gh, task, usage, decision, handoff, args.work, os.environ.get("GH_TOKEN", ""), head)
        ledger.append(gh, ledger_line(task, usage, outcome, pr, head, handoff))
        handoff_report(gh, cfg, task, handoff)
    except Exception as exc:  # every unexpected error: one ledger line with outcome error, exit 1
        summary(f"❌ publish: {type(exc).__name__}: {str(exc)[:300]}")
        try:
            ledger.append(gh, ledger_line({**task, "mode": task.get("mode") if task.get("mode") in ROLES else "build"},
                                          usage, "error", pr, head))
        except Exception as exc2:
            summary(f"❌ publish: ledger line failed too: {type(exc2).__name__}")
        return 1
    server = os.environ.get("GITHUB_SERVER_URL", "https://github.com")
    links = f"{server}/{gh.repo}/issues/{task['issue']}" + (f", {server}/{gh.repo}/pull/{pr}" if pr else "")
    summary(f"publish: {task['mode']} #{task['issue']} → **{outcome}** ({links})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
