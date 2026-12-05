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
_CLAIM = re.compile(r"^Claimed:\s*builder/(\w+);\s*([^;]+);\s*expires\s+([^;\s]+)")  # tick._CLAIM shape
_FIXER = re.compile(r"^fix #(\d+) pr (\d+)")
DESIGN_RECORD = ["proposals/**", "docs/workflow/STANDING.md", "docs/context/CONSTRAINTS.md", "docs/workflow/milestones/**"]
ROLE_LABEL = {"architect": "needs/architect", "lead": "needs/lead"}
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


def _cls(c: str, role: str | None, why: str) -> dict:
    return {"class": c, "role": role, "why": why}


def classify(item: dict, now: datetime, cfg: dict) -> dict:
    """Class of one item (0034 §6.3): actionable, stale, waiting or none. Pure.

    PR keys: kind="pr", labels, verdict, review, head_pushed_at, files, merge, fixer.
    Issue keys: labels, status, comments (trusted only), open_deps."""
    ls = set(item.get("labels") or [])
    if item.get("kind") == "pr":
        v = item.get("verdict") or "none"
        if v == "pending":
            a = age_min(now, item.get("head_pushed_at"))
            if item.get("fixer"):
                return _cls("waiting", None, "fixer job in flight")  # a live fixer wins over a stuck verdict
            if a is not None and a > cfg["verdict_stuck_minutes"]:
                return _cls("stale", "lead", f"verdict pending {fmt_age(a)} since the head push")
            return _cls("waiting", None, "verdict pending")
        if item.get("fixer"):
            return _cls("waiting", None, "fixer job in flight")
        if v in ("failure", "error"):
            used = sum(1 for k in range(1, cfg.get("max_fix_rounds", 2) + 1) if f"fix-round/{k}" in ls)
            if used < cfg.get("max_fix_rounds", 2):
                return _cls("waiting", None, "red, fix rounds left")
            return _cls("actionable", "lead", "red, fix rounds used up")
        if v == "success":
            design = cfg.get("design_record_paths", DESIGN_RECORD)
            if "needs/architect" in ls:
                return _cls("actionable", "architect", "green with needs/architect")
            if any(block.glob_match(f, g) for f in item.get("files") or [] for g in design):
                return _cls("actionable", "architect", "green, a changed file is in the design record")
            if "needs/lead" in ls:
                return _cls("actionable", "lead", "green with needs/lead")
            if item.get("merge") == "architect" and item.get("review") == "reviewed ok":
                return _cls("actionable", "lead", "green, reviewed ok at the head, merge: architect, no approval")
        return _cls("none", None, "nothing to do")
    for role in ("architect", "lead"):
        if ROLE_LABEL[role] in ls:
            return _cls("actionable", role, f"needs/{role}")
    if "needs/owner" in ls:
        return _cls("waiting", None, "needs/owner")
    comments = sorted(item.get("comments") or [], key=lambda c: ts(c.get("created_at")) or datetime.min.replace(tzinfo=timezone.utc))
    if item.get("status") == "status/in-progress":
        claims = [c for c in comments if (c.get("body") or "").startswith("Claimed:")]
        m = _CLAIM.match(claims[-1]["body"]) if claims else None
        exp = ts(m.group(3)) if m else None
        if exp is not None and (now - exp).total_seconds() / 60 > cfg["claim_grace_minutes"]:
            return _cls("stale", "lead", f"claim expired {fmt_age(age_min(now, m.group(3)))} ago")
    if comments and (comments[-1].get("body") or "").startswith("Released: dispatch failed"):
        return _cls("stale", "lead", "dispatch failed")
    if item.get("open_deps"):
        return _cls("waiting", None, "waits for " + ", ".join(f"#{d}" for d in item["open_deps"]))
    return _cls("none", None, "nothing to do")


def summarize(raw: dict, cfg: dict, now: datetime) -> dict:
    trusted = lambda login: ghmod.is_trusted(login)  # noqa: E731
    tasks, needs, items = [], [], []
    open_nums = {x["number"] for x in raw.get("issues", [])} | {x["number"] for x in raw.get("prs", [])}
    fixers = {int(m.group(2)) for r in raw.get("runs", []) if r.get("status") in IN_FLIGHT
              and (m := _FIXER.match(r.get("display_title") or ""))}
    classes = {}  # ("issue"|"pr", number) -> classification
    for i in raw.get("issues", []):
        if not trusted(i.get("author")):
            continue
        ls = _labels(i)
        if not i.get("is_pr"):
            items.append({"number": i["number"], "kind": "issue", "labels": sorted(ls)})
        bb, _ = block.parse_block(i.get("body") or "")
        cl = classify({"kind": "pr" if i.get("is_pr") else "issue", "labels": ls,
                       "status": next((x for x in ls if x in STATUSES), None),
                       "comments": [c for c in i.get("comments", []) if trusted(c.get("author"))],
                       "open_deps": [d for d in (bb.depends if bb else []) if d in open_nums]}, now, cfg)
        classes[("pr" if i.get("is_pr") else "issue", i["number"])] = cl
        st = next((x for x in ls if x in STATUSES), None)
        since = (i.get("label_since") or {})
        for n in (x for x in ls if x.startswith("needs/")):
            needs.append({"number": i["number"], "title": i["title"], "label": n, "kind": "pr" if i.get("is_pr") else "issue",
                          "age_min": age_min(now, since.get(n) or i.get("updated_at")), "_cls": ("pr" if i.get("is_pr") else "issue", i["number"])})
        if i.get("is_pr") or st is None:
            continue
        b, errs = block.parse_block(i.get("body") or "")
        tasks.append({"number": i["number"], "title": i["title"], "status": st,
                      "block": None if b is None else {"paths": b.paths, "effort": b.effort, "merge": b.merge,
                                                       "depends": b.depends, "runner": b.runner, "order": b.order,
                                                       "release": b.release},
                      "block_errors": errs if b is None else [], **classes[("issue", i["number"])]})
    by_n = {t["number"]: t for t in tasks}
    prs = []
    for p in raw.get("prs", []):
        if not trusted(p.get("author")):
            continue
        comments = [c for c in p.get("comments", []) if trusted(c.get("author"))]
        v = p.get("verdict") or {}
        m = _CLOSES.search(p.get("body") or "")
        task = by_n.get(int(m.group(1))) if m else None
        entry = {"number": p["number"], "title": p["title"], "head_sha": p["head_sha"], "task_issue": int(m.group(1)) if m else None,
                 "verdict": v.get("state") or "none", "review": review_state(p["head_sha"], p.get("head_pushed_at"), comments),
                 "draft": bool(p.get("draft")), "labels": _labels(p)}
        cl = classify({"kind": "pr", "labels": entry["labels"], "verdict": entry["verdict"], "review": entry["review"],
                       "head_pushed_at": p.get("head_pushed_at"), "files": p.get("files"), "fixer": p["number"] in fixers,
                       "merge": ((task or {}).get("block") or {}).get("merge")}, now, cfg)
        classes[("pr", p["number"])] = cl
        items.append({"number": p["number"], "kind": "pr", "labels": sorted(entry["labels"]), "head_sha": p["head_sha"],
                      "verdict": entry["verdict"]})
        prs.append({**entry, **cl})
    for n in needs:
        n.update(classes.get(n.pop("_cls"), _cls("none", None, "")))
    unlabelled = [{"number": n, "kind": k, "role": c["role"], "label": ROLE_LABEL[c["role"]], "why": c["why"]}
                  for (k, n), c in sorted(classes.items(), key=lambda x: x[0][1])
                  if c["class"] == "actionable" and c["role"] in ROLE_LABEL
                  and ROLE_LABEL[c["role"]] not in next((x["labels"] for x in items if x["number"] == n and x["kind"] == k), [])]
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
            "queue": {"ready_dispatchable": ok, "ready_blocked_by_overlap": blocked},
            "unlabelled": unlabelled, "scan": dict(raw.get("scan") or {}), "items": sorted(items, key=lambda x: (x["kind"], x["number"]))}


def render_markdown(snap: dict, max_lines: int = MAX_LINES) -> str:
    c, q, scan = snap["counts"], snap["queue"], snap.get("scan") or {}
    unk = "issues" in scan  # a failed issues read is not zero tasks
    out = ([f"Scan failed: {', '.join(sorted(scan))}", ""] if scan else [])
    out += [f"# Lab snapshot {snap['generated']}", "",
           f"- Codex: {snap['codex']['presence']}",
           "- Tasks: " + ", ".join(f"{'unknown' if unk else c[s]} {s.split('/')[1]}" for s in STATUSES),
           f"- Ready: {'unknown' if unk else q['ready_dispatchable']} dispatchable, "
           f"{'unknown' if unk else q['ready_blocked_by_overlap']} blocked by path overlap",
           f"- Jobs in flight: {'unknown' if 'runs' in scan else len(snap['jobs_in_flight'])}", ""]

    def section(title: str, rows: list[str], cap: int) -> None:
        out.append(f"## {title}")
        out.extend(rows[:cap] or ["- none"])
        if len(rows) > cap:
            out.append(f"- … {len(rows) - cap} omitted")
        out.append("")

    if unk:
        out += ["## Needs", "- unknown", ""]
    else:
        section("Needs", [f"- {n['label']} {n['kind']} #{n['number']} {n['title'][:70]} ({fmt_age(n['age_min'])})" for n in snap["needs"]], 25)
    if snap.get("unlabelled"):
        section("Unlabelled", [f"- {u['kind']} #{u['number']} needs {u['label']}: {u['why']}" for u in snap["unlabelled"]], 10)
    if "prs" in scan:
        out += ["## Pull requests", "- unknown", ""]
    else:
        section("Pull requests", [f"- #{p['number']} {p['title'][:60]} {p['head_sha'][:7]}: verdict {p['verdict']}, review {p['review']}"
                                  for p in snap["prs"]], 30)
    if "runs" in scan:
        out += ["## Jobs in flight", "- unknown", ""]
    else:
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
            comments.append({"id": ev.get("id"), "author": who, "body": ev.get("body") or "",
                             "created_at": ev.get("created_at")})
    return since, comments


def _section(raw: dict, name: str, fn, empty):
    """Run one read; on GitHubError the section is empty and the failure is recorded (P21)."""
    try:
        return fn()
    except ghmod.GitHubError as e:
        raw["scan"][name] = f"failed: HTTP {e.status}"
        return empty


def fetch(gh, cfg: dict) -> dict:
    special = {cfg["board_issue"], cfg["ledger_issue"], cfg["codex_issue"]}
    raw: dict = {"scan": {}}

    def read_codex():
        codex = gh.get(f"/repos/{{repo}}/issues/{cfg['codex_issue']}")
        return ((codex.get("body") or "").splitlines() or [""])[0]

    def read_issues():
        issues = []
        for it in gh.get_all("/repos/{repo}/issues", state="open"):
            if it["number"] in special:
                continue
            ls = [lb["name"] for lb in it.get("labels", [])]
            item = {"number": it["number"], "title": it["title"], "body": it.get("body") or "", "labels": ls,
                    "author": it["user"]["login"], "updated_at": it["updated_at"], "is_pr": "pull_request" in it,
                    "label_since": {}, "comments": []}
            if any(x.startswith("needs/") for x in ls) or "status/in-progress" in ls or "status/ready" in ls:
                item["label_since"], item["comments"] = _timeline(gh, it["number"])
            issues.append(item)
        return issues

    def read_prs():
        prs = []
        for it in gh.get_all("/repos/{repo}/pulls", state="open"):
            if not ghmod.is_trusted(it["user"]["login"]):
                continue
            sha = it["head"]["sha"]
            _, comments = _timeline(gh, it["number"])
            st = gh.get(f"/repos/{{repo}}/commits/{sha}/status")
            cur = next((s for s in st.get("statuses", []) if s.get("context") == "lab/verdict"), None)
            files = []
            for f in gh.get_all(f"/repos/{{repo}}/pulls/{it['number']}/files", max_items=3000):
                files += [f["filename"]] + ([f["previous_filename"]] if f.get("previous_filename") else [])
            prs.append({"number": it["number"], "title": it["title"], "body": it.get("body") or "", "author": it["user"]["login"],
                        "head_sha": sha, "draft": it.get("draft", False), "labels": [lb["name"] for lb in it.get("labels", [])],
                        "comments": comments, "head_pushed_at": gh.get(f"/repos/{{repo}}/git/commits/{sha}")["committer"]["date"],
                        "verdict": {"state": cur["state"]} if cur else None, "files": files})
        return prs

    def read_runs():
        runs = []
        for wf in WORKFLOWS:
            for r in gh.get(f"/repos/{{repo}}/actions/workflows/{wf}/runs", per_page=100).get("workflow_runs", []):
                if r.get("status") in IN_FLIGHT:
                    runs.append({"workflow": wf, "display_title": r.get("display_title"), "status": r["status"], "created_at": r.get("created_at")})
        return runs

    raw["codex_line"] = _section(raw, "codex", read_codex, "")
    raw["issues"] = _section(raw, "issues", read_issues, [])
    raw["prs"] = _section(raw, "prs", read_prs, [])
    raw["runs"] = _section(raw, "runs", read_runs, [])
    return raw


def differences(new: dict, old: dict) -> list[str]:
    """Lines where a `summarize` dict and a `tick.load_snapshot` dict disagree (open numbers, labels,
    PR heads, verdict states, needs/* pairs). Pure; sorted; empty when they agree."""
    names = set(old.get("trusted_logins") or [])
    ok = (lambda a: a in names) if names else ghmod.is_trusted
    failed = set(new.get("scan") or {})  # a section that failed is unknown: no parity, no disagreement
    skip = {k for k, sec in (("issue", "issues"), ("pr", "prs")) if sec in failed}
    o_items = {("issue", i["number"]): {"labels": set(_labels(i))} for i in old.get("issues", []) if ok(i.get("author"))}
    for p in old.get("prs", []):
        if ok(p.get("author")):
            o_items[("pr", p["number"])] = {"labels": set(_labels(p)), "head": p.get("head_sha"),
                                            "verdict": (p.get("verdict") or {}).get("state") or "none"}
    n_items = {(i["kind"], i["number"]): {"labels": set(i["labels"]), "head": i.get("head_sha"), "verdict": i.get("verdict")}
               for i in new.get("items", [])}
    n_items = {k: v for k, v in n_items.items() if k[0] not in skip}
    o_items = {k: v for k, v in o_items.items() if k[0] not in skip}
    out = []
    for k in sorted(n_items.keys() - o_items.keys()):
        out.append(f"{k[0]} #{k[1]}: open only in new")
    for k in sorted(o_items.keys() - n_items.keys()):
        out.append(f"{k[0]} #{k[1]}: open only in old")
    for k in sorted(n_items.keys() & o_items.keys()):
        a, b = n_items[k], o_items[k]
        if a["labels"] != b["labels"]:
            out.append(f"{k[0]} #{k[1]}: labels new {sorted(a['labels'])} old {sorted(b['labels'])}")
        if k[0] == "pr":
            if a["head"] != b["head"]:
                out.append(f"pr #{k[1]}: head new {str(a['head'])[:7]} old {str(b['head'])[:7]}")
            if a["verdict"] != b["verdict"]:
                out.append(f"pr #{k[1]}: verdict new {a['verdict']} old {b['verdict']}")
    pairs = lambda d: {(k[1], lb) for k, v in d.items() for lb in v["labels"] if lb.startswith("needs/")}  # noqa: E731
    pn, po = pairs(n_items), pairs(o_items)
    out += [f"needs {lb} #{n}: only in new" for n, lb in sorted(pn - po)]
    out += [f"needs {lb} #{n}: only in old" for n, lb in sorted(po - pn)]
    return sorted(out)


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
