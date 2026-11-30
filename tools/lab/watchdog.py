# SPDX-License-Identifier: GPL-3.0-only
"""Watchdog (A153; issue #936). No model runs here and nothing is written but one dispatch.

Starts `agent-tick.yml` once when Tick looks stalled:
  - the board's lab-state `last_tick` is over 30 minutes old (or missing), and
  - no Tick run was created in the last 30 minutes, and none is queued or running, and
  - the board does not carry `agents/paused`.
It never dispatches the Architect or a builder and never edits labels, comments or the state:
Tick does that once it runs. Tick refreshes `last_tick` only on a change or every 30 minutes, so the
second condition keeps a healthy, quiet Tick from being started twice.
"""
import argparse
import os
import sys
from datetime import datetime, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from block import load_config  # noqa: E402
from gh import GitHub  # noqa: E402
from state import read_state  # noqa: E402
from tick import age  # noqa: E402

STALE_MINUTES = 30
TICK_WORKFLOW = "agent-tick.yml"


def decide(now: datetime, last_tick, paused: bool, runs: list[dict]) -> tuple[bool, str]:
    """Pure decision. `runs`: the latest Tick runs, each with `status` and `created_at`."""
    if paused:
        return False, "agents/paused is on"
    tick_age = age(now, last_tick, 1e9)
    if tick_age <= STALE_MINUTES:
        return False, f"last_tick {tick_age:.0f} min old"
    for r in runs:
        if r.get("status") in ("queued", "in_progress", "waiting", "pending", "requested"):
            return False, f"a Tick run is {r.get('status')}"
        if age(now, r.get("created_at"), 1e9) <= STALE_MINUTES:
            return False, "a Tick run started in the last 30 min"
    shown = "missing" if tick_age >= 1e9 else f"{tick_age:.0f} min old"
    return True, f"last_tick {shown} and no recent Tick run"


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--mode", choices=["run", "dry-run"], default="run")
    args = p.parse_args()
    cfg = load_config()
    gh = GitHub(repo=os.environ.get("GITHUB_REPOSITORY") or cfg["repo"])
    board = gh.get(f"/repos/{{repo}}/issues/{cfg['board_issue']}")
    paused = "agents/paused" in [lb["name"] for lb in board.get("labels", [])]
    last_tick = read_state(board.get("body")).get("last_tick")
    runs = gh.get(f"/repos/{{repo}}/actions/workflows/{TICK_WORKFLOW}/runs", per_page=5).get("workflow_runs", [])
    fire, why = decide(datetime.now(timezone.utc), last_tick, paused, runs)
    print(f"watchdog: {'start Tick' if fire else 'no action'} ({why})")
    if fire and args.mode == "run":
        gh.post(f"/repos/{{repo}}/actions/workflows/{TICK_WORKFLOW}/dispatches",
                {"ref": "main", "inputs": {"mode": "run"}})
        print("watchdog: agent-tick.yml dispatched on main")
    return 0


if __name__ == "__main__":
    sys.exit(main())
