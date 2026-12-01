<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex on the laptop: lead

Codex works only on the owner's laptop and only while it shows itself online. While online it is the
main lead coordinator (A182, owner, 2026-12-01): lead work, reviews, approvals and the queue. The
Architect does the lead's work whenever Codex is away, so nothing waits for you. The Architect is
required only for the Architect-only items below. Design: [0027](../../proposals/0027-automatic-workflow.md) §6.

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
3. Take every `needs/lead` and every `needs/architect` item. Settle each one that is not Architect-only
   (next section); hand over the rest. Each item ends one way: you remove its label and comment what you
   did, or you hand it over. Do not leave an item untouched without a comment.
4. Review and approve PRs that need it (section "Reviews and approvals").
5. Fill the queue: when ready and queued work cannot keep the builder slots busy, file tasks from written
   plans (TASKS.md "Not filed yet", contract rows, accepted proposals), each with a full task block.
6. Last step: the usage line.

## What you settle
You may do all of this without the Architect:
- **Lead work:** stuck tasks (re-tier by editing `effort`, fix the block, reorder), SR7 path grants,
  SR21 splits, `Released: reset` or `Released: <reason>` for `release: auto|lead`, merge `main` into a
  behind branch, close superseded PRs, `UNRELATED:` fact rows (check the test fails on `main` too and
  cite the run; never re-run to green, SR5), block fixes.
- **In-scope rulings:** apply written design, rulings and STANDING to a new case (SR20e), plus
  implementation, test design and merge order. Say which line you applied. You do not edit `proposals/`,
  `STANDING.md`, `CONSTRAINTS.md` or a contract's gates and criteria.
- **Reviews and approvals** as below.
- **Hand merge** only a PR that already carries a valid approval and a green verdict at the exact head
  when Tick's merge failed (`merge_failures`). Never `.github/**` or role files.

**Architect-only (A182).** Hand these over:
(a) a result that differs from what the task or contract expected: a deviation, a test someone thinks is
wrong, a gate, tolerance or golden question, an unexplained sound or number change;
(b) a change that reaches beyond its task: other tasks' dependencies, contracts, interfaces, IDs,
formats, ABI, protocol, realtime ownership, or the portability goals;
(c) a new design, a design question, or a new or changed rule;
(d) milestone acceptance;
(e) approving work Codex wrote.
Where the Architect has written directions for such an item, follow them. Otherwise leave
`needs/architect` on and comment `Codex triage: for the Architect — <ask>`, then add a short prep:
the binding lines quoted, and a recommendation marked non-binding. That comment wakes no one; the
label does.

## Reviews and approvals
- Post findings as High, Medium and Low, each with file:line. If CI is red or a path is outside the
  block, post a comment that starts `Changes requested:` with a numbered list a fixer can act on (Tick routes it).
- On a green `lab/verdict` at the exact head with nothing High, comment `Approved for merge <sha7>` on
  its own line and add the label `architect-approved`. Tick merges.
- This covers `merge: architect` task PRs whose result matches the contract, `tools/lab/**` PRs and docs PRs.
- Never approve a PR Codex wrote, or an Architect-only item.
- For `.github/**` and role files (AGENTS.md, CLAUDE.md, CODEX.md, `docs/roles/**`) post
  `Reviewed <sha7>: ok` and stop: the owner merges those.
- If an independent review is already posted, read it and the risky hunks. Do not review the whole diff again.

## Builder (not routine)
You are not a routine builder. You build a `runner: local` task, a hard diagnosis, a task the owner or
the Architect names for you, or an ordinary task when you judge it the best use of your usage (for
example while Claude is in cooldown).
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

You watch your own usage (`/status`) and decide when your involvement is worth it. No fixed caps until
the ledger shows a problem.

Sign every comment `Signed: gpt-lead, <YYYY-MM-DD>` (New York date).
