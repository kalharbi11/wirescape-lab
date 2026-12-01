# SPDX-License-Identifier: GPL-3.0-only
"""One read of the lab's GitHub state for agents (0032 stage 2).

    python3 tools/lab/snapshot.py --json        # the dict
    python3 tools/lab/snapshot.py --markdown    # under 120 lines, with an omitted-count line

`fetch()` reads the API (read-only, trusted authors only is applied in `summarize`);
`summarize()` is pure: fixtures in, dict out. `build()` is the two together.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
from datetime import datetime, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402

STATUSES = ("status/queued", "status/ready", "status/in-progress", "status/review", "status/blocked")
IN_FLIGHT = {"queued", "in_progress", "requested", "waiting", "pending"}
WORKFLOWS = ("agent-build.yml", "agent-architect.yml")
MAX_LINES = 120
_REVIEWED = re.compile(r"^Reviewed ([0-9a-f]{7,40})\b")
_APPROVAL = re.compile(r"^Approved for merge ([0-9a-f]{7,40})\b")
_CLOSES = re.compile(r"(?i)\bcloses\s+#(\d+)\b")
# Board "next:" texts that mean a PR waits for a person (from the lead scout draft).
STUCK_NEXT = ("fixer done, no new head", "lead:", "mergeable state dirty", "mergeable state unknown",
              "held (draft or needs label)", "fix rounds used up")


def ts(value) -> datetime | None:
    if not value:
        return None
    try:
        t = datetime.fromisoformat(str(value).replace("Z", "+00:00"))
    except ValueError:
        return None
    return t if t.tzinfo else t.replace(tzinfo=timezone.utc)


def age_min(now: datetime, value) -> float | None:
    t = ts(value)
    return None if t is None else round((now - t).total_seconds() / 60, 1)


def fmt_age(minutes: float | None) -> str:
    if minutes is None:
        return "?"
    if minutes < 90:
        return f"{int(minutes)}m"
    if minutes < 48 * 60:
        return f"{minutes / 60:.1f}h"
    return f"{minutes / 1440:.1f}d"


def codex_presence(line: str, now: datetime, online_minutes: int = 15) -> str:
    """`codex: state=online; last_seen=...` -> `online`, `offline`, `cooldown`; anything missing is `offline`."""
    seen = re.search(r"last_seen\s*[:=]\s*([0-9][0-9T:.+\-Z]*)", line or "")
    state = re.search(r"\bstate\s*[:=]\s*([\w-]+)", line or "")
    if not seen or not state:
        return "offline"
    s = state.group(1).lower()
    if s.startswith("cooldown"):
        return "cooldown"
    a = age_min(now, seen.group(1))
    if s.startswith("offline") or a is None or not -5 <= a <= online_minutes:
        return "offline"
    return "online"


def review_state(head_sha: str, pushed_at, comments: list[dict]) -> str:
    """The latest trusted verdict comment that applies to this exact head."""
    pushed = ts(pushed_at)
    best, best_t = "none", None
    for c in comments:
        body, t = c.get("body") or "", ts(c.get("created_at"))
        state = None
        if (m := _APPROVAL.match(body)) and head_sha.startswith(m.group(1)):
            state = "approved"
        elif (m := _REVIEWED.match(body)) and head_sha.startswith(m.group(1)):
            state = "reviewed ok"
        elif body.startswith("Changes requested:") and (pushed is None or (t and t >= pushed)):
            state = "changes requested"
        if state and (best_t is None or (t and t >= best_t)):
            best, best_t = state, t or best_t
    return best


def _labels(item: dict) -> list[str]:
    return [x if isinstance(x, str) else x.get("name", "") for x in item.get("labels", [])]


def summarize(raw: dict, cfg: dict, now: datetime) -> dict:
    trusted = lambda login: ghmod.is_trusted(login)  # noqa: E731
    tasks, needs = [], []
    for i in raw.get("issues", []):
        if not trusted(i.get("author")):
            continue
        ls = _labels(i)
        st = next((x for x in ls if x in STATUSES), None)
        since = (i.get("label_since") or {})
        for n in (x for x in ls if x.startswith("needs/")):
            needs.append({"number": i["number"], "title": i["title"], "label": n, "kind": "pr" if i.get("is_pr") else "issue",
                          "age_min": age_min(now, since.get(n) or i.get("updated_at"))})
        if i.get("is_pr") or st is None:
            continue
        b, errs = block.parse_block(i.get("body") or "")
        tasks.append({"number": i["number"], "title": i["title"], "status": st,
                      "block": None if b is None else {"paths": b.paths, "effort": b.effort, "merge": b.merge,
                                                       "depends": b.depends, "runner": b.runner, "order": b.order,
                                                       "release": b.release},
                      "block_errors": errs if b is None else []})
    by_n = {t["number"]: t for t in tasks}
    prs = []
    for p in raw.get("prs", []):
        if not trusted(p.get("author")):
            continue
        comments = [c for c in p.get("comments", []) if trusted(c.get("author"))]
        v = p.get("verdict") or {}
        m = _CLOSES.search(p.get("body") or "")
        prs.append({"number": p["number"], "title": p["title"], "head_sha": p["head_sha"], "task_issue": int(m.group(1)) if m else None,
                    "verdict": v.get("state") or "none", "review": review_state(p["head_sha"], p.get("head_pushed_at"), comments),
                    "draft": bool(p.get("draft")), "labels": _labels(p)})
    needs.sort(key=lambda x: -(x["age_min"] or 0))
    # Queue: a ready task whose paths overlap a task in progress or one with an open PR waits (SR16).
    busy = [t["block"]["paths"] for t in tasks if t["status"] == "status/in-progress" and t["block"]]
    busy += [by_n[p["task_issue"]]["block"]["paths"] for p in prs
             if p["task_issue"] in by_n and by_n[p["task_issue"]]["block"] and by_n[p["task_issue"]]["status"] != "status/in-progress"]
    never = cfg.get("never_dispatch_paths", [])
    ok = blocked = 0
    for t in tasks:
        b = t["block"]
        if t["status"] != "status/ready" or not b or b["runner"] == "local" or block.touches(b["paths"], never):
            continue
        if any(block.paths_overlap(b["paths"], q) for q in busy):
            blocked += 1
        else:
            ok += 1
    counts = {s: sum(1 for t in tasks if t["status"] == s) for s in STATUSES}
    flight = [{"workflow": r["workflow"], "title": r.get("display_title") or "", "status": r["status"],
               "age_min": age_min(now, r.get("created_at"))} for r in raw.get("runs", []) if r.get("status") in IN_FLIGHT]
    line = raw.get("codex_line") or ""
    return {"generated": now.strftime("%Y-%m-%dT%H:%M:%SZ"), "tasks": tasks, "counts": counts, "prs": prs, "needs": needs,
            "jobs_in_flight": flight, "codex": {"presence": codex_presence(line, now, cfg.get("codex_online_minutes", 15)), "line": line},
            "queue": {"ready_dispatchable": ok, "ready_blocked_by_overlap": blocked}}


def render_markdown(snap: dict, max_lines: int = MAX_LINES) -> str:
    c, q = snap["counts"], snap["queue"]
    out = [f"# Lab snapshot {snap['generated']}", "",
           f"- Codex: {snap['codex']['presence']}",
           "- Tasks: " + ", ".join(f"{c[s]} {s.split('/')[1]}" for s in STATUSES),
           f"- Ready: {q['ready_dispatchable']} dispatchable, {q['ready_blocked_by_overlap']} blocked by path overlap",
           f"- Jobs in flight: {len(snap['jobs_in_flight'])}", ""]

    def section(title: str, rows: list[str], cap: int) -> None:
        out.append(f"## {title}")
        out.extend(rows[:cap] or ["- none"])
        if len(rows) > cap:
            out.append(f"- … {len(rows) - cap} omitted")
        out.append("")

    section("Needs", [f"- {n['label']} {n['kind']} #{n['number']} {n['title'][:70]} ({fmt_age(n['age_min'])})" for n in snap["needs"]], 25)
    section("Pull requests", [f"- #{p['number']} {p['title'][:60]} {p['head_sha'][:7]}: verdict {p['verdict']}, review {p['review']}"
                              for p in snap["prs"]], 30)
    section("Jobs in flight", [f"- {j['workflow']} {j['title'][:60]} {j['status']} ({fmt_age(j['age_min'])})" for j in snap["jobs_in_flight"]], 10)
    active = [t for t in snap["tasks"] if t["status"] in ("status/ready", "status/in-progress", "status/blocked")]
    section("Tasks (ready, in progress, blocked)", [f"- #{t['number']} {t['status'].split('/')[1]} {t['title'][:70]}" for t in active], 30)
    if len(out) > max_lines:
        extra = len(out) - (max_lines - 1)
        out = out[:max_lines - 1] + [f"- … {extra} lines omitted"]
    return "\n".join(out) + "\n"


# ---------------- fetch (network, read-only) ----------------
def _timeline(gh, n: int) -> tuple[dict, list[dict]]:
    since, comments = {}, []
    for ev in gh.get_all(f"/repos/{{repo}}/issues/{n}/timeline"):
        if ev.get("event") == "labeled":
            since[(ev.get("label") or {}).get("name", "")] = ev.get("created_at")
        elif ev.get("event") == "commented":
            who = (ev.get("user") or ev.get("actor") or {}).get("login", "")
            comments.append({"author": who, "body": ev.get("body") or "", "created_at": ev.get("created_at")})
    return since, comments


def fetch(gh, cfg: dict) -> dict:
    special = {cfg["board_issue"], cfg["ledger_issue"], cfg["codex_issue"]}
    codex = gh.get(f"/repos/{{repo}}/issues/{cfg['codex_issue']}")
    issues = []
    for raw in gh.get_all("/repos/{repo}/issues", state="open"):
        if raw["number"] in special:
            continue
        ls = [lb["name"] for lb in raw.get("labels", [])]
        item = {"number": raw["number"], "title": raw["title"], "body": raw.get("body") or "", "labels": ls,
                "author": raw["user"]["login"], "updated_at": raw["updated_at"], "is_pr": "pull_request" in raw,
                "label_since": {}}
        if any(x.startswith("needs/") for x in ls):
            item["label_since"], _ = _timeline(gh, raw["number"])
        issues.append(item)
    prs = []
    for raw in gh.get_all("/repos/{repo}/pulls", state="open"):
        if not ghmod.is_trusted(raw["user"]["login"]):
            continue
        sha = raw["head"]["sha"]
        _, comments = _timeline(gh, raw["number"])
        st = gh.get(f"/repos/{{repo}}/commits/{sha}/status")
        cur = next((s for s in st.get("statuses", []) if s.get("context") == "lab/verdict"), None)
        prs.append({"number": raw["number"], "title": raw["title"], "body": raw.get("body") or "", "author": raw["user"]["login"],
                    "head_sha": sha, "draft": raw.get("draft", False), "labels": [lb["name"] for lb in raw.get("labels", [])],
                    "comments": comments, "head_pushed_at": gh.get(f"/repos/{{repo}}/git/commits/{sha}")["committer"]["date"],
                    "verdict": {"state": cur["state"]} if cur else None})
    runs = []
    for wf in WORKFLOWS:
        for r in gh.get(f"/repos/{{repo}}/actions/workflows/{wf}/runs", per_page=100).get("workflow_runs", []):
            if r.get("status") in IN_FLIGHT:
                runs.append({"workflow": wf, "display_title": r.get("display_title"), "status": r["status"], "created_at": r.get("created_at")})
    return {"issues": issues, "prs": prs, "runs": runs, "codex_line": ((codex.get("body") or "").splitlines() or [""])[0]}


def build(gh, cfg: dict, now: datetime) -> dict:
    return summarize(fetch(gh, cfg), cfg, now)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--markdown", action="store_true")
    args = ap.parse_args(argv)
    cfg = block.load_config()
    snap = build(ghmod.GitHub(repo=cfg["repo"]), cfg, datetime.now(timezone.utc))
    if args.json or not args.markdown:
        print(json.dumps(snap, indent=2))
    if args.markdown:
        print(render_markdown(snap), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
