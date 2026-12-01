<!-- SPDX-License-Identifier: GPL-3.0-only -->
> **Archived 2026-12-01.** Historical record. Not instructions; nothing here binds an agent.
# Claude-only trial workflow (owner, 2026-11-28)

**History (2026-11-28, proposal 0027).** Lanes, standing chats and the Claude trial are retired.
Current rules: `docs/workflow/AUTOMATION.md` and `docs/roles/`.

A **trial**. It runs only when the owner starts it, and it uses Claude cloud sessions only.
It replaces nothing: the lanes in [BUILDERS](BUILDERS.md), the bundle rules in [TASKS](../../workflow/TASKS.md),
`gpt-lead`, the [inbox](ARCHITECT_INBOX.md), the contracts, the gates and the SR rules all stay as they are.
When the trial ends, the lab returns to whatever CURRENT says.

**Planning is not part of this file.** The Architect or `claude-planner` sets the bundle order and
releases in [TASKS](../../workflow/TASKS.md) before the owner starts the coordinator. The coordinator runs that plan
and does not invent bundles.

## Roles
| Role | Name / signs | Session | Lives | Authority |
|---|---|---|---|---|
| Coordinator | `claude-lead` | one cloud session, started by the owner | the whole trial | Same as `gpt-lead` ([lead brief](../context/CODEX_LEAD.md)). Starts and rotates builders, wakes the Architect, merges `lead` tasks, watches the trial and tunes it (see Liberty) |
| Builder slot 1–3 | `claude-builder1` … `claude-builder3` | a new cloud session per bundle, started by the coordinator with the model in the TASKS "Model" column (when the next task's model differs, rotate at the task boundary) | one bundle, or until rotated | The builder rules in [AGENTS](../../../AGENTS.md) and TASKS rules 1–6 as quoted in the issue. Builders do not merge |
| Architect quick run | `claude-architect` | a new cloud session per wake, started by the coordinator or the owner | one run | All Architect authority in [CLAUDE.md](../../../CLAUDE.md). It merges what it approved and anything else it can merge within the contracts |

`gpt-lead` keeps its role. Only one lead is *active* at a time, and during the trial that lead is `claude-lead`.
The retired labels `agent/claude-builder1..3` mark the slots again for this trial.

## Where state lives
- **Plan (order, releases, gates):** [TASKS](../../workflow/TASKS.md). The Architect owns it.
- **Live board:** one GitHub issue titled `Claude trial board`. Its **body** holds the table below and the
  coordinator edits it in place, so no PR is needed. Its **comments** are the ledger: one line per
  decision, start, merge, rotation or tuning change. The coordinator opens it at the start of the trial
  and pins its number at the top of its body.
- **Rulings and reviews:** the usual places (inbox, QUESTIONS, the PR, the contract). Never only in a chat.

Board body:
```
Coordinator: <session_id>   Heartbeat: <trigger id, cadence>   Trial: running | paused | ended
| Slot | Bundle / task | Issue | PR | Head | Session | State | Since (ET) |
State: working | waiting-ci | waiting-review | blocked | rotating | idle | free
Architect: last run <time, session>, next wake reason
Owner review: <PRs labelled owner-reviews, merged, not yet seen by the owner>
Owner decides: <design rows waiting for the owner>
Tunables in force: <only those changed from the defaults below>
```

## Labels (existing)
`agent/claude-builder<N>` marks the slot on the issue and PR. `status/in-progress` → `status/review`
(Result posted) → `review-required` + `needs/architect` + an inbox row, for review tasks → merged
(`status/done`). Use `status/blocked` for blocked work. `architect-ready` goes on **one** linked issue when the
coordinator wakes the Architect for a batch. The Architect clears it at the end of the run.

## Loop
0. **First start.** Wave 1's first tasks are already released, so the coordinator fills the slots at once and does
   not wake the Architect to start. The first wake is the first review batch, a free slot with nothing released
   (step 2), or a blocker. The coordinator's first docs PR sets CURRENT's "Active lead" to
   `claude-lead (trial, board #N)`; the End step restores it.
1. **Fill slots.** Keep up to 3 builders *working*, at most one per track (TASKS). A slot is free when its builder is idle or ended.
   A builder that is only waiting on review or a long gate does not hold a slot, but no more than
   5 builder sessions may be alive at once. Start the next released bundle in the Waves order of TASKS, then table order, provided
   its gate is met on current `main` and its paths overlap no live bundle's paths (SR16).
2. **A free slot with nothing released, or a blocker.** Wake an Architect quick run with the reason. The
   Architect always prepares work for free slots (see "Every Architect wake" below), so a free slot is never
   left empty for long.
3. **Ready reviews.** When a builder reports a review-ready Result, wait up to 45 min for more reviews to
   batch, then wake one Architect quick run for all of them. A `now` row skips the wait.
4. **Lead merges.** For `merge: lead` tasks with an exact-head green Result, the coordinator merges or
   turns on auto-merge.
5. **Health.** On an event, check only the slot it names. On a heartbeat, check session status for every
   slot, and PR heads and CI only for a session that failed or stalled. Fix stalls (see Usage limits) and
   rotate long sessions.
   - **Owner labels (0026 §15).** An `owner-reviews` PR merges as usual and goes on the board's "Owner
     review" list. An `owner-decides` task is not started: the track takes its next task.
6. **End. The trial keeps going while any agent has work or waits for something:** a builder working,
   CI or a review pending, a correction round, or released work for a free slot. A wake that finds no work
   while agents are busy changes nothing; the trial continues. The trial ends only when (a) the owner says
   stop, or (b) every slot is free, nothing is in flight, **and** an Architect wake has looked for new work
   (step 2) and found nothing it can release, file or unblock: everything left waits for the owner
   (`owner-decides`, owner tests) or is parked. Then delete the heartbeat and any other scheduled tasks,
   archive finished sessions, post a final ledger comment (what merged, what is held, problems, suggested
   tunable changes; and per merged PR: sessions used, rotations, correction rounds, Architect wakes,
   model) and set the board to `Trial: ended`.

## Every Architect wake
Whatever the reason for the wake, the Architect quick run also:
1. **Checks progress** of every slot on the board: PR head, exact-head CI, latest Result or handoff. A stalled
   or stuck task gets a specific next step on its PR.
2. **Unlocks:** releases any task whose gate is now met on current `main` (dependency merged, ruling given).
3. **Prepares the next work:** for each free slot, and for each slot whose bundle is near its last task, it
   files the next "To file" tasks as self-contained issues (0026 §11 item 2) or the next bundle from the
   plan, so a builder always has something to claim. If the plan has nothing left in a track, it files the
   next item from the fillers or parked lists that 0026 already rules eligible, or a design row. It does not
   invent work outside the accepted plans.
4. Updates TASKS and the board's "Architect" line in its one docs PR, then messages the coordinator.

## Messages (send_message, one line each)
- Builder → coordinator: `<slot> <task> #<PR> <event> <sha7> <note>`. Events: `started`, `result-ready`,
  `blocked: <why>`, `merged`, `rotate`, `done`.
- Architect → coordinator: `architect done: approved/merged <list>; released/filed <list>; held <list>; TASKS changed <yes/no>`.
- Coordinator → anyone: a short instruction. Details stay on GitHub, not in the message.

## Rotating long sessions
A builder writes a handoff (template in AGENTS) as a comment on its PR, sends `rotate` and stops when any of these happen:
its chat has been compacted or summarized once, its PR has had 3 correction rounds, or a task merged and
the next task in the bundle needs a fresh read. The coordinator archives that session and starts a new one
in the same slot with the same bundle and branch. The new session reads only the handoff and the PR.
The coordinator can also rotate a builder it sees going in circles.
The coordinator rotates itself the same way: when its own chat has been compacted once, it posts a
ledger handoff, starts a new coordinator session with the coordinator prompt, updates the board's
`Coordinator:` and moves the heartbeat to the new session.

## Usage limits
No agent can read the remaining quota. Only the owner can, with `/usage`. Every session shares the
same quota. What an agent can see is a failed turn (`status_bucket: failed`) or `rate_limit_event`
in `list_events`.
- **Heartbeat:** a recurring scheduled task that fires into the coordinator session every 120 min. On each
  heartbeat the coordinator lists the trial's child sessions. Any that failed or stopped mid-task get
  `continue from your PR state`. Any that are idle with nothing to do are archived.
- When a limit is hit, every session stalls, the heartbeat included. The first heartbeat that works after
  the reset resumes the trial. Nobody polls in the meantime.
- Builders never wait on CI inside a turn. They call `subscribe_pr_activity` on their PR, end the turn
  and wake on the event. A builder acts only on finished exact-head checks, a review or correction
  comment, or a coordinator message. On any other event it ends the turn at once.
- Sonnet subagents (`Agent`, model `sonnet`) do the token-heavy reading: CI logs, file scouting,
  inventories and mechanical edits. Each gets one output, a line limit and its sources. Opus verifies what
  matters and decides.

## Liberty (owner, 2026-11-28)
The coordinator watches the trial itself. When something misfires, fails to trigger or wastes usage,
it may change the following without asking:
- the tunables below, including dropping to 2 slots or slowing the heartbeat;
- its own scheduled tasks: add, change or delete them, and cut back wakes when there are too many;
- the prompts and wording in this file, by a lead docs PR with auto-merge, with one ledger line per change.

It may **not**:
- change contracts, gates, SR rules, review conditions or "Fixed" constraints;
- plan new bundles or reorder TASKS (that belongs to the Architect);
- loosen a test to pass;
- remove the old workflows.

| Tunable | Default |
|---|---|
| Working builder slots | 3 |
| Max live builder sessions | 5 |
| Heartbeat | 120 min |
| Review batch wait | 45 min |
| Architect wakes | at most 1 every 60 min, unless a row is `now` or a slot is free with nothing released. A wake that finds no work does not end the trial while agents are busy (Loop step 6) |
| Rotation | 1 compaction, or 3 correction rounds, or a task boundary |
| Models | coordinator: as the owner starts it; builders: the TASKS "Model" column (one failed correction round on Sonnet moves the task to Opus); Architect: Opus; helpers: Sonnet |
| Effort | coordinator: medium; builders and Architect: unset (the session default) unless the owner sets one here |

## Prompts
The coordinator pastes these as the `prompt` of `create_session` with `source_url`
`https://github.com/kalharbi11/wirescape-lab` and the task's `model`, and fills in the `<…>` parts.
For builders it also sets `outcome_branch` to the task branch.
The coordinator session needs both `kalharbi11/wirescape-lab` and `kalharbi11/wirescape-test` attached (W1 runs there). For a **W** bundle, `source_url` is `https://github.com/kalharbi11/wirescape-test`: the builder follows that
repo's AGENTS.md and TASKS.md, and the coordinator gives the `Reviewed <sha7>: ok` review and merges. W counts as a track. The child reads this file for everything else.

**Coordinator** (the owner types it in a new session):
```
claude lead: run — Claude trial. Follow docs/workflow/CLAUDE_TRIAL.md as claude-lead (coordinator).
Open or resume the "Claude trial board" issue, create the heartbeat, then run the loop on the plan in TASKS.md.
```

**Builder:**
```
claude-builder<N> — Claude trial builder. Read docs/workflow/CLAUDE_TRIAL.md (Builder parts), the Rules in
AGENTS.md, and task #<issue> (it is self-contained). Bundle <X>, branch task/<issue>-<slug>. Coordinator session: <id>.
<"New bundle: claim it." | "Rotation: continue from the handoff on PR #<n>.">
Test first, then the fix. Subscribe to your PR's activity, and end your turn while CI runs. Use Sonnet subagents for logs and scouting.
Post the signed Result and message the coordinator at each event. Rotate per the trial rules. Never merge.
```

**Architect quick run:**
```
architect:run — Claude trial quick run, woken by claude-lead (session <id>) for: <reasons, PRs, rows>.
Follow the Architect run protocol in CLAUDE.md, starting low, but skip its B1–B5 queue refresh (the board
replaces it). Read the "Claude trial board" issue, the inbox Open rows and the named PRs. Do the pinned reviews and merge what you approve or what can be merged.
Then do the "Every Architect wake" steps: check every slot's progress, release what is unlocked, and file
the next tasks so every free slot has work. One docs PR with auto-merge, then message
the coordinator one line and stop.
```

Signed: claude (owner's setup session), 2026-11-28

Reviewed and approved with the changes of [0026](../../../proposals/0026-post-ob1-replan.md) §11 and §15 applied.
Signed: claude-planner, 2026-11-28

Revised (owner, 2026-11-28): the trial continues while agents have work or wait; every Architect wake checks progress, unlocks and prepares the next tasks.
Signed: claude-architect, 2026-11-28
