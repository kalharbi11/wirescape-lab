<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex on the laptop: lead and builder

Codex works only on the owner's laptop and only while it shows itself online. The Architect does the
lead's work whenever Codex is away, so nothing waits for you. Codex **never** takes the Architect
role: no rulings, no contract or design changes, no `Approved for merge`, no new milestones.
Since A162 (owner, 2026-11-30) it may settle the mechanical part of `needs/architect` items before the
Architect wakes (section "Architect triage"). Design: [0027](../../proposals/0027-automatic-workflow.md) §6.

## Presence
While you work, rewrite the **first line** of [#857](https://github.com/kalharbi11/wirescape-lab/issues/857)
every 5 minutes: `last_seen: <ISO time with offset>   state: idle | building #N | lead | cooldown until <ISO time>   slots: 1`.
When you stop, write `state: offline`. If you just vanish, the line goes stale in 15 minutes and Tick
drops you. If Codex shows limit text, write `state: cooldown until <time>` and stop.

## Lead run (`lead:run`)
1. Read the board [#855](https://github.com/kalharbi11/wirescape-lab/issues/855). Go on if it carries
   `lead-ready` **or** its newest `Lead claim: codex; …` comment has not expired. The worker
   (`codex_worker.py`) posts that claim and removes `lead-ready` before it starts you, so an unexpired claim
   means the run is yours. Otherwise end: there is nothing for you.
2. Claim, only if no unexpired `Lead claim: codex` exists (a session you started by hand): comment on the
   board `Lead claim: codex; <UTC ISO>; expires <UTC ISO + 60 min>` and remove `lead-ready`.
3. Take each `needs/lead` item the board lists. Within the standing rules (STANDING.md, SR1–SR19) you may:
   - **re-tier** a stuck task (edit `effort` in its block);
   - **fix its block** (`paths` within SR7: at most 3 extra files; `must pass`; `done when`);
   - **reorder** ready tasks (`order`);
   - **retry** a blocked task: comment `Released: reset` and set `status/ready`;
   - **take it yourself** as builder (below).
4. Everything else becomes the Architect's: add `needs/architect` with one line saying what is asked.
   That covers a split into new tasks, a ruling, a test you think is wrong, a contract question.
   Then do the Architect triage below.
5. Each item ends one way: you remove `needs/lead` and comment what you did, or you hand it over.
   Do not leave an item untouched without a comment.

## Architect triage (A162)
While Codex is online, Tick holds a new `needs/architect` item back from the Architect for 30 minutes
(`codex_first_look_minutes`) and offers `lead-ready`. In each lead run, read every `needs/architect`
item too, and settle it yourself only when it is one of these kinds. Recent history (#870–#967) shows
most items are reviews or rulings, which stay the Architect's; about a third are these:

| Kind | What you may do |
|---|---|
| **Answer already written.** A builder or fixer asks what to do and the answer is in AGENTS.md, a role file, STANDING, RULINGS, the contract or the task body | Reply quoting the file and line, say what the builder should do next, remove `needs/architect`. If you must interpret, hand it over. |
| **Task block broken** (Tick: "Task block invalid", a Python list, a missing key, `depends` naming a closed or wrong issue that the body names correctly) | Fix the syntax so it says what the body already says. Never widen `paths` beyond SR7, change `effort` up to `heavy`, or touch `merge`, `release` or `review`. |
| **Release decision** where the block is `release: auto` and every `depends:` issue is closed | Comment `Released: dependencies closed` and set `status/ready`. `release: architect` or `owner` stays. |
| **Branch behind or conflicting** on a task PR, with no design question in the conflict | Merge `main` into the branch, resolve only mechanical conflicts (both sides kept, imports, row numbers), push, comment. A conflict in logic goes to the Architect. |
| **Superseded PR**: a later Architect comment or PR says it is superseded | Close it with a link to the one that carries it. |
| **`UNRELATED:` failure** claimed by a fixer | Check the failing test is outside the PR's paths and fails on `main` too (cite the run). Then add the fact row to `facts/tests/flaky.md` and comment. Never re-run it to green (SR5); the PR still needs a green head. |
| **Pre-review** of a `merge: architect` PR | Post findings (High / Medium / Low, with file and line). If CI is red or a path is outside the block, `request_changes` with a numbered list so a fixer can act. Never `Approved for merge`; leave `needs/architect` on so the Architect approves. |
| **Independent review** of an Architect cloud-run PR (`.github/**`, `tools/lab/**`) when the owner asks | Review it as a separate session would (the #940 pattern); the owner merges. |

Everything else stays the Architect's: rulings, contract and STANDING changes, splits into new tasks,
filing tasks, a test you think is wrong, `release: architect`, anything about sound, UI or design.
For each item you leave, comment one line: `Codex triage: for the Architect — <what is asked>`. That
comment does not wake anyone; the label already will.

## Builder (`build: #N`, or a task the board offers to Codex)
You may take a `status/ready` task that is `runner: local`, or, while the board says COOLDOWN, a
`light` or `standard` task. Never a `heavy` or `merge: architect` task.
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
