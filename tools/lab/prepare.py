# SPDX-License-Identifier: GPL-3.0-only
"""Before a builder, fixer or probe run: trust checks, task block, prompt and branch name.

Writes DIR/task.json and DIR/prompt.md and sets model, max_turns, budget_usd, branch,
branch_exists and inputs in $GITHUB_OUTPUT. The prompt is built only from trusted text and is
never printed.
"""
import argparse
import json
import os
import re
import sys
from urllib.parse import quote

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
from safeio import BRANCH_RE, summary  # noqa: E402

# The CI digest's sticky comment (tools/ci/ci_digest.py MARKER), posted by github-actions[bot].
DIGEST_MARKER = "<!-- wirescape-ci-digest-v1 -->"
DIGEST_BOT = "github-actions[bot]"
FAILED = {"failure", "timed_out", "cancelled", "startup_failure", "action_required"}
CLOSES = re.compile(r"(?i)\bcloses\s+#(\d+)\b")
FIX_REASONS = ("red", "conflict", "review")


class PrepareError(Exception):
    pass


def slug(title):
    s = re.sub(r"[^a-z0-9]+", "-", title.lower())[:40].strip("-")
    return s or "task"


def _login(c):
    return (c.get("user") or {}).get("login")


def latest_trusted(comments, prefix):
    hits = [c for c in comments if ghmod.is_trusted(_login(c)) and (c.get("body") or "").startswith(prefix)]
    return hits[-1] if hits else None


def parse_claim(body):
    """`Claimed: builder/claude; <time>; expires <time>; branch: task/..; attempt: k` -> dict."""
    head = body.splitlines()[0] if body else ""
    parts = [p.strip() for p in head[len("Claimed:"):].split(";")]
    claim = {"engine": parts[0] if parts else "", "branch": None, "attempt": None}
    for p in parts[1:]:
        if p.startswith("branch:"):
            claim["branch"] = p[len("branch:"):].strip()
        elif p.startswith("attempt:") and p[len("attempt:"):].strip().isdigit():
            claim["attempt"] = int(p[len("attempt:"):].strip())
    return claim


def first_closes(body):
    m = CLOSES.search(body or "")
    return int(m.group(1)) if m else None


def tier_settings(cfg, mode, tier):
    if mode == "probe":
        p = cfg["probe"]
        return "probe", p["model"], p["max_turns"], p["budget_usd"]
    if tier not in cfg["tiers"]:
        raise PrepareError(f"unknown tier {tier!r}")
    t = cfg["tiers"][tier]
    return tier, t["model"], t["max_turns"], t["budget_usd"]


def plan(cfg, mode, issue, comments, pr=None, tier="", attempt=None, reason=""):
    """Pure: the trust checks and task.json for one run. Raises PrepareError with every reason."""
    if mode == "probe":
        tier, model, turns, budget = tier_settings(cfg, mode, "")
        return {"issue": None, "title": "", "mode": "probe", "tier": tier, "model": model,
                "max_turns": turns, "budget_usd": budget, "branch": "", "pr": None, "attempt": 1,
                "paths": [], "must_pass": [], "read_first": [], "done_when": "", "merge": "",
                "inputs": [], "reason": "probe"}
    errors = []
    n = issue["number"]
    if "pull_request" in issue:
        raise PrepareError(f"#{n} is a pull request, not a task issue")
    if issue.get("state") != "open":
        errors.append(f"#{n} is not open")
    if not ghmod.is_trusted(_login(issue)):
        errors.append(f"#{n} author is not trusted")
    blk, block_errors = block.parse_block(issue.get("body") or "")
    errors += [f"task block: {e}" for e in block_errors]
    labels = {l["name"] for l in issue.get("labels", [])}
    claim_comment = latest_trusted(comments, "Claimed:")
    claim = parse_claim(claim_comment["body"]) if claim_comment else {"engine": "", "branch": None, "attempt": None}
    branch = f"task/{n}-{slug(issue.get('title') or '')}"
    if mode == "build":
        if "status/in-progress" not in labels:
            errors.append(f"#{n} is not status/in-progress")
        latest = [c for c in comments if (c.get("body") or "").startswith("Claimed:")]
        if not latest or not ghmod.is_trusted(_login(latest[-1])):
            errors.append("the latest Claimed: comment is missing or not by a trusted author")
        elif claim["engine"] != "builder/claude":
            errors.append(f"the latest claim is for {claim['engine']!r}, not builder/claude")
        if claim["branch"]:
            branch = claim["branch"]
    elif mode == "fix":
        if reason not in FIX_REASONS:
            errors.append(f"bad fix reason {reason!r}")
        if not pr:
            errors.append("fix mode needs --pr")
        else:
            if pr.get("state") != "open":
                errors.append(f"PR #{pr['number']} is not open")
            if not ghmod.is_trusted(_login(pr)):
                errors.append(f"PR #{pr['number']} author is not trusted")
            head = pr.get("head") or {}
            if (head.get("repo") or {}).get("full_name", "").lower() != os.environ.get("GITHUB_REPOSITORY", "").lower():
                errors.append(f"PR #{pr['number']} head is not in this repository")
            if first_closes(pr.get("body")) != n:
                errors.append(f"PR #{pr['number']} does not close #{n}")
            branch = head.get("ref") or ""
    else:
        raise PrepareError(f"bad mode {mode!r}")
    if not BRANCH_RE.match(branch) or not branch.startswith(f"task/{n}-"):
        errors.append(f"branch {branch[:80]!r} is not task/{n}-<slug>")
    if errors:
        raise PrepareError("; ".join(errors))
    tier, model, turns, budget = tier_settings(cfg, mode, tier or blk.effort)
    return {"issue": n, "title": issue.get("title") or "", "mode": mode, "tier": tier, "model": model,
            "max_turns": turns, "budget_usd": budget, "branch": branch,
            "pr": pr["number"] if pr else None, "attempt": attempt or claim["attempt"] or 1,
            "paths": blk.paths, "must_pass": blk.must_pass, "read_first": blk.read_first,
            "done_when": blk.done_when, "merge": blk.merge, "inputs": blk.inputs,
            "reason": reason if mode == "fix" else "build"}


def build_prompt(mode, issue, extras):
    """Pure. `extras`: branch_exists, handoff, pr, pr_handoff, reason, digest, failed_checks, review."""
    if mode == "probe":
        return "Reply with the single word ok.\n"
    n, title, body = issue["number"], issue.get("title") or "", issue.get("body") or ""
    if mode == "build":
        parts = ["You are a builder. Read docs/roles/BUILDER.md first and follow it.",
                 f"# Task #{n}: {title}", body]
        if extras.get("branch_exists"):
            parts.append('The branch already holds earlier work: read "git log --oneline origin/main..HEAD" '
                         "and continue from it.")
        if extras.get("handoff"):
            parts.append("## Latest handoff on the issue\n\n" + extras["handoff"])
        return "\n\n".join(parts) + "\n"
    parts = ['You are a fixer. Read docs/roles/BUILDER.md ("Fixer" section) first.',
             f"# Task #{n}: {title} (PR #{extras.get('pr')})", body]
    if extras.get("pr_handoff"):
        parts.append("## Latest handoff on the PR\n\n" + extras["pr_handoff"])
    reason = extras.get("reason")
    if reason == "red":
        text = "## Why: the verdict is red\n\n"
        text += "\n".join((extras.get("digest") or "(no CI digest comment found)").splitlines()[:60])
        checks = extras.get("failed_checks") or []
        if checks:
            text += "\n\nFailed check runs on the head:\n" + "\n".join(f"- {c}: {k}" for c, k in checks)
        parts.append(text)
    elif reason == "conflict":
        parts.append("## Why: the branch conflicts with main\n\nMerge origin/main into the branch, resolve "
                     "the conflicts within the task's paths, run the must-pass commands, and commit the merge.")
    elif reason == "review":
        parts.append("## Why: changes were requested\n\n" + (extras.get("review") or "(no Changes requested: comment found)"))
    return "\n\n".join(parts) + "\n"


def gather_extras(gh, task, issue_comments, pr):
    extras = {"pr": task["pr"], "reason": task["reason"]}
    branch = quote(task["branch"], safe="/")
    try:
        gh.get(f"/repos/{{repo}}/git/ref/heads/{branch}")
        extras["branch_exists"] = True
    except ghmod.GitHubError as exc:
        if exc.status != 404:
            raise
        extras["branch_exists"] = False
    if task["mode"] == "build":
        h = latest_trusted(issue_comments, "Handoff:")
        extras["handoff"] = h["body"] if h else ""
        return extras
    pr_comments = gh.get_all(f"/repos/{{repo}}/issues/{pr['number']}/comments")
    h = latest_trusted(pr_comments, "**Handoff")
    extras["pr_handoff"] = h["body"] if h else ""
    if task["reason"] == "red":
        digests = [c for c in pr_comments if _login(c) == DIGEST_BOT and
                   ((c.get("body") or "").startswith(DIGEST_MARKER) or "<!-- ci-digest" in (c.get("body") or ""))]
        extras["digest"] = digests[-1]["body"] if digests else ""
        runs = gh.get_all(f"/repos/{{repo}}/commits/{pr['head']['sha']}/check-runs")
        extras["failed_checks"] = [(r.get("name", "?"), r.get("conclusion")) for r in runs
                                   if r.get("conclusion") in FAILED]
    elif task["reason"] == "review":
        r = latest_trusted(pr_comments, "Changes requested:")
        extras["review"] = r["body"] if r else ""
    return extras


def load(gh, cfg, mode, issue_no, pr_no, tier, attempt, reason):
    """Fetch and check; returns (task, issue, issue_comments, pr). Used by publish.py as well."""
    if mode == "probe":
        return plan(cfg, "probe", None, []), None, [], None
    issue = gh.get(f"/repos/{{repo}}/issues/{issue_no}")
    comments = gh.get_all(f"/repos/{{repo}}/issues/{issue_no}/comments")
    pr = gh.get(f"/repos/{{repo}}/pulls/{pr_no}") if mode == "fix" and pr_no else None
    return plan(cfg, mode, issue, comments, pr, tier, attempt, reason), issue, comments, pr


NATIVE_PREFIXES = ("native/", "engine/", "host/", "modules/", "sdk/", "tests/native")


def native_task(task) -> bool:
    """0040 §3 step 2 (A276): a task whose allowed paths reach native code gets the staged native build
    dependencies (`build/deps-cache`), so its builder can run the native build offline."""
    return any(isinstance(p, str) and p.lstrip("./").startswith(NATIVE_PREFIXES) for p in task.get("paths") or ())


def write_output(pairs):
    path = os.environ.get("GITHUB_OUTPUT")
    if not path:
        return
    with open(path, "a", encoding="utf-8") as handle:
        for k, v in pairs.items():
            handle.write(f"{k}={str(v).replace(chr(10), ' ').replace(chr(13), ' ')}\n")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--issue", type=int, help="task issue (not needed for probe)")
    ap.add_argument("--mode", required=True, choices=("build", "fix", "probe"))
    ap.add_argument("--pr", type=int, help="the PR to fix (mode fix)")
    ap.add_argument("--tier", default="", help="light|standard|heavy (empty: the block's effort)")
    ap.add_argument("--attempt", default="", help="attempt number (empty: from the claim, else 1)")
    ap.add_argument("--reason", default="", help="fix reason: red|conflict|review (empty: red)")
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)
    if args.mode != "probe" and not args.issue:
        ap.error("--issue is required for build and fix")
    if args.attempt and not args.attempt.isdigit():
        ap.error("--attempt must be a number")
    reason = (args.reason or "red") if args.mode == "fix" else ""
    gh = ghmod.GitHub()
    cfg = block.load_config()
    try:
        task, issue, comments, pr = load(gh, cfg, args.mode, args.issue, args.pr, args.tier,
                                         int(args.attempt) if args.attempt else None, reason)
    except PrepareError as exc:
        summary(f"❌ prepare: {exc}")
        return 1
    extras = {"branch_exists": False} if args.mode == "probe" else gather_extras(gh, task, comments, pr)
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "task.json"), "w", encoding="utf-8") as handle:
        json.dump(task, handle, indent=1)
    with open(os.path.join(args.out, "prompt.md"), "w", encoding="utf-8") as handle:
        handle.write(build_prompt(args.mode, issue, extras))
    write_output({"model": task["model"], "max_turns": task["max_turns"], "budget_usd": task["budget_usd"],
                  "branch": task["branch"], "branch_exists": str(extras["branch_exists"]).lower(),
                  "inputs": ",".join(task["inputs"]), "native": str(native_task(task)).lower()})
    summary(f"prepare: {args.mode} #{task['issue']} tier {task['tier']} model {task['model']} "
            f"branch {task['branch'] or '-'} (exists: {str(extras['branch_exists']).lower()})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
