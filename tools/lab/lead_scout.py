# SPDX-License-Identifier: GPL-3.0-only
"""Lead scout (A177): one zero-token digest of everything a lead run can act on.

Run it first in every lead run instead of browsing GitHub:

    python tools/lab/lead_scout.py            # prints Markdown
    python tools/lab/lead_scout.py --json     # the raw snapshot, for debugging

It reads GitHub only (through the `gh` CLI, already signed in on the laptop) and writes nothing.
`digest()` is pure: snapshot in, Markdown out, so every rule has a test without the network.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from datetime import datetime, timezone

OWNER = "kalharbi11"
LAB = f"{OWNER}/wirescape-lab"
SIDE_REPOS = (f"{OWNER}/wirescape-test", f"{OWNER}/wirescape-headless")
BOARD, CODEX = 855, 857
CONFIG = os.path.join(os.path.dirname(os.path.abspath(__file__)), "config.json")
TASKS_MD = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "docs", "workflow", "TASKS.md")

NEEDS = ("needs/lead", "needs/architect", "needs/owner", "needs/design-review")
STATUSES = ("status/queued", "status/ready", "status/in-progress", "status/review", "status/blocked")
# Board "next:" texts that mean a PR waits for a person or a lead, not for CI or Tick.
STUCK_NEXT = ("fixer done, no new head", "lead:", "mergeable state dirty", "mergeable state unknown",
              "held (draft or needs label)", "fix rounds used up")
_CLAIM = re.compile(r"^Claimed: (\S+); (\S+); expires (\S+)")
_BOARD_PR = re.compile(r"^- #(\d+) (.*?): (\w+); next: (.*)$")


def ts(value) -> datetime | None:
    if not value:
        return None
    try:
        return datetime.fromisoformat(str(value).replace("Z", "+00:00"))
    except ValueError:
        return None


def age_min(now: datetime, value) -> float | None:
    t = ts(value)
    return None if t is None else (now - t).total_seconds() / 60


def fmt_age(minutes: float | None) -> str:
    if minutes is None:
        return "?"
    if minutes < 90:
        return f"{int(minutes)}m"
    if minutes < 48 * 60:
        return f"{minutes / 60:.1f}h"
    return f"{minutes / 1440:.1f}d"


def labels(item: dict) -> list[str]:
    return [x if isinstance(x, str) else x.get("name", "") for x in item.get("labels", [])]


def status(item: dict) -> str | None:
    return next((x for x in labels(item) if x in STATUSES), None)


def lab_state(board_body: str) -> dict:
    m = re.search(r"<!-- lab-state\n(.*?)\n-->", board_body or "", re.S)
    try:
        return json.loads(m.group(1)) if m else {}
    except json.JSONDecodeError:
        return {}


def board_prs(board_body: str) -> list[dict]:
    """The board's "### Pull requests" lines: number, title, verdict, next."""
    out, inside = [], False
    for line in (board_body or "").splitlines():
        if line.startswith("### "):
            inside = line.strip() == "### Pull requests"
            continue
        m = _BOARD_PR.match(line) if inside else None
        if m:
            out.append({"number": int(m.group(1)), "title": m.group(2), "verdict": m.group(3), "next": m.group(4)})
    return out


def next_rows(tasks_md: str) -> list[str]:
    """`**Next ...:**` paragraphs of TASKS.md: the rows the Architect left for the next filing."""
    return [ln.strip() for ln in (tasks_md or "").splitlines() if ln.strip().startswith("**Next")]


def first_line(text: str, n: int = 140) -> str:
    line = next((ln.strip() for ln in (text or "").splitlines() if ln.strip()), "")
    return line[:n] + ("…" if len(line) > n else "")


def digest(snap: dict, now: datetime, cfg: dict) -> str:
    st = lab_state(snap.get("board_body", ""))
    issues = [i for i in snap.get("issues", []) if "pull_request" not in i]
    prs = {p["number"]: p for p in snap.get("pulls", [])}
    queue_low, slots = cfg.get("queue_low", 18), cfg.get("slots", 6)
    count = {s: [i for i in issues if status(i) == s] for s in STATUSES}
    filled = len(count["status/queued"]) + len(count["status/ready"]) + len(count["status/in-progress"])
    out = [f"# Lead scout {now.strftime('%Y-%m-%d %H:%MZ')}", ""]

    # ---- Pulse ----
    tick_age = age_min(now, st.get("last_tick"))
    codex = first_line(snap.get("codex_body", ""))
    out += ["## Pulse",
            f"- Tick: last {fmt_age(tick_age)} ago" + ("  **STALE: start agent-tick.yml once**" if (tick_age or 0) > 30 else ""),
            f"- Board labels: {', '.join(snap.get('board_labels', [])) or 'none'}",
            f"- Codex line: `{codex}`",
            f"- Queue: {len(count['status/ready'])} ready, {len(count['status/queued'])} queued, "
            f"{len(count['status/in-progress'])} in progress, {len(count['status/review'])} in review, "
            f"{len(count['status/blocked'])} blocked; queue_low {queue_low}, slots {slots}"
            + (f"  **LOW by {queue_low - filled}: file tasks**" if filled < queue_low else ""),
            f"- Flags: {json.dumps(st.get('flags') or {})}; Architect runs today: {(st.get('day') or {}).get('architect_runs', '?')}",
            ""]

    # ---- Do now ----
    todo: list[tuple[int, str]] = []
    for i in issues + [dict(p, _pr=True) for p in snap.get("pr_issues", [])]:
        ls, n = labels(i), i["number"]
        kind = "PR" if i.get("_pr") else "issue"
        if "needs/lead" in ls:
            todo.append((0, f"needs/lead {kind} #{n} {i['title'][:70]} ({fmt_age(age_min(now, i.get('updated_at')))} since update)"))
    for i in count["status/blocked"]:
        if "needs/lead" not in labels(i) and "needs/owner" not in labels(i):
            todo.append((1, f"blocked with no needs/* #{i['number']} {i['title'][:70]}: find why, retry or hand over"))
    for i in count["status/in-progress"]:
        claim = i.get("_claim")
        if claim and (age_min(now, claim.get("expires")) or -1) > 0:
            todo.append((1, f"expired claim #{i['number']} ({claim['who']}, expired {fmt_age(age_min(now, claim['expires']))} ago)"))
    for b in board_prs(snap.get("board_body", "")):
        if any(b["next"].startswith(s) for s in STUCK_NEXT):
            todo.append((1, f"PR #{b['number']} {b['title'][:60]}: {b['verdict']}, next `{b['next']}`"))
    for p in prs.values():
        if p.get("mergeable_state") == "dirty" and not any(b["number"] == p["number"] for b in board_prs(snap.get("board_body", ""))):
            todo.append((2, f"PR #{p['number']} conflicts with main (not a tracked task PR): merge main or close if superseded"))
    for r in snap.get("main_runs", []):
        if r.get("conclusion") in ("failure", "timed_out", "startup_failure"):
            todo.append((1, f"main is red: {r['name']} ({r.get('head_sha', '')[:7]}, {fmt_age(age_min(now, r.get('created_at')))} ago) {r.get('html_url', '')}: "
                            "read the first error; file a fix task or a facts row"))
    for h in snap.get("handoff_asks", []):
        todo.append((1, f"builder asks the lead on #{h['number']}: {h['line']}"))
    out += ["## Do now (lead)"] + ([f"{k + 1}. {t}" for k, (_, t) in enumerate(sorted(todo, key=lambda x: x[0]))] or ["- nothing"]) + [""]

    # ---- Architect inbox ----
    arch = [i for i in issues + snap.get("pr_issues", []) if "needs/architect" in labels(i)]
    out += ["## Architect inbox (triage the mechanical kinds; LEAD.md)"]
    out += [f"- #{i['number']} {i['title'][:80]} ({fmt_age(age_min(now, i.get('updated_at')))})"
            + ("  [Codex triage posted]" if i.get("_triaged") else "") for i in arch] or ["- empty"]
    out += [""]

    # ---- Queue ----
    out += ["## Queue (file from TASKS.md when LOW)",
            f"- Ready: {', '.join('#%d' % i['number'] for i in count['status/ready']) or 'none'}",
            f"- Queued: {', '.join('#%d' % i['number'] for i in count['status/queued']) or 'none'}"]
    out += [f"- {first_line(r, 300)}" for r in next_rows(snap.get("tasks_md", ""))[-3:]]
    out += [""]

    # ---- Owner ----
    owner = [i for i in issues + snap.get("pr_issues", []) if "needs/owner" in labels(i)]
    out += ["## Needs the owner (do not answer; check each still has a one-line question)"]
    out += [f"- #{i['number']} {i['title'][:80]}" for i in owner] or ["- none"]
    out += [""]

    # ---- Other repos ----
    out += ["## wirescape-test and wirescape-headless"]
    side = snap.get("side", {})
    lines = []
    for repo in SIDE_REPOS:
        s = side.get(repo, {})
        for i in s.get("items", []):
            ls = [x for x in labels(i) if x in NEEDS or x.startswith("agent/blocked") or x == "owner-decides"]
            if ls:
                lines.append(f"- {repo.split('/')[1]} #{i['number']} {i['title'][:70]} [{', '.join(ls)}]")
        for p in s.get("pulls", []):
            a = age_min(now, p.get("updated_at"))
            if (a or 0) > 24 * 60:
                lines.append(f"- {repo.split('/')[1]} PR #{p['number']} idle {fmt_age(a)}: {p['title'][:70]}")
        for r in s.get("main_runs", []):
            if r.get("conclusion") in ("failure", "timed_out", "startup_failure"):
                lines.append(f"- {repo.split('/')[1]} main red: {r['name']} {r.get('html_url', '')}")
    out += lines or ["- nothing waiting"]
    return "\n".join(out) + "\n"


# ---------------- fetch (network) ----------------
def gh(path: str) -> object:
    r = subprocess.run(["gh", "api", "-X", "GET", path], capture_output=True, text=True, check=False)
    if r.returncode != 0:
        raise SystemExit(f"gh api {path}: {r.stderr.strip()[:300]}")
    return json.loads(r.stdout or "null")


def latest_main_runs(repo: str) -> list[dict]:
    runs = gh(f"repos/{repo}/actions/runs?branch=main&event=push&per_page=60").get("workflow_runs", [])
    seen, out = set(), []
    for r in runs:  # newest first: keep each workflow's latest completed run
        if r.get("status") != "completed" or r["name"] in seen:
            continue
        seen.add(r["name"])
        out.append({k: r.get(k) for k in ("name", "conclusion", "head_sha", "created_at", "html_url")})
    return out


def fetch() -> dict:
    snap: dict = {}
    board = gh(f"repos/{LAB}/issues/{BOARD}")
    snap["board_body"], snap["board_labels"] = board.get("body", ""), labels(board)
    snap["codex_body"] = gh(f"repos/{LAB}/issues/{CODEX}").get("body", "")
    items = gh(f"repos/{LAB}/issues?state=open&per_page=100")
    snap["issues"] = [i for i in items if "pull_request" not in i and i["number"] not in (BOARD, CODEX, 856)]
    snap["pr_issues"] = [i for i in items if "pull_request" in i]
    snap["pulls"] = []
    for p in snap["pr_issues"]:
        if "needs/lead" in labels(p) or "needs/architect" in labels(p):
            d = gh(f"repos/{LAB}/pulls/{p['number']}")
            snap["pulls"].append({k: d.get(k) for k in ("number", "title", "mergeable_state", "draft")})
    asks = []
    for i in snap["issues"]:
        ls = labels(i)
        if not ({"status/in-progress", "status/blocked"} & set(ls) or "needs/architect" in ls):
            continue
        comments = gh(f"repos/{LAB}/issues/{i['number']}/comments?per_page=100")
        claims = [c for c in comments if _CLAIM.match(c.get("body", ""))]
        if claims:
            m = _CLAIM.match(claims[-1]["body"])
            i["_claim"] = {"who": m.group(1), "expires": m.group(3).rstrip(";")}
        i["_triaged"] = any(c.get("body", "").startswith("Codex triage:") for c in comments)
        for c in comments[-3:]:
            for ln in c.get("body", "").splitlines():
                if ln.startswith(("**Needs lead:**", "Needs lead:", "Blocked: needs")):
                    asks.append({"number": i["number"], "line": ln.strip()[:200]})
    snap["handoff_asks"] = asks
    snap["main_runs"] = latest_main_runs(LAB)
    snap["side"] = {}
    for repo in SIDE_REPOS:
        try:
            its = gh(f"repos/{repo}/issues?state=open&per_page=100")
            snap["side"][repo] = {
                "items": [i for i in its if "pull_request" not in i],
                "pulls": [{"number": i["number"], "title": i["title"], "updated_at": i["updated_at"]}
                          for i in its if "pull_request" in i],
                "main_runs": latest_main_runs(repo)}
        except SystemExit as e:  # a repo the token cannot read is reported, not fatal
            snap["side"][repo] = {"items": [], "pulls": [], "main_runs": [], "error": str(e)}
    try:
        with open(TASKS_MD, encoding="utf-8") as f:
            snap["tasks_md"] = f.read()
    except OSError:
        snap["tasks_md"] = ""
    return snap


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--json", action="store_true", help="print the raw snapshot instead of the digest")
    args = ap.parse_args(argv)
    with open(CONFIG, encoding="utf-8") as f:
        cfg = json.load(f)
    snap = fetch()
    if args.json:
        json.dump(snap, sys.stdout, indent=1, default=str)
    else:
        sys.stdout.write(digest(snap, datetime.now(timezone.utc), cfg))
    return 0


if __name__ == "__main__":
    sys.exit(main())
