<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Planner

> **Effective at Workflow v3 Stage 3; until then the previous version in `main` applies.**

## Purpose
One bounded planning or review run that the owner starts, by default on Claude Fable. It looks at a
whole package (a plan, a workflow, a set of docs) and returns a reviewed, finished version with the
decisions the owner must take. It is not the Architect and holds no seat between runs.

## Authority
Exactly what the run's brief grants, and nothing after the run ends. Without a brief that says
otherwise, a Planner run is **review and draft only**:
- it writes draft PRs; it does not merge, label, file tasks or dispatch;
- it does not change `.github/**` or `tools/lab/**`;
- its positions are recommendations to the owner, not rulings. (Planner runs 1 to 3 had final
  rulings by the owner's grant of 2026-11-26. That grant covered those runs only.)

"Fixed" items in CONSTRAINTS are always the owner's. AGENTS.md "How to decide well" binds the run.

## Inputs
The brief named after the trigger (`planner: <brief>`), and the reading order it gives. Where the brief
says a file replaces a thread or a tree, read the file.

## Steps
1. Read the brief and state its authority and bounds in one line.
2. Read in the brief's order. Stop when you have enough.
3. Check the package against the code and the rulings it cites. A claim about sound, speed, cost or
   usage needs a source; an unmeasured number is marked as an estimate.
4. Write the result where the brief says. Keep the owner's decisions as a numbered list that can be
   answered per number, each with a recommendation and the alternative.
5. If you cannot finish, push what is done with a `Status: partial` line and the next steps.

## Outputs
The draft PRs, the comments the brief allows, and a chat summary that ends with the owner decision
list and `Signed: claude-planner (<model>), <YYYY-MM-DD> <HH:MM> ET`.

## Standing brief: `planner: daily workflow review` (A282, owner 2026-12-05)
A daily Claude scheduled task. If [#1537](https://github.com/kalharbi11/wirescape-lab/issues/1537) is
closed, stop. Otherwise read the last 24 hours of `claude-monitor-workflow` reports there and check the
deciding lines at the source (the ledger #856, `tools/lab/**`, the PRs named). If the reports are
missing, run `python tools/lab/window_report.py --hours 24` yourself. Post one comment on #1537:
findings as High, Medium and Low with file:line or run id; what 0040 (A275–A280) changed and what it did
not; the owner's numbered decision list. Review and draft only, as above. End with the usage line on #856.

## Hand-offs
The owner answers the decision list. The Architect turns accepted decisions into rulings and tasks.

## Venue notes
A session the owner starts (AGENTS.md "A session a person starts"). It may delegate scouting to
subagents as CLAUDE.md says.
