# SPDX-License-Identifier: GPL-3.0-only
"""Stuck-item list (W3c, #1336). Level-triggered: computed from live state on every run.

Lists open task PRs (`task/*`) and `status/ready` tasks where no build/architect job is queued or in
progress for the item, no CI run is in progress on the PR head, and nothing changed (head push, label,
comment, check completion) for `stuck.minutes`. Writes one comment on the board issue, edited in place.
With `--mode run` and `stuck.label` it also adds `needs/lead` once per item and head.

It dispatches nothing, merges nothing, and any failure is printed and the exit status stays 0, so it can
never fail the Tick job. `--mode dry-run` prints only; `--mode doctor` does nothing.
"""
from __future__ import annotations

import argparse
import os
import re
import sys
from datetime import datetime, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import block  # noqa: E402
import gh as ghmod  # noqa: E402
import snapshot  # noqa: E402
import state as statemod  # noqa: E402

MARKER = "<!-- lab-stuck -->"
LABEL = "needs/lead"
TICK_WORKFLOW = "agent-tick.yml"
DEFAULTS = {"minutes": 45, "label": True}
OWNER_WAIT = "waits for the owner"
_NUM = re.compile(r"#(\d+)|\bpr (\d+)", re.I)
_PR_LINE = re.compile(r"^- #(\d+)\b.*?; next: (.+)$")
_READY_LINE = re.compile(r"^- #(\d+) .*?\(\w+\): (.+)$")


def settings(cfg: dict) -> dict:
    return {**DEFAULTS, **(cfg.get("stuck") or {})}


def board_reasons(body: str) -> tuple[dict, dict]:
    """(PR number -> `next:` text, ready task number -> note) read from the board's human part."""
    prs, ready, section = {}, {}, ""
    for line in statemod.human_part(body).splitlines():
        if line.startswith("### "):
            section = line[4:].strip()
        elif section == "Pull requests" and (m := _PR_LINE.match(line)):
            prs[int(m.group(1))] = m.group(2).strip()
        elif section.startswith("Ready") and (m := _READY_LINE.match(line)):
            ready[int(m.group(1))] = m.group(2).strip()
    return prs, ready


def fetch(gh, cfg: dict) -> dict:
    """Read live state. Read-only."""
    raw: dict = {"board": gh.get(f"/repos/{{repo}}/issues/{cfg['board_issue']}"), "runs": [], "prs": [], "tasks": []}
    for wf in snapshot.WORKFLOWS:
        for r in gh.get(f"/repos/{{repo}}/actions/workflows/{wf}/runs", per_page=100).get("workflow_runs", []):
            if r.get("status") in snapshot.IN_FLIGHT:
                raw["runs"].append(r.get("display_title") or "")
    ticks = gh.get(f"/repos/{{repo}}/actions/workflows/{TICK_WORKFLOW}/runs", per_page=1).get("workflow_runs", [])
    raw["tick_at"] = ticks[0].get("created_at") if ticks else None
    for it in gh.get_all("/repos/{repo}/pulls", state="open"):
        ref, sha = it["head"]["ref"], it["head"]["sha"]
        if not ref.startswith("task/") or (it["head"].get("repo") or {}).get("full_name", gh.repo) != gh.repo:
            continue
        since, comments = snapshot._timeline(gh, it["number"])
        status = gh.get(f"/repos/{{repo}}/commits/{sha}/status")
        verdict = next((s for s in status.get("statuses", []) if s.get("context") == "lab/verdict"), None)
        checks = gh.get_all(f"/repos/{{repo}}/commits/{sha}/check-runs")
        times = [gh.get(f"/repos/{{repo}}/git/commits/{sha}")["committer"]["date"]]
        times += list(since.values()) + [c["created_at"] for c in comments]
        times += [c.get("completed_at") for c in checks] + [(verdict or {}).get("updated_at")]
        raw["prs"].append({"number": it["number"], "body": it.get("body") or "", "head": sha,
                           "labels": [lb["name"] for lb in it.get("labels", [])], "times": times,
                           "ci_running": any(c.get("status") != "completed" for c in checks),
                           "verdict": (verdict or {}).get("state")})
    for it in gh.get_all("/repos/{repo}/issues", state="open", labels="status/ready"):
        if "pull_request" in it or it["number"] == cfg["board_issue"]:
            continue
        since, comments = snapshot._timeline(gh, it["number"])
        raw["tasks"].append({"number": it["number"], "labels": [lb["name"] for lb in it.get("labels", [])],
                             "times": list(since.values()) + [c["created_at"] for c in comments] + [it.get("created_at")]})
    return raw


def evaluate(raw: dict, cfg: dict, now: datetime) -> list[dict]:
    """Pure. Stuck items, oldest first: number, kind, head, age (minutes), reason, labels, owner_wait."""
    minutes = settings(cfg)["minutes"]
    next_pr, next_ready = board_reasons(raw["board"].get("body") or "")
    in_run = set()
    for title in raw["runs"]:
        in_run |= {int(a or b) for a, b in _NUM.findall(title)}
    closes = {int(m.group(1)) for p in raw["prs"] if (m := snapshot._CLOSES.search(p["body"]))}
    out = []
    for p in raw["prs"]:
        m = snapshot._CLOSES.search(p["body"])
        if p["ci_running"] or p["number"] in in_run or (m and int(m.group(1)) in in_run):
            continue
        out.append({"number": p["number"], "kind": "pr", "head": p["head"], "labels": p["labels"], "times": p["times"],
                    "reason": next_pr.get(p["number"]), "green": p["verdict"] == "success"})
    for t in raw["tasks"]:
        if t["number"] in in_run or t["number"] in closes:
            continue
        out.append({"number": t["number"], "kind": "task", "head": "", "labels": t["labels"], "times": t["times"],
                    "reason": next_ready.get(t["number"]), "green": False})
    stuck = []
    for x in out:
        ages = [a for a in (snapshot.age_min(now, v) for v in x.pop("times")) if a is not None]
        if not ages or min(ages) < minutes:
            continue
        x["age"] = int(min(ages))
        x["owner_wait"] = "owner-reviews" in x["labels"] and x.pop("green")
        x.pop("green", None)  # (popped above only when the label is present)
        x["reason"] = OWNER_WAIT if x["owner_wait"] else " ".join((x["reason"] or "no job is queued for it").split())
        stuck.append(x)
    return sorted(stuck, key=lambda x: (-x["age"], x["number"]))


def labellable(x: dict) -> bool:
    return not x["owner_wait"] and not any(lb.startswith("needs/") for lb in x["labels"])


def render(stuck: list[dict], cfg: dict, tick_age, labelled: dict, now: datetime) -> str:
    n = len(stuck)
    lines = [MARKER, f"### Stuck (no job, no change for {settings(cfg)['minutes']} min)",
             f"Tick last ran: {snapshot.fmt_age(tick_age)} ago.", f"{n} item{'' if n == 1 else 's'}"]
    for x in stuck:
        key = f"#{x['number']}"
        tag = " (labelled needs/lead)" if key in labelled and labelled[key] == x["head"] else ""
        lines.append(f"- #{x['number']} {'PR' if x['kind'] == 'pr' else 'task'}, {x['age']} min: {x['reason']}{tag}")
    return statemod.render_body("\n".join(lines), {"labelled": labelled})


def find_comment(gh, board: int) -> dict | None:
    trusted = ghmod.trusted_logins()
    for c in gh.get_all(f"/repos/{{repo}}/issues/{board}/comments"):
        if (c.get("body") or "").startswith(MARKER) and (not trusted or ghmod.is_trusted((c.get("user") or {}).get("login"))):
            return c
    return None


def run(gh, cfg: dict, mode: str, now: datetime) -> str:
    raw = fetch(gh, cfg)
    stuck = evaluate(raw, cfg, now)
    prev = find_comment(gh, cfg["board_issue"])
    labelled = dict(statemod.read_state(prev["body"]).get("labelled") or {}) if prev else {}
    open_keys = {f"#{p['number']}" for p in raw["prs"]} | {f"#{t['number']}" for t in raw["tasks"]}
    labelled = {k: v for k, v in labelled.items() if k in open_keys}
    tick_age = snapshot.age_min(now, raw["tick_at"] or statemod.read_state(raw["board"].get("body") or "").get("last_tick"))
    body = ""
    try:
        if mode == "run" and settings(cfg)["label"]:
            for x in stuck:
                key = f"#{x['number']}"
                if not labellable(x) or labelled.get(key) == x["head"] and key in labelled:
                    continue
                gh.post(f"/repos/{{repo}}/issues/{x['number']}/labels", {"labels": [LABEL]})
                labelled[key] = x["head"]
                x["labels"] = x["labels"] + [LABEL]
                gh.post(f"/repos/{{repo}}/issues/{x['number']}/comments",
                        {"body": f"Stuck {x['age']} min: {x['reason']}. Signed: tick"})
    finally:
        body = render(stuck, cfg, tick_age, labelled, now)
        if mode == "run":
            if prev:
                gh.patch(f"/repos/{{repo}}/issues/comments/{prev['id']}", {"body": body})
            else:
                gh.post(f"/repos/{{repo}}/issues/{cfg['board_issue']}/comments", {"body": body})
    return body


def main(argv=None, gh=None, now: datetime | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--mode", choices=["run", "dry-run", "doctor"], default="dry-run")
    args = ap.parse_args(argv)
    if args.mode == "doctor":
        return 0
    try:
        cfg = block.load_config()
        gh = gh or ghmod.GitHub(repo=os.environ.get("GITHUB_REPOSITORY") or cfg["repo"])
        body = run(gh, cfg, args.mode, now or datetime.now(timezone.utc))
        print(body if args.mode == "dry-run" else f"stuck: board comment updated\n{body.split(statemod.START)[0].rstrip()}")
    except Exception as e:  # never fail the Tick job
        print(f"stuck: {type(e).__name__}: {e}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
