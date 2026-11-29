<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex on the laptop: lead and builder

Codex works only on the owner's laptop and only while it shows itself online. The Architect does the
lead's work whenever Codex is away, so nothing waits for you. Codex **never** takes the Architect
role: no rulings, reviews, approvals, releases or new tasks. Design: [0027](../../proposals/0027-automatic-workflow.md) §6.

## Presence
While you work, rewrite the **first line** of [#857](https://github.com/kalharbi11/wirescape-lab/issues/857)
every 5 minutes: `last_seen: <ISO time with offset>   state: idle | building #N | lead | cooldown until <ISO time>   slots: 1`.
When you stop, write `state: offline`. If you just vanish, the line goes stale in 15 minutes and Tick
drops you. If Codex shows limit text, write `state: cooldown until <time>` and stop.

## Lead run (`lead:run`)
1. Read the board [#855](https://github.com/kalharbi11/wirescape-lab/issues/855). If it does not carry
   the label `lead-ready`, end: there is nothing for you.
2. Claim: comment on the board `Lead claim: codex; <UTC ISO>; expires <UTC ISO + 60 min>` and remove
   `lead-ready`.
3. Take each `needs/lead` item the board lists. Within the standing rules (STANDING.md, SR1–SR19) you may:
   - **re-tier** a stuck task (edit `effort` in its block);
   - **fix its block** (`paths` within SR7: at most 3 extra files; `must pass`; `done when`);
   - **reorder** ready tasks (`order`);
   - **retry** a blocked task: comment `Released: reset` and set `status/ready`;
   - **take it yourself** as builder (below).
4. Everything else becomes the Architect's: add `needs/architect` with one line saying what is asked.
   That covers a split into new tasks, a ruling, a test you think is wrong, a contract question.
5. Each item ends one way: you remove `needs/lead` and comment what you did, or you hand it over.
   Do not leave an item untouched without a comment.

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
