# SPDX-License-Identifier: GPL-3.0-only
"""Export the ledger and per-task timelines (proposal 0027 §10) for measurement.

Writes OUT/ledger.jsonl, OUT/tasks.json, OUT/summary.md and OUT/README.md. Read-only; with an
empty GH_TOKEN it reads anonymously (public repository, low rate limit).
"""
import argparse
import json
import os
import subprocess
import sys
from collections import defaultdict
from datetime import datetime, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gh as ghmod  # noqa: E402
import ledger  # noqa: E402
from block import parse_block  # noqa: E402

TOKEN_TYPES = ("input", "output", "cache_write", "cache_read")


def _t(iso):
    return datetime.fromisoformat(iso.replace("Z", "+00:00")) if iso else None


def _seconds(start, end):
    a, b = _t(start), _t(end)
    return int((b - a).total_seconds()) if a and b else None


def _tokens(line):
    tok = line.get("tokens") if isinstance(line.get("tokens"), dict) else {}
    return {k: tok.get(k) if isinstance(tok.get(k), int) else 0 for k in TOKEN_TYPES}


def _cost(line):
    c = line.get("cost_usd")
    return float(c) if isinstance(c, (int, float)) and not isinstance(c, bool) else 0.0


def jobs(lines):
    return [ln for ln in lines if ln.get("kind") in ("job", "architect")]


def task_numbers(lines):
    return sorted({ln["issue"] for ln in lines if ln.get("kind") == "job" and isinstance(ln.get("issue"), int)})


def task_totals(lines, issue):
    tokens, cost = dict.fromkeys(TOKEN_TYPES, 0), defaultdict(float)
    for ln in lines:
        if ln.get("kind") == "job" and ln.get("issue") == issue:
            for k, v in _tokens(ln).items():
                tokens[k] += v
            cost[ln.get("role") or "?"] += _cost(ln)
    return tokens, dict(cost)


def collect_task(gh, issue_no, lines):
    issue = gh.get(f"/repos/{{repo}}/issues/{issue_no}")
    blk, _ = parse_block(issue.get("body") or "") if ghmod.is_trusted((issue.get("user") or {}).get("login")) \
        else (None, [])
    timeline = gh.get_all(f"/repos/{{repo}}/issues/{issue_no}/timeline")
    comments = gh.get_all(f"/repos/{{repo}}/issues/{issue_no}/comments")
    trusted = [c for c in comments if ghmod.is_trusted((c.get("user") or {}).get("login"))]
    claims = [c for c in trusted if (c.get("body") or "").startswith("Claimed:")]
    prs = sorted({ln["pr"] for ln in lines if ln.get("issue") == issue_no and isinstance(ln.get("pr"), int)})
    tokens, cost = task_totals(lines, issue_no)
    task = {
        "title": issue.get("title") if blk else None, "state": issue.get("state"),
        "tier": blk.effort if blk else None, "merge": blk.merge if blk else None,
        "ready": [e.get("created_at") for e in timeline if e.get("event") == "labeled"
                  and (e.get("label") or {}).get("name") == "status/ready"],
        "claims": [c.get("created_at") for c in claims],
        "attempts": sum(1 for c in claims if c["body"].startswith("Claimed: builder/claude")),
        "fix_rounds": sum(1 for ln in lines if ln.get("issue") == issue_no and ln.get("role") == "fixer"),
        "tokens": tokens, "cost_by_role": cost, "prs": {},
    }
    for p in prs:
        task["prs"][str(p)] = collect_pr(gh, p)
    return task


def collect_pr(gh, number):
    pr = gh.get(f"/repos/{{repo}}/pulls/{number}")
    commits = gh.get_all(f"/repos/{{repo}}/pulls/{number}/commits")
    comments = gh.get_all(f"/repos/{{repo}}/issues/{number}/comments")
    verdicts, ci = [], defaultdict(list)
    for c in commits:
        sha = c["sha"]
        for s in gh.get_all(f"/repos/{{repo}}/commits/{sha}/statuses"):
            if s.get("context") == "lab/verdict":
                verdicts.append({"sha": sha[:7], "state": s.get("state"), "at": s.get("created_at")})
        for r in gh.get_all("/repos/{repo}/actions/runs", head_sha=sha):
            ci[r.get("name") or "?"].append({"sha": sha[:7], "conclusion": r.get("conclusion"),
                                             "seconds": _seconds(r.get("run_started_at"), r.get("updated_at"))})
    return {
        "opened": pr.get("created_at"), "merged": pr.get("merged_at"), "head": (pr.get("head") or {}).get("sha"),
        "verdicts": sorted(verdicts, key=lambda v: v["at"] or ""),
        "approvals": [c.get("created_at") for c in comments if ghmod.is_trusted((c.get("user") or {}).get("login"))
                      and (c.get("body") or "").startswith("Approved for merge")],
        "branch_updates": sum(1 for c in commits if len(c.get("parents") or []) > 1),
        "ci_runs": {name: {"count": len(rs), "seconds": [r["seconds"] for r in rs], "runs": rs}
                    for name, rs in ci.items()},
    }


def _cell(value):
    return str(value).replace("|", "/").replace("\n", " ")[:60] if value is not None else "–"


def _table(head, rows):
    out = ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)]
    out += ["| " + " | ".join(_cell(v) for v in r) + " |" for r in rows]
    return out + [""]


def summarise(lines, tasks):
    """Pure: ledger lines and the tasks.json dict -> summary.md text."""
    js = jobs(lines)
    out = ["# Workflow run data", ""]
    rows = []
    for n, t in sorted(tasks.items(), key=lambda kv: int(kv[0])):
        merged = next((p["merged"] for p in t["prs"].values() if p.get("merged")), None)
        rows.append([f"#{n}", t.get("title"), t.get("tier"), t.get("merge"), t.get("attempts"), t.get("fix_rounds"),
                     sum(t["tokens"].values()), t["tokens"].get("output", 0),
                     f"{sum(t['cost_by_role'].values()):.2f}", merged or "no"])
    out += ["## Per task", ""] + _table(["task", "title", "tier", "merge", "attempts", "fix rounds", "tokens",
                                         "output tokens", "CLI est. $ (not used)", "merged"], rows)
    by_role, by_model = defaultdict(lambda: [0, 0, 0.0]), defaultdict(lambda: [0, 0.0])
    for ln in js:
        r = by_role[ln.get("role") or "?"]
        r[0] += 1
        r[1] += sum(_tokens(ln).values())
        r[2] += _cost(ln)
        bm = ln.get("by_model") if isinstance(ln.get("by_model"), dict) else {}
        for model, row in bm.items():
            if isinstance(row, dict):
                by_model[model][0] += sum(v for k, v in row.items() if k in TOKEN_TYPES and isinstance(v, int))
                by_model[model][1] += float(row.get("cost_usd") or 0)
    out += ["## Per role", ""] + _table(["role", "jobs", "tokens", "CLI est. $ (not used)"],
                                        [[k, v[0], v[1], f"{v[2]:.2f}"] for k, v in sorted(by_role.items())])
    by_who = defaultdict(int)
    for ln in lines:
        by_who[ln.get("dispatched_by") or "(not recorded)"] += 1
    out += ["## Lines by dispatcher", ""] + _table(["dispatched_by", "lines"], sorted(by_who.items()))
    out += ["## Per model", ""] + _table(["model", "tokens", "CLI est. $ (not used)"],
                                         [[k, v[0], f"{v[1]:.2f}"] for k, v in sorted(by_model.items())])
    totals = dict.fromkeys(TOKEN_TYPES, 0)
    for ln in js:
        for k, v in _tokens(ln).items():
            totals[k] += v
    cost = sum(_cost(ln) for ln in js)
    out += ["## Totals", ""] + _table(["jobs", "tokens", *TOKEN_TYPES, "CLI est. $ (not used)"],
                                      [[len(js), sum(totals.values()), *totals.values(), f"{cost:.2f}"]])
    merged = [t for t in tasks.values() if any(p.get("merged") for p in t["prs"].values())]
    if merged:
        tok = sum(sum(t["tokens"].values()) for t in merged) / len(merged)
        usd = sum(sum(t["cost_by_role"].values()) for t in merged) / len(merged)
        out += [f"Averages per merged PR ({len(merged)}): {tok:,.0f} tokens (CLI cost estimate ${usd:.2f}, not used; "
                "task jobs only; Architect runs are not attributed to a task).", ""]
    peak = max(js, key=lambda ln: ln.get("peak_context") if isinstance(ln.get("peak_context"), int) else 0,
               default=None)
    if peak:
        out += [f"Largest peak context: {peak.get('peak_context')} ({peak.get('role')} #{peak.get('issue')}, "
                f"{peak.get('t')}).", ""]
    limited = [ln for ln in js if isinstance(ln.get("limit"), dict) and ln["limit"].get("hit")]
    out += ["## Jobs that hit a limit", ""] + _table(
        ["time", "role", "issue", "kind", "resets at", "text"],
        [[ln.get("t"), ln.get("role"), ln.get("issue"), ln["limit"].get("kind"), ln["limit"].get("resets_at"),
          ln["limit"].get("text")] for ln in limited])
    arch = [ln for ln in lines if ln.get("kind") == "architect"]
    out += ["## Architect and reviewer runs", ""] + _table(
        ["time", "role", "reason", "turns", "tokens", "CLI est. $ (not used)"],
        [[ln.get("t"), ln.get("role"), ln.get("reason"), ln.get("num_turns"), sum(_tokens(ln).values()),
          f"{_cost(ln):.2f}"] for ln in arch])
    return "\n".join(out)


def _run_items(line):
    seen = line.get("seen")
    keys = seen.keys() if isinstance(seen, dict) else seen if isinstance(seen, list) else []
    return sorted({str(k).split(":")[0] for k in keys if isinstance(k, str) and k})


def _item_sort(n):
    return (0, int(n), n) if n.isdigit() else (1, 0, n)


def _runs(lines, role, lo, hi):
    """Architect-kind lines of `role` with lo <= t < hi (None = unbounded), as (time, line, items)."""
    out = []
    for ln in lines:
        if ln.get("kind") != "architect" or ln.get("role") != role:
            continue
        t = _t(ln.get("t"))
        if t and (lo is None or t >= lo) and (hi is None or t < hi):
            out.append((t, ln, _run_items(ln)))
    return sorted(out, key=lambda r: r[0])


def _per_item_by_model(runs):
    """Rows [model, items, tokens, tokens per item]: each run's model tokens split evenly over its items."""
    shares, items = defaultdict(list), defaultdict(set)
    for _, ln, its in runs:
        bm = ln.get("by_model") if isinstance(ln.get("by_model"), dict) else {}
        for model, row in bm.items():
            if not isinstance(row, dict) or not its:
                continue
            total = ledger.sum_reported(row.get(k) for k in TOKEN_TYPES)
            shares[model].append(total)  # n items x (total / n) each = the run's whole total
            items[model].update(its)
    rows = []
    for model in sorted(shares):
        total = ledger.sum_reported(shares[model])
        n = len(items[model])
        rows.append([model, n, "not reported" if total is None else f"{total:,.0f}",
                     "not reported" if total is None else f"{total / n:,.0f}"])
    return rows


def pilot_report(lines, start, end, baseline_days=7):
    """Pure: ledger lines -> pilot.md text. `start`/`end` are ISO times or datetimes; the window is
    start <= t < end (end None = open). Lead runs are architect-kind lines with role lead."""
    from datetime import timedelta
    s = _t(start) if isinstance(start, str) else start
    e = _t(end) if isinstance(end, str) else end
    base_lo = s - timedelta(days=baseline_days)
    lead = _runs(lines, "lead", s, e)
    arch = _runs(lines, "architect", s, e)
    base = _runs(lines, "architect", base_lo, s)
    after = _runs(lines, "architect", s, None)
    first_lead = {}
    for t, _, its in lead:
        for i in its:
            first_lead[i] = min(t, first_lead.get(i, t))
    handed = sorted((i for i, lt in first_lead.items() if any(at > lt and i in its for at, _, its in after)),
                    key=_item_sort)
    resolved = sorted((i for i in first_lead if i not in handed), key=_item_sort)
    fmt = lambda xs: ", ".join(f"#{i}" for i in xs) or "none"  # noqa: E731
    out = ["# Lead pilot report", "", f"Window: {start} to {end or 'now'}. Architect baseline: "
           f"{baseline_days} days before the start.", "",
           f"## Resolved by the Lead ({len(resolved)})", "", fmt(resolved), "",
           f"## Handed over to the Architect ({len(handed)})", "", fmt(handed), "",
           "## Tokens per item by model", "",
           "Each run's tokens are split evenly over the items it saw.", ""]
    head = ["model", "items", "tokens", "tokens per item"]
    for title, runs in (("Lead, in the window", lead), ("Architect, in the window", arch),
                        (f"Architect, {baseline_days} days before the start", base)):
        out += [f"### {title}", ""] + _table(head, _per_item_by_model(runs))
    out += ["## Lead runs", ""] + _table(
        ["time", "model", "escalation", "items"],
        [[ln.get("t"), ln.get("model") or ", ".join(sorted((ln.get("by_model") or {}))) or None,
          ln.get("escalation"), ", ".join(f"#{i}" for i in its) or None] for _, ln, its in lead])
    return "\n".join(out)


def commit_id():
    if os.environ.get("GITHUB_SHA"):
        return os.environ["GITHUB_SHA"]
    try:
        proc = subprocess.run(["git", "rev-parse", "HEAD"], capture_output=True, text=True, timeout=30)
        return proc.stdout.strip() or "unknown"
    except OSError:
        return "unknown"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True)
    ap.add_argument("--since", help="ISO time; default: the whole ledger")
    ap.add_argument("--pilot", metavar="START[,END]", help="also write OUT/pilot.md for this ISO window")
    args = ap.parse_args(argv)
    pilot_window = None
    if args.pilot:
        start, _, end = args.pilot.partition(",")
        try:
            _t(start.strip()), _t(end.strip())
            if not start.strip():
                raise ValueError("empty START")
        except ValueError:
            sys.exit(f"collect: --pilot needs ISO times as START[,END], got {args.pilot!r}")
        pilot_window = (start.strip(), end.strip() or None)
    if not ghmod.trusted_logins():
        print("warning: OWNER_LOGIN and APP_SLUG are unset, so no ledger line or comment counts as trusted",
              file=sys.stderr)
    gh = ghmod.GitHub()
    lines = ledger.read(gh, args.since)
    tasks = {str(n): collect_task(gh, n, lines) for n in task_numbers(lines)}
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "ledger.jsonl"), "w", encoding="utf-8") as handle:
        handle.writelines(json.dumps(ln, ensure_ascii=False) + "\n" for ln in lines)
    with open(os.path.join(args.out, "tasks.json"), "w", encoding="utf-8") as handle:
        json.dump(tasks, handle, indent=1)
    with open(os.path.join(args.out, "summary.md"), "w", encoding="utf-8") as handle:
        handle.write(summarise(lines, tasks) + "\n")
    if pilot_window:
        with open(os.path.join(args.out, "pilot.md"), "w", encoding="utf-8") as handle:
            handle.write(pilot_report(lines, *pilot_window) + "\n")
    now = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    with open(os.path.join(args.out, "README.md"), "w", encoding="utf-8") as handle:
        handle.write(f"<!-- SPDX-License-Identifier: GPL-3.0-only -->\n# Workflow run data\n\n"
                     f"Collected by `tools/lab/collect.py` at {now} from commit `{commit_id()}` of "
                     f"`{gh.repo}`, ledger since {args.since or 'the start'}.\n\n"
                     "Files: `ledger.jsonl` (every trusted ledger line), `tasks.json` (per task: claims, PRs, "
                     "verdict changes, CI runs, totals), `summary.md` (tables).\n\n"
                     "Hosted-runner timings (CI durations) are diagnostics, not measurements. Cost figures are "
                     "API-price estimates from the CLI, not a bill.\n")
    print(f"collect: {len(lines)} ledger lines, {len(tasks)} tasks → {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
