# SPDX-License-Identifier: GPL-3.0-only
"""Window report for `monitor: workflow` (MONITOR.md, A281): what the workflow did in the last N hours,
counted from the ledger (#856), the board state (#855) and the PRs, set against 0040 §4's targets.

Read-only: it prints markdown and changes nothing. The model that runs it only reads and lists the numbers.

    python tools/lab/window_report.py --hours 3            # needs the `gh` CLI, logged in
    python tools/lab/window_report.py --ledger lines.jsonl --hours 3 --end 2026-12-05T22:00:00Z  # offline
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from collections import Counter, defaultdict
from datetime import datetime, timedelta, timezone

REPO = "kalharbi11/wirescape-lab"
BOARD, LEDGER = 855, 856
_LINE = re.compile(r"```json\s*\n(.*?)\n\s*```", re.S)
_STATUS = re.compile(r"\*\*Status:\*\*\s*([a-z]+)", re.I)
_STATE = re.compile(r"<!-- lab-state\s*(.*?)\s*-->", re.S)

# 0040 §4: the 2026-12-05 window (9.6 h) and the expected range under steps 1-5, per role.
BASE_HOURS = 9.6
TARGETS = {  # role: (window count, expected low, expected high)
    "lead": (28, 10, 16), "architect": (12, 6, 8), "builder": (19, 19, 19), "fixer": (23, 7, 10),
    "review": (9, 5, 9), "workflow": (10, 5, 5), "all": (102, 52, 67)}
BASE_COST, TARGET_COST = 38.62, (19.0, 24.0)


def ts(s):
    try:
        return datetime.fromisoformat(str(s).replace("Z", "+00:00"))
    except (TypeError, ValueError):
        return None


def et(d: datetime) -> str:
    try:
        from zoneinfo import ZoneInfo
        return d.astimezone(ZoneInfo("America/New_York")).strftime("%a %H:%M ET")
    except Exception:  # no tz database: UTC only
        return d.strftime("%a %H:%MZ")


def role_of(line: dict) -> str | None:
    """The job's role: builder, fixer, lead, architect, review, reviewer, workflow; None for tick lines."""
    if line.get("kind") in ("job", "architect"):
        return line.get("role")
    return None


def cost(line: dict) -> float:
    c = line.get("cost_usd")
    return float(c) if isinstance(c, (int, float)) and not isinstance(c, bool) else 0.0


def short_model(m) -> str:
    m = str(m or "?")
    for k in ("haiku", "sonnet", "opus", "fable"):
        if k in m:
            return k
    return m


def summarize(lines: list[dict], start: datetime, end: datetime, prs: dict | None = None,
              board: dict | None = None) -> str:
    """Pure. `lines`: ledger lines; `prs`: {number: {"status": handoff word, "title": str}}; `board`: lab-state."""
    prs, board = prs or {}, board or {}
    hours = max((end - start).total_seconds() / 3600, 1e-9)
    win = [ln for ln in lines if (t := ts(ln.get("t"))) and start <= t < end]
    jobs = [ln for ln in win if role_of(ln)]
    ticks = [ln for ln in win if ln.get("kind") == "tick"]
    ops = [o for ln in ticks for o in ln.get("ops") or [] if isinstance(o, dict)]
    out = [f"### Window {start:%Y-%m-%d %H:%MZ} to {end:%H:%MZ} ({et(start)} to {et(end)}), {hours:.1f} h",
           ""]

    # 1. Jobs by role
    by = defaultdict(list)
    for ln in jobs:
        by[ln["role"]].append(ln)
    out += ["**1. Jobs**", "", "| Role | Runs | Per hour | Models | Cost $ | Outcomes |", "|---|---|---|---|---|---|"]
    for role in sorted(by):
        rs = by[role]
        models = Counter(short_model(r.get("model")) for r in rs)
        outs = Counter(str(r.get("outcome") or "?")[:24] for r in rs)
        out.append(f"| {role} | {len(rs)} | {len(rs) / hours:.2f} | "
                   f"{', '.join(f'{k} {v}' for k, v in models.most_common())} | {sum(map(cost, rs)):.2f} | "
                   f"{', '.join(f'{k} {v}' for k, v in outs.most_common())} |")
    total_cost = sum(map(cost, jobs))
    out += [f"| **all** | {len(jobs)} | {len(jobs) / hours:.2f} | | {total_cost:.2f} | |", ""]

    # 2. Against 0040 §4 (rates per hour; the 9.6 h window as the base)
    out += ["**2. Against 0040 §4** (per hour; base = the 2026-12-05 window)", "",
            "| Role | Base | Target | Now | Reading |", "|---|---|---|---|---|"]
    for role, (base, lo, hi) in TARGETS.items():
        n = len(jobs) if role == "all" else len(by.get(role, []))
        now = n / hours
        b, tl, th = base / BASE_HOURS, lo / BASE_HOURS, hi / BASE_HOURS
        reading = "within" if tl - 1e-9 <= now <= th + 1e-9 else ("below" if now < tl else "above")
        out.append(f"| {role} | {b:.2f} | {tl:.2f}–{th:.2f} | {now:.2f} | {reading} |")
    out.append(f"| cost $ | {BASE_COST / BASE_HOURS:.2f} | {TARGET_COST[0] / BASE_HOURS:.2f}–"
               f"{TARGET_COST[1] / BASE_HOURS:.2f} | {total_cost / hours:.2f} | "
               f"{'within' if TARGET_COST[0] / BASE_HOURS <= total_cost / hours <= TARGET_COST[1] / BASE_HOURS else ('below' if total_cost / hours < TARGET_COST[0] / BASE_HOURS else 'above')} |")
    out += ["", "A window under 3 h, or a quiet queue, makes these rates noisy: say so rather than judge.", ""]

    # 3. Lead (A275): model and why it was started
    lead_runs = by.get("lead", [])
    lead_disp = [o for o in ops if o.get("op") == "dispatch" and o.get("role") == "lead"]
    opus = [r for r in lead_runs if short_model(r.get("model")) == "opus"]
    quiet = [r for r in lead_runs if set((r.get("actions") or {}).keys()) <= {"comment"}]
    reasons = Counter(f"{o.get('model', '?')}/{o.get('model_reason') or '-'}/{o.get('wake') or o.get('reason') or '?'}"
                      for o in lead_disp)
    out += ["**3. Lead (A275)**", "",
            f"- Runs {len(lead_runs)}; on Opus {len(opus)} (${sum(map(cost, opus)):.2f}); only commented or did "
            f"nothing {len(quiet)} (${sum(map(cost, quiet)):.2f}).",
            f"- Dispatches by model/reason/wake: {', '.join(f'{k} ×{v}' for k, v in reasons.most_common()) or 'none'}."]
    if opus:
        out.append("- Opus runs: " + ", ".join(f"{r.get('run')} at {str(r.get('t'))[11:16]}Z" for r in opus))
    out.append("")

    # 4. Builders (A276): handoff status
    builds = by.get("builder", [])
    st = Counter()
    rows = []
    for r in builds:
        n = r.get("pr")
        word = (prs.get(n) or {}).get("status") if isinstance(n, int) else None
        st[word or ("no PR" if not n else "unknown")] += 1
        rows.append(f"#{r.get('issue')}→{('#' + str(n)) if n else '-'} {word or r.get('outcome')}")
    out += ["**4. Builders (A276: native builders should hand off `done`)**", "",
            f"- Runs {len(builds)}; handoff status: {', '.join(f'{k} {v}' for k, v in st.most_common()) or 'none'}.",
            f"- {'; '.join(rows) or 'none'}", ""]

    # 5. Fixers (A278, A279)
    fixes = by.get("fixer", [])
    fdisp = Counter(o.get("reason") or "?" for o in ops if o.get("op") == "dispatch" and o.get("mode") == "fix")
    outs = Counter(str(r.get("outcome")) for r in fixes)
    out += ["**5. Fixers (A278, A279)**", "",
            f"- Runs {len(fixes)}: pushed {outs.get('fix_pushed', 0)}, pushed nothing {outs.get('no_commit', 0)}, "
            f"other {len(fixes) - outs.get('fix_pushed', 0) - outs.get('no_commit', 0)}.",
            f"- Fixer dispatches by reason: {', '.join(f'{k} {v}' for k, v in fdisp.most_common()) or 'none'}.", ""]

    # 6. Tick: branch updates, merges, holds
    upd = Counter(o.get("pr") for o in ops if o.get("op") == "update_branch")
    merges = [o.get("pr") for o in ops if o.get("op") == "merge"]
    nl = Counter(o.get("number") for o in ops if o.get("op") == "add_labels" and "needs/lead" in (o.get("labels") or []))
    disp = Counter(o.get("role") or o.get("mode") or "?" for o in ops if o.get("op") == "dispatch")
    out += ["**6. Tick (A279, A280, 0040 §1.6)**", "",
            f"- Ticks {len(ticks)}; dispatches {sum(disp.values())} ({', '.join(f'{k} {v}' for k, v in disp.most_common()) or 'none'}).",
            f"- Branch updates {sum(upd.values())} on {len(upd)} PRs"
            + (f" ({', '.join(f'#{k}×{v}' for k, v in upd.most_common(8))})" if upd else "") + ".",
            f"- Merges {len(merges)}: {', '.join(f'#{m}' for m in merges) or 'none'}.",
            f"- `needs/lead` added {sum(nl.values())}: {', '.join(f'#{k}' for k in nl) or 'none'}.",
            f"- Review jobs {len(by.get('review', []))} (A280 should keep merge-of-main heads from needing one).", ""]

    # 7. Board now
    lead = board.get("lead") or {}
    d = lead.get("last_dispatch") or {}
    carried = sum(1 for v in (board.get("content_head") or {}).values()
                  if isinstance(v, dict) and v.get("head") != v.get("seen"))
    health = (board.get("health") or {}).get("label") or (board.get("health") or {}).get("state") or "?"
    out += ["**7. Board now**", "",
            f"- Health: {health}. Lead last start: {d.get('wake', '?')}, {d.get('model', '?')}"
            f"{(' (' + str(d.get('model_reason')) + ')') if d.get('model_reason') else ''}.",
            f"- PRs on a carried merge-of-main head (A279): {carried}.", ""]
    return "\n".join(out)


def gh_json(path: str):
    got = subprocess.run(["gh", "api", path], capture_output=True, text=True, check=True)
    return json.loads(got.stdout)


def fetch(start: datetime) -> tuple[list[dict], dict, dict]:
    """Ledger lines since `start`, the board state and the handoff status of each PR a builder opened."""
    since = start.strftime("%Y-%m-%dT%H:%M:%SZ")
    lines, page = [], 1
    while True:
        got = gh_json(f"repos/{REPO}/issues/{LEDGER}/comments?since={since}&per_page=100&page={page}")
        for c in got:
            m = _LINE.search(c.get("body") or "")
            if m:
                try:
                    ln = json.loads(m.group(1))
                except ValueError:
                    continue
                if isinstance(ln, dict):
                    lines.append(ln)
        if len(got) < 100:
            break
        page += 1
    body = gh_json(f"repos/{REPO}/issues/{BOARD}").get("body") or ""
    m = _STATE.search(body)
    try:
        board = json.loads(m.group(1)) if m else {}
    except ValueError:
        board = {}
    prs = {}
    for ln in lines:
        n = ln.get("pr")
        if ln.get("role") == "builder" and isinstance(n, int) and n not in prs:
            try:
                p = gh_json(f"repos/{REPO}/pulls/{n}")
                s = _STATUS.search(p.get("body") or "")
                prs[n] = {"status": s.group(1).lower() if s else None, "title": p.get("title")}
            except (subprocess.CalledProcessError, ValueError):
                prs[n] = {"status": None}
    return lines, board, prs


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--hours", type=float, default=3.0)
    ap.add_argument("--end", help="UTC ISO end of the window (default: now)")
    ap.add_argument("--ledger", help="offline: a file of ledger JSON lines (no board, no PRs)")
    args = ap.parse_args(argv)
    end = ts(args.end) if args.end else datetime.now(timezone.utc).replace(microsecond=0)
    if end is None:
        ap.error("--end is not an ISO time")
    start = end - timedelta(hours=args.hours)
    if args.ledger:
        with open(args.ledger, encoding="utf-8") as f:
            lines = [json.loads(x) for x in f if x.strip()]
        board, prs = {}, {}
    else:
        lines, board, prs = fetch(start)
    print(summarize(lines, start, end, prs, board))
    return 0


if __name__ == "__main__":
    sys.exit(main())
