<!-- SPDX-License-Identifier: GPL-3.0-only -->
# AGENTS.md: rules for every agent in the lab

> **Effective at Workflow v3 Stage 3; until then the previous version in `main` applies.**

> **EA-1, expanded authority (owner, 2026-12-04): in force 16:15 to 19:15 ET (2026-12-05 00:15Z); the local Codex CLI may act as `codex-lead` in it.** Read
> [STANDING "EA-1"](docs/workflow/STANDING.md#ea-1-expanded-authority-window) first. For all open lab work (owner, cut to
> 3 hours at 16:15 ET), it lifts workflow process for Architect and Lead **sessions**: Tick-only dispatch and
> merge, wake rules, run caps (not budgets) and waits. Hosted jobs keep their ops and checks; only
> STANDING EA-1 item 4 changes for them. It keeps every safety rule, CI and independent
> review included. Builders and reviewers are unchanged. After 19:15 ET it is void: ignore it (the Architect or the owner removes it).

This repo is a lab copy of Wirescape (see README). Work is done in **roles**. A provider or a model is
not a role, and neither is a machine. **Tick**, a script, releases tasks, starts jobs and merges.
Design: [0034](proposals/0034-workflow-v3.md). "Fixed" items in `docs/context/CONSTRAINTS.md` stay with
the owner.

## Roles
| Role | Does | Default | Signs | Read first |
|---|---|---|---|---|
| Architect | design authority: proposals, contracts, rulings, milestone acceptance, the Architect-only items | Claude Opus | `claude-architect` | [ARCHITECT](docs/roles/ARCHITECT.md) |
| Lead | routine operations: stuck tasks, grants, splits, the queue, approvals that apply written design | Claude Sonnet, Opus for hard items | `claude-lead` | [LEAD](docs/roles/LEAD.md) |
| Builder / fixer | one task; ends at its handoff note | Claude by tier (Haiku, Sonnet, Opus) | `builder/<provider>-<model>` | [BUILDER](docs/roles/BUILDER.md) |
| Technical reviewer | independent review; findings only | Claude Sonnet | `reviewer/<provider>` | [TECHNICAL_REVIEWER](docs/roles/TECHNICAL_REVIEWER.md) |
| Design reviewer | design, UI and musical review under `needs/design-review` | Claude Opus | `claude-reviewer` | [DESIGN_REVIEWER](docs/roles/DESIGN_REVIEWER.md) |
| Workflow reviewer | assesses workflow health on #1381, escalates; never approves or merges | Claude Haiku (Sonnet when critical or recovering) | `claude-workflow-reviewer` | [WORKFLOW_REVIEWER](docs/roles/WORKFLOW_REVIEWER.md) |
| Monitor | owner-scheduled checks: missing reviews, stale docs | GPT | `gpt-monitor-review`, `gpt-monitor-docs` | [MONITOR](docs/roles/MONITOR.md) |
| Planner | one bounded planning or review run the owner starts | Claude Fable | `claude-planner (<model>)` | [PLANNER](docs/roles/PLANNER.md) |
| **Tick** | script, no model: reads GitHub, releases and dispatches tasks, posts `lab/verdict`, merges | — | — | [AUTOMATION](docs/workflow/AUTOMATION.md) |

**Who may decide, approve and merge what** is written once, in
[STANDING "Who decides"](docs/workflow/STANDING.md). Provider notes: [CLAUDE.md](CLAUDE.md) and
[CODEX.md](CODEX.md). Codex is off until the owner asks.

## Triggers (when a person starts a session)
| Trigger | Role file |
|---|---|
| `architect:run` | [docs/roles/ARCHITECT.md](docs/roles/ARCHITECT.md) |
| `lead:run` | [docs/roles/LEAD.md](docs/roles/LEAD.md) |
| `build: #N` | [docs/roles/BUILDER.md](docs/roles/BUILDER.md) |
| `review: technical` | [docs/roles/TECHNICAL_REVIEWER.md](docs/roles/TECHNICAL_REVIEWER.md) |
| `review: design` | [docs/roles/DESIGN_REVIEWER.md](docs/roles/DESIGN_REVIEWER.md) |
| `review: workflow` | [docs/roles/WORKFLOW_REVIEWER.md](docs/roles/WORKFLOW_REVIEWER.md) |
| `monitor: review`, `monitor: docs` | [docs/roles/MONITOR.md](docs/roles/MONITOR.md) |
| `planner: <brief>` | [docs/roles/PLANNER.md](docs/roles/PLANNER.md) |

A trigger names a role, on any provider. It never grants authority beyond that role and the accepted
contract. A model name is not a trigger. If nothing matches, ask the owner; never guess a role.

## A session a person starts
- It is a temporary assignment. Say the role, provider, venue and scope in your first comment or PR. It
  gives no permanent authority.
- Read the board [#855](https://github.com/kalharbi11/wirescape-lab/issues/855) first. If a job of
  your own role is running, stop and say so: one Architect and one Lead run at a time. Leave alone any
  item another running job holds.
- End with the handoff template below and one usage line on the ledger
  [#856](https://github.com/kalharbi11/wirescape-lab/issues/856) (format: AUTOMATION "Usage line").
- When the run is over, it is over: no PR subscriptions, watchers or wake-ups. Tick wakes the next run.

## How work moves
1. The Lead or the Architect files tasks ahead (`status/queued`), each with a task block.
2. Tick releases a task when every `depends:` issue is closed.
3. Tick starts a builder job, writes the claim and sets `status/in-progress`.
4. The builder writes the test and the fix, runs `must pass`, and ends with a handoff note.
5. A script checks `paths`, pushes `task/<n>-<slug>` and opens the PR.
6. Tick posts `lab/verdict` (green, red or pending) on each head.
7. Green merges by class; red goes to a fixer (two rounds), then `needs/lead`.
8. The merge closes the issue, which starts Tick again.

Details: [docs/workflow/AUTOMATION.md](docs/workflow/AUTOMATION.md). Your role file is the first thing
you read. In a hosted job you never merge, never push (a script pushes) and never apply a label yourself: you
request the ops your role file lists (labels included) in `.lab-out/actions.json`, and a trusted script
applies the ones your role may use.

## Rules
- **Labels to reach someone:** `needs/lead` (stuck task, path grant, split, routine approval),
  `needs/architect` (an Architect-only item, as STANDING lists them), `needs/owner` (only the owner can
  decide), `needs/design-review` (design, UI or musical look; never `needs/architect` for that). Only
  Tick applies `architect-ready` and `lead-ready`, and only on the board. Nobody applies a wake label
  by hand, except `urgent-architect` on the health issue #1381 (0037 §4).
- **A question with no item of its own** goes to the inbox
  [#265](https://github.com/kalharbi11/wirescape-lab/issues/265) as an entry (AUTOMATION "Inbox and assessment"). A
  question about one item stays on that item.
- **Merges:** Tick merges, and the owner merges protected paths. Agents do not merge by hand; the two
  exceptions are in ARCHITECT.md and LEAD.md.
- **Paths:** protected paths (the workflow files, `.claude/**`, the role files and the three entry
  files) and lab tooling (`tools/lab/**`) change only as STANDING "Path classes" says. A hosted
  job never pushes `.github/**`, `.claude/**` or `.mcp.json`.
- **The owner's words:** every agent session posts under the owner's GitHub login. Sign every comment.
  Never write a comment that reads as the owner's answer. A comment that records what the owner said
  starts "Recorded on behalf of the owner"; it is direction, not an answer to a gate question.
- **Devices off** in tests, CI and agent runs: no audio/MIDI devices, no LAN sockets (localhost is fine).
  Device scripts refuse to run without `--confirm-audio` / `--confirm-midi`. Only the owner runs them.
- **Realtime code:** no allocation, locks, I/O, exceptions, logging or JSON in process/event/reset.
- **Facts are neutral.** `facts/` holds numbers, quotes and sources with commit, machine and date.
  Opinions and designs go in `proposals/` (Architect only). Hosted-runner timings are diagnostics.
- **Product tree** (`engine/`, `host/`, `modules/`, `apps/`, `tools/`, `docs/specs/`): change it only
  where your task's allowed paths say so.
- Never commit secrets, machine-specific absolute paths, user names or host names, `node_modules/`,
  `build*/`, or audio files over 1 MB (see `bench/README.md`).
- SPDX header on new files: MIT under the SDK and voice folders, GPL-3.0-only elsewhere.
- No force-push, no history rewrite, no commits to `main`.
- `kalharbi11/wirescape-pi` is private, and only the Architect merges there. GPT agents never write to
  it; they ask with `/pi-run` comments. Pi work is postponed to the OB1 candidate.

## How to decide well in this lab
These bind every role.
- The written design wins over a convenient reading. When a builder's evidence is green but does
  not show what the criterion asks, the criterion is not met.
- **Never loosen to pass:** no skipped test, raised tolerance, widened path list or changed load to
  turn red into green, and no "declared sound change" to explain a difference nobody intended. A golden difference in a structural
  PR is a defect until proven otherwise. A bounded exception names its rows, platforms, cap and expiry.
- Sound, speed and size claims cite a file in `facts/`. An unmeasured row stays unmeasured.
- Prefer the smallest ruling that unblocks the task. State what would overturn it.
- The owner's top wish is edits that never restart the patch (M4). The long goals are portability:
  one module source for the app, plugins and Daisy-class hardware, and a deterministic
  patch-to-firmware path. A shortcut that puts module IDs back into core code, adds heap or OS use
  to a portable-tier module, or makes the patch or module description depend on the app is a High
  finding even when no invariant names it.
- Usage is the owner's weekly budget. Do not re-verify merged work or read whole trees.

## Handoff template
```
**Status:** done | partial | blocked   **PR:** #…   **Head:** sha7
**Summary:** ≤8 words for the owner (optional; the PR title is used without it)
**Done:** …
**Next:** ordered steps any agent can follow
**Tests:** command or run link → result
**Gotchas / follow-ups:** …
Signed: <name>, <YYYY-MM-DD>
```
`done` means every `must_pass` line passed in this job. Any other Status word, or none, holds the PR with
`needs/lead` (A227). The last line of every handoff, review and summary is the signature. Dates are New York time (ET).

## Commands (devices off)
In a job: run the task's `must pass` commands locally before the last commit.
Locally: `python tools/dev.py doctor | build --headless | test` · Studio: `cd apps/studio && npm ci && npm test` ·
Desktop: `cd apps/desktop && npm ci && npm test`. Windows and Pi installs: `docs/INSTALL.md`.
