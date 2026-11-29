<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Workflow plan change proposal: engine-neutral roles, one verdict, a dispatcher

**Proposal to the owner, 2026-11-28 (ET).** It goes with [the workflow report, revision 4](Efficient%20autonomous%20Claude%20workflows.md) and rests on the [Claude trial review](claude-trial-review-2026-11-28.md) and a read of this repository at `9e57085`. It rules nothing. It sits in `reports/` because `proposals/` is the Architect's; if the owner accepts it, the Architect or `claude-planner` transcribes it into a numbered proposal, the role files and TASKS. Section 7 lists the decisions that are the owner's.

The proposal has four parts. The agent roles lose their vendor names, so a Claude lead and a Codex lead read one brief and continue each other's work (§1, §2). The owner's computer gets a small set of CLIs and one loop script, outbound only (§3). A new track **W** builds the machinery in six small tasks (§4). And the order of the remaining lab work changes in three places so that the cheap, script-friendly work runs first and the promotions stop hitting path gaps (§5).

## 1. Roles: one file per role, no vendor in it

| Role | Signs as | Reads | Does | Replaces |
|---|---|---|---|---|
| **Lead** | `<engine>-lead` (`claude-lead`, `codex-lead`) | `AGENTS.md`, `docs/roles/LEAD.md`, the exception digest | Runs `tick.py --once`, decides the digest's lines within the lead's standing rules (SR1–SR19 and their bounds), ends. Merges what the lead may merge today | `CODEX_LEAD.md` ("You are gpt-lead"), the trial coordinator, the lane refresh |
| **Builder** | `<engine>-builder` | `AGENTS.md`, `docs/roles/BUILDER.md`, its issue | Test first, fix, local gate, push, PR as ready, handoff note, end | Lanes B1–B5, `claude-builder<N>`, "keep working" continuation |
| **Fixer** | `<engine>-fixer` | the same, plus the digest comment and the handoff note | One correction on the existing branch, local gate, push, end. Two rounds at most (SR6) | In-session CI waiting |
| **Architect**, **planner** | unchanged | unchanged, except the lane refresh (§6) | unchanged | — |

Triggers become engine-neutral: `lead:run` on any engine starts the Lead role, and `build: #<issue>` starts a Builder. `claude lead: run` and the `N:run` lane triggers stay as aliases until the owner retires them. "One lead active at a time" is replaced by a lock: a lead run or the loop takes the dispatcher claim on the board issue (a comment with an expiry time) before it acts, so two leads never act at once and neither needs to know the other exists.

**Tiers replace the Model column in TASKS.** A task names what it needs, not who sells it. The labels are named `effort/…` because the acceptance format already uses `tier:` for T0–T2.

| Tier | For | Claude | Codex |
|---|---|---|---|
| `light` | facts rows, docs, test wiring, mechanical edits | Haiku | Luna |
| `standard` | most tasks | Sonnet | Terra |
| `heavy` | engine, sidecar, protocol, anything under contract review | Opus | Sol |

The rule "one failed correction round on Sonnet moves the task to Opus" becomes "one failed round moves the task up a tier".

**Files to change** (from a line-by-line inventory made in this session; the full list has 50 rows and can be regenerated):

| File | Change |
|---|---|
| `AGENTS.md` | "Who's who": Lead on any engine; builders are short sessions, one per task. Replace "Builders: one lane, long sessions" (lines 45–63) with a pointer to `docs/roles/BUILDER.md`. Add `lead:run` and `build:` to the trigger table |
| `docs/context/CODEX_LEAD.md` | Move the role to `docs/roles/LEAD.md` without "You are gpt-lead". Keep the Codex-only parts (signing with time, the 10% and 20% usage reserves, uploads) in `CODEX.md` |
| `CLAUDE.md` | `claude-lead` points to `docs/roles/LEAD.md`. In the Architect protocol, "check each lane B1–B5" becomes "read the exception digest" |
| `CODEX.md` | Drop "persistent lead and B1–B5 sessions"; point to the two role files |
| `docs/workflow/BUILDERS.md`, `CLAUDE_TRIAL.md` | Mark as history in one line at the top (BUILDERS already half says so). The trial file's useful rules move into the role files |
| `docs/workflow/README.md` | Replace "Builder continuation after CI" (it tells builders to wait and re-check in-session) with the handoff and Result rule in §2. Add the tier and queue labels to the label table |
| `docs/workflow/STANDING.md` | SR12 (line 64: "at most five builders, all ChatGPT chat sessions" and "Lead changes are the owner's") is rewritten for slots and the dispatcher claim. SR16 and SR21 swap lane wording for track wording. SR20(a) self-release is replaced by the queue label |
| `AGENTS.md` Rules and `CLAUDE.md` "Review queue" | Both require an Open inbox row before a review and let only the owner or lead apply `architect-ready`. §2 changes both; the text must say so |
| `CLAUDE.md` trigger list | Add `lead:run` and `build: #<issue>`. The file says "never guess a name", so the new triggers must be written there |
| `docs/workflow/TASKS.md` | Model column to Tier. Remove rows for work that has merged: #826, #793, #818 and #842 are closed but still listed as released |
| `.claude/settings.json` | Remove `subscribe_pr_activity`, `unsubscribe_pr_activity` and `send_message` from the allow list, so a cloud builder cannot quietly become an event sink again |

The inventory found eight contradictions between these files today (for example, TASKS says the lanes are history while `AGENTS.md` and `CODEX.md` describe them as live). The edits above remove all eight.

## 2. State: everything a lead needs is on GitHub

| Thing | Where | Notes |
|---|---|---|
| Queue | Issues labelled `status/ready` (exists) plus one `effort/light`, `effort/standard` or `effort/heavy` (new) | TASKS keeps the order and the gates; the label is what scripts read. Scripts trust a label only when the owner's own login applied it. Open issues only (closed #826 still carries `status/ready`) |
| Agent identity | A machine account or GitHub App for every agent, separate from the owner's login | Today all agents post as the owner, so nothing can tell an agent's comment from the owner's. See the report, rule 4 |
| Claim | A comment on the issue: `Claimed: <role>/<engine>; <ISO time>; expires <ISO time>; branch: task/<n>-<slug>` | Extends TASKS rule 1 with an expiry. The loop renews its own claims while the local process lives and kills the process before a claim lapses. The earliest claim comment wins a tie. This replaces the vendor-named `agent/gpt-*` and `agent/claude-*` labels |
| CI result | Commit status `lab/verdict` on the PR head, set by the digest job | `pending` until every expected workflow has finished, then `success` or `failure` |
| Handoff note | The builder's last PR comment: head, what was done, local gate output, what was not verified | Written by the model |
| Result | The handoff note plus a line the script appends: `Verdict: success at <sha>` with the digest link | The CI claim comes from the script, which answers the trial's wrong "all green" Results (D9, D10) |
| Review queue | PRs labelled `needs/architect` with a green verdict | The label search is the queue. An inbox row is written by the Architect when it rules, not by a docs PR beforehand (about 15 docs-only PRs in the trial, D29) |
| Architect request and lock | Request: `architect-ready` on one issue. Lock: a claim comment on the board issue, `Architect: <session>; expires <ISO time>` | `tick.py` applies the request when two reviews wait or one has waited 45 minutes, and at most once per 60 minutes unless a row is `now`. Any Architect run, including the owner's scheduled one, writes the lock first, stops if an unexpired lock exists, and clears both at the end (two Architects ran at once in the trial, D26) |
| Board | One pinned issue. Body: the exception digest, at most 40 lines, rewritten each tick. Labels: `agents/paused` (new) is the stop switch | Replaces the trial board and its hand-edited table |
| Ledger | One line per session in a local file; one summary comment per merged PR (sessions, engine, tier, tokens by type, fixer rounds) | The local file never enters the repository (no machine names or paths) |

## 3. CLI setup on the owner's computer

Nothing here opens a port. The computer makes HTTPS calls to GitHub and to the two vendors, and runs local processes.

| Install | Login | Used for |
|---|---|---|
| `git`, `gh`, Python 3.12, the lab's build tools (`python tools/dev.py doctor`) | A fine-grained token on the agent account for `wirescape-lab` and `wirescape-test` only: contents, pull requests, issues, commit statuses (read). Never `wirescape-pi` | The loop, worktrees, the local gate |
| `claude` (Claude Code) | The Max plan login. Never `--bare`, which skips the plan login | Builder, fixer, lead exception runs |
| `codex` | `codex login` with the Plus plan, on this one machine | Fallback lead and builder; advisory `codex exec review` |
| Optional: `opencode` or `aider` with an OpenRouter key | Key in the loop's local config only | Light-tier overflow, after the one-task test |

| Role | Claude command | Codex command |
|---|---|---|
| Builder, fixer | `claude -p "<prompt>" --model <tier model> --output-format stream-json --max-turns <n>` in the task's worktree | `codex exec -m <tier model> --json -o <result file> "<prompt>"` in the same worktree |
| Lead exception run | `claude -p "lead:run" --model sonnet --output-format json` | `codex exec -m <cheapest model that follows the brief> "lead:run"` |
| Pre-review (opt-in) | `claude -p "<review prompt>" --model sonnet` | `codex exec review --base main` |

The flags for `claude` were checked against the CLI reference in this session. The Codex flags come from revision 3's reading of the CLI source; the model names for each tier should be read from `/model` on the machine.

Settings that matter:

- **A dedicated OS user** for the loop, with no admin rights and no audio or MIDI device access. Devices stay off: headless builds only.
- **A small Claude config for that user:** an allow list for `git`, `gh`, `python tools/…` and the build; no MCP connectors. A local run then carries far fewer tool schemas than a cloud session's 86–137, which were most of the trial's 55–76K prefix.
- **`CLAUDE_CODE_AUTO_COMPACT_WINDOW=200000`** as a safety net. A builder that ends at push should never reach it.
- **Loop config, local only:** slots (start with 2), engine order per role, a cap on runs per engine per window (the scripts cannot read the Codex 10% and 20% reserves, so the owner sets the cap from `/status`), claim expiry (90 minutes), poll interval (2 minutes), back-off on network errors.
- **Branch protection:** require `lab/verdict`. Protection already applies to administrators. "Require branches to be up to date" is off today, so several green PRs could merge on stale bases; either turn it on or let `tick.py` enable auto-merge for one PR at a time.
- **The loop runs a pinned copy of `tools/lab/`.** It executes with a write token on the owner's computer, so it runs from a commit the owner advances by hand, never from whatever `main` holds after an auto-merge.

When the computer is off, the owner starts cloud builders by hand with `build: #<issue>`. They follow the same role file and need no coordinator.

## 4. Track W: the machinery as six tasks

Track W owns `tools/lab/**`, `tools/ci/ci_digest.py` and its test, `.github/workflows/ci-digest.yml` and `docs/roles/**`. It touches no product path, so it runs beside every other track.

| Task | What | Allowed paths | Done when | Tier | Merge |
|---|---|---|---|---|---|
| **W0-1** verdict | `ci_digest.py` sets commit status `lab/verdict` for the head: `pending` while Lab CI, Golden or M1 paired has an unfinished run on that head, else `success` or `failure`. The verdict list is separate from the digest's four names | `tools/ci/ci_digest.py`, `tools/ci/test_ci_digest.py`, `.github/workflows/ci-digest.yml` | Unit tests cover pending, green, red, a skipped workflow, a stale head and a dropped final event (recomputed on request); one real PR shows exactly one final status per head | standard | Architect review (it adds `statuses: write` to a workflow, which SR4 does not cover) |
| **W0-2** local gate | `tools/lab/paths_check.py`: compare a diff with the `paths:` globs in the task issue. Make `tools/dev.py accept` read its acceptance block (`paths:`, `must_pass:`) from the owner-written issue body; today it reads `docs/tasks/*.md`, which no longer exists | `tools/lab/**`, `tools/foundation/acceptance.py` and its test | `python tools/dev.py accept <issue>` runs the issue's commands and fails on an out-of-path file, naming it | standard | Architect review |
| **W0-3** role files | `docs/roles/LEAD.md`, `BUILDER.md` (fixer included), each under 60 lines, plus the edits in §1 | docs only | The eight contradictions in §1 are gone; a builder's mandatory reading is `AGENTS.md`, one role file and its issue | — | Architect writes it (agent policy) |
| **W0-4** tick, read side | `tools/lab/tick.py --once --dry-run`: read queue, claims, open task PRs and verdicts; print the actions it would take and the exception digest | `tools/lab/**` | Tests run against recorded API fixtures; a dry run on the live repository matches a hand check | standard | Architect review |
| **W0-5** tick, write side | Claims with expiry, Result line, auto-merge for green `merge: lead` tasks, `needs/architect` and the `architect-ready` rule, board update, `agents/paused` | `tools/lab/**` | Three tasks go from `status/ready` to merged with no model in the lead seat | standard | Architect review (it merges) |
| **W0-6** engines | `tools/lab/engines.py`: start `claude -p` or `codex exec` in a worktree, detect a limit (rate-limit event, then limit text; never the exit code alone), cooldown, ladder, ledger line | `tools/lab/**` | A forced limit on each engine moves the task to the next engine and records the reset time | standard | Architect review |

Two follow-ups are not in the track because they need a ruling first: making the OB-g7 advisory jobs report their result as data (they go red today because the steps `exit 1` under `continue-on-error: true`, at lines 135, 145, 232, 242, 350, 362, 452 and 464 of the workflow), and wrapping `tools/promote.py` in a script that opens the promotion PR (§5).

Every `tools/lab/` task takes an Architect review, because that code runs outside CI with a write token. W0-1, W0-2 and W0-4 have no dependency on each other and can start at once. W0-5 needs W0-1 and W0-4. W0-6 needs W0-4. Until W0-5 merges, a lead run does by hand what `tick.py` will do, from the same role file.

## 5. Order of the remaining lab work

The tracks and gates of proposal 0026 stand. Three changes to order are proposed.

**1. Track W and the lead-merge backlog go first.** The open tasks that need no Architect review and touch disjoint paths are the right first load for the new workflow: they are cheap, they exercise every part of the machinery, and a mistake costs little.

| First wave (all `merge: lead`) | Issue | Tier |
|---|---|---|
| PROMO-h: bench tests read `module_sets.json`; S0_PROVENANCE line | [#843](https://github.com/kalharbi11/wirescape-lab/issues/843) | standard |
| `sdk_drop_in.py` exact-equality check and duplicate-ID case (A140 Low) | to file | light |
| `CODEX_RUNBOOK.md` P5 points at `modules/guttr` (A140 Low) | to file | light |
| X2 | [#760](https://github.com/kalharbi11/wirescape-lab/issues/760) | standard |
| Q1 conclusion | [#775](https://github.com/kalharbi11/wirescape-lab/issues/775) | standard |
| T-SHARED, Pi PR | [#767](https://github.com/kalharbi11/wirescape-lab/issues/767) | standard |
| RL "Reload engine" | [#794](https://github.com/kalharbi11/wirescape-lab/issues/794) | standard |

**2. Intake hardening before the next promotion.** PROMO Random #844 is released, but the Macro promotion spent 38% of its tokens on four stop-ruling-push cycles and GUTTR hit two more. Two things remove the cause, and both should merge before #844 starts: #843 (a promotion then edits one list, not three test files), and a promotion script that runs `tools/promote.py`, regenerates the catalogue files and opens the PR with no model. The computer's token reaches both repositories, so the cross-repository block (D1) does not arise. Tracks M2 to M4 are eight promotion PRs; with the script each becomes a mechanical PR plus one Architect review per bundle, which TASKS already allows.

**3. Flaky required checks move up.** Once no session waits on CI, a flake no longer wakes anything, but it still costs a CI round and a fixer session. The stock-cards `osc.in` noise (blocked #828 twice) and the arm64 HTTP error (#837) should get one root-cause task each in track Q, ahead of Q3's fillers. Facts first, and never a wider tolerance.

Everything else keeps its 0026 order. Heavy tasks under contract review (`P1-h-osc` #796, SC6) run one at a time when the Claude window is fresh, since they have no fallback engine for the review. Design rows waiting on the owner (S3, #771 parts 2–3) are collected into one planning run.

**Issue quality is part of the order.** Of seven open task issues sampled, four state allowed paths, one has "Done when" criteria and none lists the files to read first. Before a task gets `status/ready`, its issue should carry the fields the README's task template names (Allowed paths, Read first, Done when), with the paths as globs and "Done when" as commands a script can run. None of the first-wave issues carries `status/ready` yet, so labelling them is part of the same run. This is one bounded Fable or Opus run over the open issues (#844, #843, #796, #767, #794, #771, #760, #775, #790, #734), and it is the best use of the Fable allowance left this week after W0's issues are written.

## 6. What changes for the Architect

| Today | Proposed |
|---|---|
| Every run checks lanes B1–B5 and refreshes BUILDERS | Every run reads the exception digest and the `needs/architect` search. BUILDERS is history |
| A review needs an inbox row first, by docs PR | The label and the pinned head are the request; the Architect writes the row with its ruling |
| The lead wakes the Architect by message and briefs it | `tick.py` applies `architect-ready` by rule; the run reads state from GitHub. No briefing turn |
| Two Architect sessions could run unseen by each other | `architect-ready` is the lock; a run that finds it held by a newer run stops |

Review authority, independence, contract gates and "never loosen to pass" do not change. A Codex pre-review is advisory input to the Architect and never an approval.

## 7. Decisions for the owner

1. **Engine-neutral roles:** accept `docs/roles/LEAD.md` and `BUILDER.md` as the only role briefs, with `<engine>-lead` signing and the dispatcher claim replacing "one lead active at a time"? (SR12 says lead changes are the owner's; this is a standing answer to that.)
2. **Short builders:** retire the "keep working" continuation rule and the lanes for good, so a builder ends at push?
3. **Result format:** accept "handoff note plus script-appended verdict" as a Result?
4. **`lab/verdict` required** (the required list is the owner's, SR3), and auto-merge enabled by script for green `merge: lead` tasks?
5. **Review queue by label**, with inbox rows written at ruling time, and `architect-ready` applied by script rule?
6. **Track W first**, #843 and the promotion script before PROMO Random, and one issue-rewrite run?
7. **Agent identity:** create a machine account (or GitHub App) for the agents, so scripts trust only the owner's own login?
8. **Merging several green PRs:** turn on "require branches to be up to date", or have the script merge one at a time?
9. **The optional cheap engine:** try it on one light task, or leave it out?

**What would overturn this.** The ledger for the first ten merged PRs showing more than 10M cache-read tokens per PR all-in; more than one fixer round per PR on average (the local gate is not catching enough); or a Codex lead run that cannot act from the digest alone (the role file is not self-contained, and the two leads are not interchangeable yet).

Signed: claude (owner's research session), 2026-11-28
