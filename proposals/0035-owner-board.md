<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0035 — Owner Board and repository reporting (RB)

**Status:** accepted (A228, 2026-12-03). Sources: the Architect's plan [#1271](https://github.com/kalharbi11/wirescape-lab/issues/1271),
the planner's review on #1271 (2026-12-02 20:40 ET, final), and the owner's answers Q8–Q10 and the timing
addendum on [#1270](https://github.com/kalharbi11/wirescape-lab/issues/1270). The contract an agent builds
against is [`docs/workflow/OWNER_BOARD.md`](../docs/workflow/OWNER_BOARD.md); this file keeps the reasons.

## 1. Goal
One generated page tells the owner what needs them, what merged, what is in flight, what the workflow
costs, and which build each device should take. It is also a workflow component: later, agent packs read its
sections instead of scanning TASKS, CURRENT and ROADMAP (RB-6). The owner builds the phone panel and chooses
notification delivery; this plan ships only the page the panel reads.

## 2. Decisions
| # | Decision | Why |
|---|---|---|
| 1 | Code in `tools/report/`, tests in `tools/report/tests/`; it imports `tools/lab` readers read-only | Not a control path, so its tasks are `merge: lead`, and it has no SR16 overlap with v3 tasks (planner) |
| 2 | Tick stays the only writer of execution state; the report never feeds dispatch; it never edits `tools/lab/tick.py` or `tools/lab/config.json` | A reporting fault can only make data stale |
| 3 | Contract `owner-board/v1` (JSON) with `repo_sha` and Tick's `last_tick`; unknown is `null`, never `0`; settings in `tools/report/config.json` | Freshness must be visible; a missing number must not read as zero |
| 4 | A separate workflow `agent-report.yml`: a read-only `build` job makes the JSON; a `publish` job with `issues: write` runs one fixed script `tools/lab/report_publish.py` that checks schema and size and patches one configured issue. JSON in a hidden marker block like `lab-state`. Writes only on change or after 60 minutes. The issue never carries a label | Least privilege; no loop with Tick (`agent-tick.yml` does not listen to it) |
| 5 | Owner classification: `needs/owner` stays the routing signal. Type comes from existing labels (`owner-decides` = decision, `owner-reviews` = testing, `needs/owner` on a PR or protected path = approval). Only `owner/urgent`, `owner/setup`, `owner/deferred` are added (owner Q8 = A). `owner/*` labels are never read by dispatch; conflicts are shown, not resolved; unknown urgency stays unknown | Fewer labels to keep consistent |
| 6 | Merge records from GitHub `merged_at` and the merge sha, never from issue closure or model text. Summary: the handoff's optional `**Summary:**` line (added in #1163), else the PR title. Category from changed paths. Lab only in deployment 1 | Records must be facts |
| 7 | Builds: device aliases only; ancestry by the compare API; a `Testing build:` line whose comment carries a session footer is marked `relay` | The repo is public (owner Q9 = A); cloud sessions post under the owner's login |
| 8 | Default build candidate per device: the latest Lab-CI-green `main` commit, kept apart from device-tested and owner-confirmed builds (owner Q10 = A). A Haiku CLI agent must be able to prepare a build from `OWNER_BOARD.md` "Build preparation" without an Architect nominating it | Lab CI does not prove device readiness |
| 9 | No generated cells inside `TASKS.md` or `ROADMAP.md`; a drift checker reports differences on the board instead | Bot edits to hand-edited files conflict with every Architect docs PR |
| 10 | Task prefix `RB` (OB is the Owner Build milestone) | Name collision |

## 3. Publication and privacy (owner Q9 = A)
The page lives in this public repo, like #855 and #856. Never published: credentials, tokens, IP addresses,
host names, user names, personal information or detailed device descriptions. Usage numbers and non-sensitive
build history are public by the owner's choice.

## 4. Timing (owner addendum, 2026-12-02 21:06 ET)
RB builder work runs now, in parallel with v3, wherever it does not share paths, dependencies or scarce slots
with activation-critical work. The planner's "no builder task before leg L1" no longer applies. When v3 is
ready, the owner sends an explicit instruction to wrap up: then no new RB task is admitted, and active ones end
at a reviewed merge or a documented checkpoint. RB resumes after activation under the first-release rules
(8 slots, 24 Architect runs a day). Usage before activation is archived at the `v3` boundary, not erased.

## 5. What would change this
The owner. A contract test failing on live data for a week sends RB-6 back to design.

Signed: claude-architect, 2026-12-03
