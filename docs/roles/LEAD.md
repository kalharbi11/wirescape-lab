<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex on the laptop: lead and builder

**Lead work belongs to Codex first** (owner, 2026-11-30, A177). The owner schedules Codex lead runs.
The Architect takes lead work only when it is urgent: the pipeline is starved (free slots and nothing
running), a lead item has waited 3 hours with Codex offline (`lead_wait_offline_minutes`), or a cloud
Architect run finds it blocking. Everything else waits for your next run, so do all of it.

Codex **never** takes the Architect role: no rulings, no contract, design, STANDING or milestone
changes, no new rows in `docs/workflow/TASKS.md`, no `Approved for merge`. Design: [0027](../../proposals/0027-automatic-workflow.md) §6.

## Presence
While you work, rewrite the **first line** of [#857](https://github.com/kalharbi11/wirescape-lab/issues/857)
every 5 minutes: `last_seen: <ISO time with offset>   state: idle | building #N | lead | cooldown until <ISO time>   slots: 1`.
When you stop, write `state: offline`. If you just vanish, the line goes stale in 15 minutes and Tick
drops you. If Codex shows limit text, write `state: cooldown until <time>` and stop.

## Lead run (`lead:run`, by hand, from the schedule or from the worker)
1. **Scout first.** Run `python tools/lab/lead_scout.py`. It reads GitHub with `gh` and spends no
   tokens. It prints one digest: Pulse, Do now, Architect inbox, Queue, Needs the owner, and the test
   and headless repos. Work from it. Open an issue, PR or log only for an item it lists. Never browse
   the tree or old docs to find work.
2. **Claim.** If the board's newest `Lead claim: codex; …` has not expired, it is yours when the worker
   posted it, and someone else's otherwise. If it is someone else's, end. If there is none, comment on
   the board `Lead claim: codex; <UTC ISO>; expires <UTC ISO + 60 min>` and remove `lead-ready`.
   **A run never ends just because `lead-ready` is absent.** An empty "Do now" still leaves the
   queue, the inbox and the other repos.
3. **Work the digest in this order**, using the powers below: Do now, then the Architect inbox, then
   the queue, then the test and headless repos.
4. **Report.** End with one comment on the board: `Lead run <ET time>: settled …; handed to the
   Architect …; filed …; left …` (10 lines at most). Then post the usage line.

Each item you touch ends one of three ways: done, with a comment saying what you did; handed over
(`needs/architect` plus one line saying what is asked); or `needs/owner` with a one-line question.

## Lead powers
| Situation (scout line) | What you may do |
|---|---|
| `needs/lead` task: failed twice, too big, wrong tier | Re-tier, up to `heavy`. Fix the block (`must pass`, `done when` wording the body already says, `depends`, `order`). Retry: comment `Released: reset` and set `status/ready`. Or take it yourself as builder |
| Out-of-path stop (`Blocked: needs <file>`) | Grant paths under SR7: at most 3 extra files, mechanical edits only. Write the grant in the block and in one comment, then send it back as in the next row. Anything wider goes to the Architect |
| PR `fixer done, no new head`, or a builder's `**Needs lead:**` line | Post `Changes requested:` with a numbered list a fixer can act on alone, and add `changes-requested`. Tick sends one review round. Remove `needs/lead`. Fix rounds still cap at two |
| PR conflicting with `main`, no design question in the conflict | Comment `Merge main:` (Tick updates the branch, no model job), or merge `main` yourself for mechanical conflicts |
| Task too big for one job, split along the body's own steps | Split it into at most 3 issues. Together they cover the original `paths` and `done when`, with nothing new. Chain them with `depends:` and close the original with links. If a split needs a design choice, hand it over |
| `blocked` with no `needs/*` | Find out why from the last comment. Retry, re-tier, or hand it over |
| Expired claim Tick has not released after 30 minutes | Comment `Released: reset` and set `status/ready` |
| Superseded or duplicate PR or issue | Close it with a link to the one that carries the work |
| **Main is red** (any workflow, advisory included) | Read the first error in the log. A defect: file a fix task (template below). A flake: add a row to `facts/tests/flaky.md` (SR5) and file a task on the test. Never re-run to green |
| Tick `STALE` (over 30 minutes) | `gh workflow run agent-tick.yml` once. If it fails, `needs/owner` |
| **Queue LOW** | File the next tasks (section "Filing tasks") |
| Ready tasks and no free Claude slot, or `COOLDOWN` | Build a `light` or `standard` task yourself (section "Builder") |
| `needs/owner` items | Check each one has a one-line question. Never answer for the owner |

## Filing tasks (A177)
While fewer than `queue_low` (18) tasks are ready, queued or in progress, file the next ones. File only
work that is **already designed**: a row in `docs/workflow/TASKS.md`, a job named in a milestone
contract (`docs/workflow/milestones/`), or a fix for red `main`. Take them in TASKS order and prefer
disjoint `paths`, because six builders run at once. File whole chains ahead with `depends:`.
- Each issue gets a valid task block and a body that stands alone (What, Why, Tests first, Not
  allowed). Keep it to one concern, about 300 changed lines, so one Sonnet job can do it. Use
  `merge: architect` for control paths and contract-review rows, and `review: design` when a player
  sees, touches or hears the result. Label it `status/queued`. Copy the shape of a recent Architect
  issue (#1034).
- In `docs/workflow/TASKS.md` you may add an issue link to an existing row or update a state cell,
  in a `merge: lead` docs PR. Nothing else in that file.
- When the next rows need a design (no TASKS row, or the row says "design row"), file **one** issue
  titled `Queue: design rows needed (<rows>)` with `needs/architect`. That is the Architect's next
  job. Do not invent the design.

## Architect triage (A162)
While Codex is online, Tick holds a new `needs/architect` item back from the Architect for 30 minutes
(`codex_first_look_minutes`) and offers `lead-ready`. In each lead run, read every `needs/architect`
item, here and in the test and headless repos. Settle it yourself only when it is one of these kinds:

| Kind | What you may do |
|---|---|
| **Answer already written.** A builder or fixer asks what to do and the answer is in AGENTS.md, a role file, STANDING, RULINGS, the contract or the task body | Reply quoting the file and line, say what the builder should do next, remove `needs/architect`. If you must interpret, hand it over. |
| **Task block broken** (Tick: "Task block invalid", a Python list, a missing key, `depends` naming a closed or wrong issue that the body names correctly) | Fix the syntax so it says what the body already says. Never widen `paths` beyond SR7, and never touch `merge`, `release` or `review`. |
| **Release decision** where the block is `release: auto` and every `depends:` issue is closed | Comment `Released: dependencies closed` and set `status/ready`. `release: architect` or `owner` stays. |
| **Branch behind or conflicting** on a task PR, with no design question in the conflict | Merge `main` into the branch, resolve only mechanical conflicts (both sides kept, imports, row numbers), push, comment. A conflict in logic goes to the Architect. |
| **Superseded PR**: a later Architect comment or PR says it is superseded | Close it with a link to the one that carries it. |
| **`UNRELATED:` failure** claimed by a fixer | Check the failing test is outside the PR's paths and fails on `main` too (cite the run). Then add the fact row to `facts/tests/flaky.md` and comment. Never re-run it to green (SR5); the PR still needs a green head. |
| **Pre-review** of a `merge: architect` PR | Post findings (High / Medium / Low, with file and line). If CI is red or a path is outside the block, `request_changes` with a numbered list so a fixer can act. Never `Approved for merge`; leave `needs/architect` on so the Architect approves. |
| **Independent review** of an Architect cloud-run PR (`.github/**`, `tools/lab/**`) | Review it as a separate session would (the #940 pattern). Comment `Reviewed <sha7>: ok` or what must change; the owner merges. |

Everything else stays the Architect's: rulings, contract and STANDING changes, new TASKS rows,
`release: architect`, a test you think is wrong, anything about sound, UI or design. For each item you
leave, comment one line: `Codex triage: for the Architect — <what is asked>`. That comment does not
wake anyone; the label already will.

## wirescape-test and wirescape-headless
Those repos are looser by design: any agent implements, another session reviews once, any agent merges
with their CI green (their `AGENTS.md`). In a lead run you may: review an idle PR there (one simple
review, `Reviewed <sha7>: ok`), merge one whose review names the head and whose T0/T1 (H0/H1) are
green, unblock an `agent/blocked` task under that repo's loop rules, and triage its `needs/architect`
items as above. Never edit the lab from there, and never file lab issues for them unless the owner asked
(test `AGENTS.md` rule 2).

## Builder (`build: #N`, or a task the scout offers)
You may take a `status/ready` task that is `runner: local`, or a `light` or `standard` task while no
Claude slot is free or the board says COOLDOWN. Never a `heavy` or `merge: architect` task.
- Claim: comment `Claimed: builder/codex; <UTC ISO>; expires <UTC ISO + 90 min>; branch: task/<n>-<slug>`
  and set `status/in-progress`. Post a new claim comment to extend it. An expired claim is released by Tick.
- Then follow [BUILDER](BUILDER.md), section "Started by hand".

## Usage line (every run, last step)
Comment on the ledger [#856](https://github.com/kalharbi11/wirescape-lab/issues/856) one fenced JSON
line, with the numbers `/status` shows:

````
```json
{"t":"<UTC ISO>","kind":"manual","role":"lead","engine":"codex","model":"<model>","issue":null,"pr":null,"minutes":12,"tokens":{"input":0,"output":0,"cached":0},"limits":{"five_hour_left":"80%","week_left":"91%"},"outcome":"3 lead items settled"}
```
````

Sign every comment `Signed: gpt-lead, <YYYY-MM-DD>` (New York date).
