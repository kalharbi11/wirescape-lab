# SPDX-License-Identifier: GPL-3.0-only
"""The broad pack of the Architect's scheduled full review (WH3 #1384, proposal 0037 §6, A243).

architect_pack.py writes `review.md` from `build()` when Tick started the Architect in mode `full-review`. It
covers the whole workflow, not the waiting items: merges per day by class and the time from PR open to merge,
the queue and why each task cannot start, runs per role in the last 24 h with their outcomes, LOOP items, CI red
signatures, the health history, what waits for the owner and for how long, the last 10 rulings with their
overturn conditions, and the TASKS "Not filed yet" list.

Stdlib only. Each section comes from data the pack already holds or from one read; a read that failed is
written as unknown, never as an empty list, and `build` never raises. This module does not import tick.py.
"""
from __future__ import annotations

import os
import re
import statistics
import sys
from datetime import datetime, timedelta
from zoneinfo import ZoneInfo

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import health  # noqa: E402
from prepare import first_closes  # noqa: E402

ET = ZoneInfo("America/New_York")
DAYS = 7  # merges per ET day: today and the six days before
REPORT_REFS = ("lead/run-", "architect/run-")  # a run report's docs PR (as architect_pack.REPORT_REFS)
CLASSES = ("lead", "architect", "run report", "other", "unknown")
RUN_HOURS = 24
BURST = timedelta(hours=2)
BURST_RUNS = 4  # a role that ran this often in BURST is a LOOP item (0037 §5)
RULINGS_SHOWN = 10
HEALTH_COMMENTS = 10  # the newest trusted comments on the health issue
HEALTH_DAYS = 3
MAX_TASK_READS = 40  # closed task issues read for their merge class
MAX_WAIT_READS = 20  # needs/owner items whose label time is read
NOT_HOSTED = ("local", "windows", "pi")  # runners a hosted builder job does not take
QUESTIONS = (
    "Is the project advancing toward the owner's priorities, or only producing activity?",
    "Are the right tasks available in parallel? Which blockers, grants, dependencies or orderings should change?",
    "Are Tick, CI and the deployment paths doing what they should, and what shows the expected actions happened?",
    "Has any role been dispatched repeatedly without progress, and is a common cause being missed?",
    "Are earlier decisions and recoveries working? What should change, be delegated, escalated or dropped?",
    "What is the most valuable thing to settle now, and what can a normal run safely take?",
    "Is an owner decision really needed, and can independent work continue meanwhile?",
)


# ---------- small helpers ----------

def _labels(raw) -> list[str]:
    return [lb.get("name") if isinstance(lb, dict) else lb for lb in raw.get("labels") or []]


def _title(text) -> str:
    """One line, no mentions or HTML (as tick.safe_title)."""
    text = " ".join(str(text or "").split())[:80]
    return text.replace("@", "(at)").replace("<", "&lt;").replace(">", "&gt;")


def _login(obj) -> str | None:
    return (obj.get("user") or {}).get("login") if isinstance(obj, dict) else None


def _refs(nums) -> str:
    return ", ".join(f"#{n}" for n in nums)


def duration(minutes: float | None) -> str:
    if minutes is None or minutes < 0:
        return "unknown"
    m = int(round(minutes))
    if m < 60:
        return f"{m} min"
    if m < 48 * 60:
        return f"{m // 60} h {m % 60} min"
    return f"{m // 1440} d {m % 1440 // 60} h"


def et_day(dt: datetime) -> str:
    return dt.astimezone(ET).strftime("%Y-%m-%d")


def et_time(value) -> str:
    when = health.ts(value)
    return when.astimezone(ET).strftime("%Y-%m-%d %H:%M ET") if when else "unknown time"


def _why(e: Exception) -> str:
    if isinstance(e, ghmod.GitHubError) and getattr(e, "status", None):
        return f"HTTP {e.status}"
    return f"{type(e).__name__}: {str(e)[:80]}"


# ---------- merges ----------

def merge_class(pr: dict, classes: dict) -> str:
    ref = ((pr.get("head") or {}).get("ref") or "")
    if ref.startswith(REPORT_REFS):
        return "run report"
    if ref.startswith("task/"):
        n = first_closes(pr.get("body") or "")
        return classes.get(n) or "unknown" if n else "unknown"
    return "other"


def merge_stats(prs: list, classes: dict, now: datetime) -> dict:
    """Pure. `prs`: closed PRs as GitHub lists them; `classes`: task issue -> its block's `merge:` class.
    Returns {"days": {ET date: {class: merges}} for the last DAYS ET days (every day present), "minutes": {class:
    [open-to-merge minutes]}} for the PRs merged in those days."""
    first = (now.astimezone(ET) - timedelta(days=DAYS - 1)).strftime("%Y-%m-%d")
    days = {(now.astimezone(ET) - timedelta(days=k)).strftime("%Y-%m-%d"): {} for k in range(DAYS)}
    mins: dict[str, list[float]] = {}
    for pr in prs or []:
        merged = health.ts(pr.get("merged_at")) if isinstance(pr, dict) else None
        if not merged or merged > now or et_day(merged) < first:
            continue
        cls = merge_class(pr, classes)
        day = days.setdefault(et_day(merged), {})
        day[cls] = day.get(cls, 0) + 1
        opened = health.ts(pr.get("created_at"))
        if opened:
            mins.setdefault(cls, []).append((merged - opened).total_seconds() / 60)
    return {"days": dict(sorted(days.items())), "minutes": mins}


def render_merges(stats: dict) -> list[str]:
    """The per-day table, then the open-to-merge times (under their own heading)."""
    cols = list(CLASSES)
    out = ["| ET day | " + " | ".join(cols) + " | all |", "|---|" + "---|" * (len(cols) + 1)]
    for day, got in sorted(stats["days"].items()):
        out.append(f"| {day} | " + " | ".join(str(got.get(c, 0)) for c in cols) + f" | {sum(got.values())} |")
    out += ["", "## Time from PR open to merge", ""]
    for cls in cols:
        got = stats["minutes"].get(cls)
        if got:
            out.append(f"- {cls}: {len(got)} merges, median {duration(statistics.median(got))}, "
                       f"longest {duration(max(got))}")
    if not stats["minutes"]:
        out.append(f"- no merges in the last {DAYS} days")
    return out


def read_merged(gh) -> list | None:
    """The 100 most recently updated closed PRs into main; None when the read fails."""
    try:
        prs = gh.get("/repos/{repo}/pulls", state="closed", base="main", sort="updated", direction="desc",
                     per_page=100)
    except (ghmod.GitHubError, OSError, ValueError):
        return None
    return prs if isinstance(prs, list) else None


def read_classes(gh, prs: list, issues: list, now: datetime) -> dict:
    """task issue -> merge class, for the task PRs merged in the window: from the open issues the pack read, else
    one read of the closed issue. A trusted author's valid block only; anything else stays unknown."""
    known = {r.get("number"): r for r in issues or [] if isinstance(r, dict)}
    first = (now.astimezone(ET) - timedelta(days=DAYS - 1)).strftime("%Y-%m-%d")
    out, reads = {}, 0
    for pr in prs:
        merged = health.ts(pr.get("merged_at")) if isinstance(pr, dict) else None
        if not merged or et_day(merged) < first or not ((pr.get("head") or {}).get("ref") or "").startswith("task/"):
            continue
        n = first_closes(pr.get("body") or "")
        if not n or n in out:
            continue
        raw = known.get(n)
        if raw is None and reads < MAX_TASK_READS:
            reads += 1
            try:
                raw = gh.get(f"/repos/{{repo}}/issues/{n}")
            except (ghmod.GitHubError, OSError, ValueError):
                raw = None
        if isinstance(raw, dict) and ghmod.is_trusted(_login(raw)):
            blk, _ = block.parse_block(raw.get("body") or "")
            if blk:
                out[n] = blk.merge
    return out


# ---------- queue ----------

def queue_rows(issues: list) -> list[dict]:
    """Pure. Every open task issue by a trusted author ({"number", "title", "status", "why"}), with the one reason
    it is not running now. `issues` is the open /issues list (PRs included: an in-review task names its PR)."""
    open_nums = {r.get("number") for r in issues or [] if isinstance(r, dict)}
    prs = {}
    for r in issues or []:
        if isinstance(r, dict) and "pull_request" in r:
            n = first_closes(r.get("body") or "")
            if n and n not in prs:
                prs[n] = r.get("number")
    tasks = []
    for r in sorted((r for r in issues or [] if isinstance(r, dict) and "pull_request" not in r),
                    key=lambda r: r.get("number") or 0):
        labels = _labels(r)
        status = next((lb for lb in labels if isinstance(lb, str) and lb.startswith("status/")), None)
        if not status or not ghmod.is_trusted(_login(r)):
            continue
        blk, _ = block.parse_block(r.get("body") or "")
        tasks.append((r, labels, status, blk))
    running = [(r["number"], blk.paths) for r, _, status, blk in tasks
               if blk and status in ("status/in-progress", "status/review")]
    out = []
    for r, labels, status, blk in tasks:
        n = r["number"]
        if not blk:
            why = "invalid task block"
        elif "needs/owner" in labels:
            why = "waits for the owner (`needs/owner`)"
        elif "needs/architect" in labels:
            why = "waits for the Architect (`needs/architect`)"
        elif "needs/lead" in labels:
            why = "waits for the Lead (`needs/lead`)"
        elif status == "status/in-progress":
            why = "in progress"
        elif status == "status/review":
            why = f"in review: PR #{prs[n]}" if n in prs else "in review: no open PR closes it"
        elif status == "status/queued":
            deps = [d for d in blk.depends if d in open_nums]
            why = (f"waits for {_refs(deps)}" if deps
                   else "`release: owner`: the owner releases it" if blk.release == "owner"
                   else "`release: architect`: the Architect releases it" if blk.release == "architect"
                   else "queued: Tick releases it on its next pass")
        elif status == "status/ready":
            overlap = [m for m, paths in running if m != n and block.paths_overlap(blk.paths, paths)]
            why = (f"`runner: {blk.runner}`: not a hosted builder task" if blk.runner in NOT_HOSTED
                   else f"its paths overlap {_refs(overlap)} (SR16)" if overlap
                   else "ready: waits for a free builder slot")
        else:
            why = status
        out.append({"number": n, "title": _title(r.get("title")), "status": status, "why": why})
    return out


def render_queue(rows: list[dict]) -> list[str]:
    return [f"- #{r['number']} {r['title']} ({r['status']}): {r['why']}" for r in rows] or ["- no open task issues"]


# ---------- runs, loops, reds ----------

def _when(ln: dict) -> datetime | None:
    return health.ts(ln.get("t")) or health.ts(ln.get("_created_at"))


def role_counts(lines: list, now: datetime) -> dict:
    """Pure. {role: {outcome: runs}} for the job and Lead/Architect lines of the last 24 h."""
    out: dict[str, dict[str, int]] = {}
    for ln in lines or []:
        if not isinstance(ln, dict) or ln.get("kind") not in ("job", "architect"):
            continue
        when = _when(ln)
        if not when or not now - timedelta(hours=RUN_HOURS) <= when <= now:
            continue
        role = str(ln.get("role") or "unknown")
        outcome = str(ln.get("outcome") or "unknown")
        got = out.setdefault(role, {})
        got[outcome] = got.get(outcome, 0) + 1
    return out


def render_runs(counts: dict) -> list[str]:
    out = []
    for role in sorted(counts):
        got = counts[role]
        out.append(f"- {role}: {sum(got.values())} ("
                   + ", ".join(f"{k} {v}" for k, v in sorted(got.items())) + ")")
    return out or ["- none in the ledger"]


def render_loops(h, lines: list, now: datetime) -> list[str]:
    """The health LOOP incidents, then each Lead or Architect that ran BURST_RUNS times in the last 2 h."""
    out = []
    for i in health.incidents(h):
        if i.get("sign") == "loop":
            items = [n for n in i.get("items") or [] if isinstance(n, int)]
            out.append(f"- {_refs(items) or 'no item'}: {health._plain(i.get('detail'))} ({i.get('severity')})")
    runs: dict[str, int] = {}
    for ln in lines or []:
        if isinstance(ln, dict) and ln.get("kind") == "architect":
            when = _when(ln)
            if when and now - BURST <= when <= now:
                role = str(ln.get("role") or "unknown")
                runs[role] = runs.get(role, 0) + 1
    out += [f"- {role} ran {k} times in the last 2 h" for role, k in sorted(runs.items()) if k >= BURST_RUNS]
    return out or ["- none seen"]


def render_reds(h) -> list[str]:
    """The red runs health.py has read, grouped by their first error line, most frequent first; then the
    shared-red incidents and the items they block."""
    cache = (h.get("red_cache") if isinstance(h, dict) else None) or {}
    groups: dict[tuple, int] = {}
    for v in cache.values() if isinstance(cache, dict) else []:
        if isinstance(v, dict):
            key = (health._plain(v.get("job")) or "unknown job", health._plain(v.get("line")) or "no error line found")
            groups[key] = groups.get(key, 0) + 1
    out = [f"- {k} run{'s' if k != 1 else ''}: {job}: {line}"
           for (job, line), k in sorted(groups.items(), key=lambda kv: (-kv[1], kv[0]))]
    for i in health.incidents(h):
        if i.get("sign") == "shared-red":
            items = [n for n in i.get("items") or [] if isinstance(n, int)]
            out.append(f"- shared red on {_refs(items)}: {health._plain(i.get('detail'))}")
    return out or ["- none read"]


# ---------- health history, owner waits ----------

def read_health_comments(gh, number: int, now: datetime) -> list | None:
    try:
        got = gh.get_all(f"/repos/{{repo}}/issues/{number}/comments",
                         since=health.iso(now - timedelta(days=HEALTH_DAYS)), truncate=True)
    except (ghmod.GitHubError, OSError, ValueError):
        return None
    return got if isinstance(got, list) else None


def render_health(h, comments, number: int) -> list[str]:
    out = health.pack_lines(h)
    out += ["", f"Trusted comments on #{number} in the last {HEALTH_DAYS} days, newest last (first line each):", ""]
    if comments is None:
        return out + [f"- unknown (the comments of #{number} could not be read)"]
    trusted = sorted((c for c in comments if isinstance(c, dict) and ghmod.is_trusted(_login(c))),
                     key=lambda c: c.get("created_at") or "")[-HEALTH_COMMENTS:]
    for c in trusted:
        first = next((x for x in (c.get("body") or "").splitlines() if x.strip()), "")
        out.append(f"- {et_time(c.get('created_at'))}: {health._plain(first)[:200]}")
    return out if trusted else out + ["- none"]


def read_owner_since(gh, issues: list) -> dict:
    """needs/owner item -> when the label was last added (ISO), or None when the timeline could not be read."""
    out = {}
    for r in [r for r in issues or [] if isinstance(r, dict) and "needs/owner" in _labels(r)][:MAX_WAIT_READS]:
        n = r.get("number")
        try:
            events = gh.get_all(f"/repos/{{repo}}/issues/{n}/timeline", truncate=True)
        except (ghmod.GitHubError, OSError, ValueError):
            out[n] = None
            continue
        added = [e.get("created_at") for e in events or [] if isinstance(e, dict) and e.get("event") == "labeled"
                 and (e.get("label") or {}).get("name") == "needs/owner"]
        out[n] = max(added) if added else None
    return out


def render_owner_waits(issues: list, since: dict, now: datetime) -> list[str]:
    """Pure. Each open item with `needs/owner`, longest wait first; an unread label time is `age unknown`."""
    rows = []
    for r in issues or []:
        if not isinstance(r, dict) or "needs/owner" not in _labels(r):
            continue
        n, kind = r.get("number"), " (PR)" if "pull_request" in r else ""
        mins = health.minutes(now, (since or {}).get(n))
        age = duration(mins) if mins is not None and mins >= 0 else "age unknown"
        rows.append((-(mins if mins is not None else -1), n, f"- #{n} {_title(r.get('title'))}{kind}: {age}"))
    return [line for _, _, line in sorted(rows)] or ["- none"]


# ---------- rulings, not filed yet ----------

_RULING = re.compile(r"^\|\s*A(\d+)\s*\|")
_OVERTURN = re.compile(r"(Overturned\b.*?\.)(?=\s|$)")


def rulings(text: str | None) -> list[dict] | None:
    """Pure. The last RULINGS_SHOWN rows of the RULINGS.md index by A-number: {"a", "date", "subject",
    "overturn": its "Overturned …" sentence or None}."""
    if text is None:
        return None
    rows = []
    for line in text.splitlines():
        m = _RULING.match(line.strip())
        if not m:
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        subject = cells[2] if len(cells) > 2 else ""
        over = _OVERTURN.search(subject.replace("**", ""))
        rows.append({"n": int(m.group(1)), "a": f"A{m.group(1)}", "date": cells[1] if len(cells) > 1 else "",
                     "subject": subject, "overturn": over.group(1)[:400] if over else None})
    rows.sort(key=lambda r: r["n"])
    return [{k: v for k, v in r.items() if k != "n"} for r in rows[-RULINGS_SHOWN:]]


def render_rulings(got) -> list[str]:
    if got is None:
        return ["- unknown (RULINGS.md not read)"]
    out = []
    for r in got:
        subject = " ".join(r["subject"].split())
        subject = subject if len(subject) <= 240 else subject[:239] + "…"
        out += [f"- {r['a']} ({r['date']}): {subject}",
                f"  - overturn: {r['overturn']}" if r["overturn"] else "  - no overturn condition written"]
    return out or ["- none"]


def not_filed(text: str | None) -> list[str] | None:
    """Pure. The rows of the "## Not filed yet" section of TASKS.md as `- item: why`; None without the section."""
    lines, start = (text or "").splitlines(), None
    for i, line in enumerate(lines):
        if line.startswith("## Not filed yet"):
            start = i + 1
            break
    if start is None:
        return None
    out, header = [], True
    for line in lines[start:]:
        if line.startswith("## "):
            break
        s = line.strip()
        if s.startswith("|"):
            cells = [c.strip() for c in s.strip("|").split("|")]
            if header or set("".join(cells)) <= set("-: "):
                header = False
                continue
            why = " ".join(" | ".join(cells[1:]).split())
            out.append(f"- {cells[0]}: {why if len(why) <= 300 else why[:299] + '…'}")
        elif s.startswith("- "):
            out.append(s)
    return out


def render_not_filed(got) -> list[str]:
    if got is None:
        return ["- unknown (no \"Not filed yet\" section read)"]
    return got or ["- none"]


def _read(work: str, rel: str) -> str | None:
    try:
        with open(os.path.join(work, rel), encoding="utf-8") as f:
            return f.read()
    except (OSError, UnicodeDecodeError):
        return None


# ---------- the pack ----------

def build(gh, cfg: dict, state: dict, issues: list, lines: list | None, now: datetime, work: str) -> str:
    """review.md: one section per subject. A section whose read or build failed says unknown; never raises."""
    h = (state or {}).get("health") if isinstance(state, dict) else None
    number = (cfg.get("health") or {}).get("issue", 1381) if isinstance(cfg, dict) else 1381
    out = ["# Full review pack", "",
           f"Built {et_time(health.iso(now))}. Read it with the questions in README.md; a section that says "
           "unknown could not be read this run.", ""]

    def section(title, make):
        out.extend([f"## {title}", ""])
        try:
            out.extend(make())
        except Exception as e:  # noqa: BLE001 - one section's failure is written, never raised
            out.append(f"- unknown ({_why(e)})")
        out.append("")

    def merges():
        prs = read_merged(gh)
        if prs is None:
            return ["- unknown (the merged pull requests could not be read)", "", "## Time from PR open to merge", "",
                    "- unknown (the merged pull requests could not be read)"]
        return render_merges(merge_stats(prs, read_classes(gh, prs, issues, now), now))

    section("Merges per day by class", merges)
    section("Queue", lambda: ["Each open task and the one reason it is not running now.", "",
                              *render_queue(queue_rows(issues))])
    section(f"Runs per role in the last {RUN_HOURS} h",
            lambda: ["- unknown (the ledger was not read)"] if lines is None else render_runs(role_counts(lines, now)))
    section("LOOP items", lambda: render_loops(h, lines or [], now))
    section("CI red signatures", lambda: render_reds(h))
    section("Health history", lambda: render_health(h, read_health_comments(gh, number, now), number))
    section("Waiting for the owner", lambda: render_owner_waits(issues, read_owner_since(gh, issues), now))
    section(f"The last {RULINGS_SHOWN} rulings",
            lambda: render_rulings(rulings(_read(work, os.path.join("docs", "workflow", "RULINGS.md")))))
    section("TASKS \"Not filed yet\"",
            lambda: render_not_filed(not_filed(_read(work, os.path.join("docs", "workflow", "TASKS.md")))))
    return "\n".join(out).rstrip("\n") + "\n"
