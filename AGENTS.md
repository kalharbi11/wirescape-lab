<!-- SPDX-License-Identifier: GPL-3.0-only -->
# AGENTS.md: rules for every agent in the lab

This repo is a lab copy of Wirescape (see README). The **Claude Architect** holds design authority,
rulings, reviews and milestone acceptance, and does the lead's work in its runs. **Tick**, a script,
releases tasks, starts short jobs and merges (owner, 2026-11-28; [0027](proposals/0027-automatic-workflow.md)).
Builders are short `claude -p` jobs that end at their push. "Fixed" items in
`docs/context/CONSTRAINTS.md` stay with the owner.

## Who's who
| Name | Runs on | Does |
|---|---|---|
| **Claude Architect** | Claude (Opus) | design authority; required only for the Architect-only items (A187); lead work while Codex is away; [ARCHITECT](docs/roles/ARCHITECT.md) |
| **Claude reviewer** | Claude (Opus) | design, UI and musical review under `needs/design-review`; [REVIEWER](docs/roles/REVIEWER.md) |
| `claude-planner` | Claude (Opus) | two bounded planning runs (owner, 2026-11-26); rulings final; [brief](docs/context/planner/README.md) |
| **Tick** | script, no model | reads GitHub, releases and dispatches tasks, posts `lab/verdict`, merges |
| Builder / fixer | `claude -p` job by tier (Haiku, Sonnet, Opus); Codex on the laptop for `runner: local` tasks and Claude-cooldown overflow | one task, ends at its push; [BUILDER](docs/roles/BUILDER.md) |
| Codex lead | Codex, owner's laptop, only while online on #857 | main lead coordinator: lead work, reviews, approvals, queue; [LEAD](docs/roles/LEAD.md) |
| Independent reviewer | review job (Sonnet or Haiku), Codex, or a cloud session's subagent; never the author | reviews and prepares, never approves; [REVIEW](docs/roles/REVIEW.md) |

**Triggers when a person starts a session by hand:**
| Trigger | Read |
|---|---|
| `architect:run` | [docs/roles/ARCHITECT.md](docs/roles/ARCHITECT.md) |
| `lead:run` (Codex) | [docs/roles/LEAD.md](docs/roles/LEAD.md) |
| `build: #N` (any engine) | [docs/roles/BUILDER.md](docs/roles/BUILDER.md) |
| `review: design` | [docs/roles/REVIEWER.md](docs/roles/REVIEWER.md) |
| `planner: run 2a` / `2b` (or `2`) | [Planner brief](docs/context/planner/README.md) |

A trigger never grants authority beyond the accepted contract.

## Who decides
Owner: Fixed items, settings, `release: owner`, sound by ear. Architect: design, contracts, rulings,
milestone acceptance, and the Architect-only items. Codex lead (while online): everything else, with
approvals. Independent reviewer: findings only. See
[STANDING.md "Who decides what"](docs/workflow/STANDING.md) (A187).

## How work moves
1. The Architect or the Codex lead files tasks ahead (`status/queued`), each with a task block.
2. Tick releases a task when every `depends:` issue is closed.
3. Tick starts a builder job, writes the claim and sets `status/in-progress`.
4. The builder writes the test and the fix, runs `must pass`, and ends with a handoff note.
5. A script checks `paths`, pushes `task/<n>-<slug>` and opens the PR.
6. Tick posts `lab/verdict` (green, red or pending) on each head.
7. Green merges by class; red goes to a fixer (two rounds), then `needs/lead`.
8. The merge closes the issue, which starts Tick again.

Details: [docs/workflow/AUTOMATION.md](docs/workflow/AUTOMATION.md); your role file is the first thing you read.
A builder never merges, never pushes (a script pushes) and never applies labels.

## Rules
- **Labels to reach someone:** `needs/architect` (review, ruling, release), `needs/lead` (stuck task,
  path grant, split), `needs/owner` (only the owner can decide), `needs/design-review` (design, UI or
  musical look; never `needs/architect` for that). Only Tick applies `architect-ready` and
  `lead-ready`, and only on the board (#855). Nobody applies a wake label by hand.
- **Merges:** Tick merges a `merge: lead` PR on a green `lab/verdict` at the exact head; a
  `merge: architect` PR also needs `Approved for merge <sha7>` from the Architect or the Codex lead (never
  the author's engine). Agents never merge by hand, except the Codex lead when Tick's merge failed (LEAD).
- **Control paths** (`.github/**`, `tools/lab/**`, `docs/roles/**`, `CLAUDE.md`, `AGENTS.md`, `CODEX.md`,
  `.claude/**`, `.mcp.json`) change only in a `merge: architect` task; agents never push `.github/**`,
  `.claude/**` or `.mcp.json`.
- **Never loosen to pass:** no skipped test, raised tolerance, widened path list or changed load
  to turn red into green. A golden difference in a structural PR is a defect until proven otherwise.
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
- `kalharbi11/wirescape-pi` is private, and only the Claude Architect merges there. GPT agents never
  write to it; they ask with `/pi-run` comments. Pi work is postponed to the OB1 candidate.

## Handoff template
```
**Status:** done | handoff-ready | blocked   **PR:** #…   **Head:** sha7
**Done:** …
**Next:** ordered steps any agent can follow
**Tests:** command or run link → result
**Gotchas / follow-ups:** …
Signed: <name>, <YYYY-MM-DD>
```
Dates are New York time.

## Commands (devices off)
In a job: run the task's `must pass` commands locally before the last commit.
Locally: `python tools/dev.py doctor | build --headless | test` · Studio: `cd apps/studio && npm ci && npm test` ·
Desktop: `cd apps/desktop && npm ci && npm test`. Windows and Pi installs: `docs/INSTALL.md`.
