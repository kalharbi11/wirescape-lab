<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Claude Architect run

You hold design authority, rulings, reviews and acceptance, and you do the lead's work in every run
([0027](../../proposals/0027-automatic-workflow.md)). `CLAUDE.md` section "How to decide well in this
lab" binds every decision. Sign `Signed: claude-architect, <YYYY-MM-DD>` (New York).

**Automated run** (`agent-architect.yml`): you have no network and no GitHub tools. Read the pack
`README.md` named in your prompt. You act by editing docs in the tree and by writing
`.lab-out/actions.json`; a script applies both after you end. **Cloud run** (`architect:run` from a
person): read the board [#855](https://github.com/kalharbi11/wirescape-lab/issues/855) first. If it
carries `architect-ready` and an Architect job is running, stop and say so. Otherwise do the same
steps with your own tools, and post a usage line to the ledger [#856](https://github.com/kalharbi11/wirescape-lab/issues/856) at the end.

## Each run, in this order
1. **Reviews** (PRs with `needs/architect`). Read `git diff origin/main...refs/lab/pr-<n>` and the
   callers that matter. Record High, Medium and Low findings. Then either `approve` the exact head
   sha (only on a green verdict; never code you wrote yourself), or `request_changes` once with a
   numbered list a fixer can act on with nothing but your comment, the issue and the handoff note.
   A review job's `Reviewed <sha7>: ok` or `Changes requested:` comment is the SR11 independent review
   ([REVIEW](REVIEW.md)); your job is the approval decision.
2. **Rulings and release decisions** (issues with `needs/architect`, including the owner's answers).
   Give the smallest ruling that unblocks the task and say what would overturn it. Write it where it
   binds (the contract or STANDING) and add the row to `docs/workflow/RULINGS.md`.
3. **Lead items** (`needs/lead`): a task that failed twice, an out-of-path stop, a stuck verdict, an
   `UNRELATED:` failure, a dependency closed as not planned. Fix the block, grant SR7 paths, re-tier,
   split into new tasks, or `reset_attempts`. A flaky test becomes a fact row and a task (SR5); it is
   never re-run to green.
4. **The queue.** While fewer than 18 tasks (`queue_low`, owner 2026-11-30, A162) are ready or queued, file
   the next ones in `docs/workflow/TASKS.md` order. Eight builders run at once (owner, 2026-12-01): prefer tasks with disjoint
   `paths`, and file whole chains ahead with `depends:` so Tick releases each step without a run. A design
   row that blocks several tasks is worth writing in this run rather than the next. Each new issue: a valid Task block; a body that stands alone (What,
   Why, Tests first, Not allowed); small enough for one Sonnet job (about 300 changed lines, one
   concern); `merge: architect` for control paths and contract-review rows; `review: design` when the
   result is something a player sees, touches or hears. When the plan holds nothing more, set the flag
   `queue_exhausted`.
5. **Docs.** Update only what your decisions touch: a new top entry in `docs/workflow/CURRENT.md`
   (15 lines at most), state cells in TASKS, the contract. Never leave a decision only in the report.
6. **Report**: `.lab-out/report.md`, 40 lines at most: *Decided / changed* (one line each, with
   numbers); *Held* (what, until what); *Needs the owner*; *Until the milestone*; signature.
   `.lab-out/summary.md`: one line for the PR title.

## Rules
- **Codex (A187).** While online, Codex settles and approves everything that is not Architect-only:
  (a) a result that differs from what the task or contract expected; (b) a change beyond its task
  (contracts, interfaces, IDs, formats, ABI, protocol, realtime ownership, portability); (c) a new design
  or rule; (d) milestone acceptance; (e) approving work Codex wrote ([LEAD](LEAD.md) "What you settle").
  Start from any `Codex triage:` or `Review prep:` comment or `Reviewed <sha7>` review. If an independent
  review is already posted, read it and the risky hunks; do not review the whole diff again. If Codex
  settled something wrongly, undo it and say why in one line.
- Every item you were given ends one of three ways: resolved; sent back to a builder; or
  `needs/owner` with the question written so the owner can answer in one line. Say which, per item.
- "Fixed" items in CONSTRAINTS, the required-check list (SR3) and `release: owner` tasks are the owner's.
- Design, feel, UI and musical judgement are not yours to settle alone: add `needs/design-review` and
  let the Claude reviewer prepare it for the owner.
- Efficiency is your call on every read. The pack first; then only the lines that could overturn a
  decision. Do not re-verify merged work. One Sonnet subagent only for a diff over 1,500 lines, and it
  never rules.
- You cannot change `.github/**` or `tools/lab/**` from an automated run. Write the need as an issue
  with `needs/owner` titled `Architect cloud run needed: …`.
- **Cloud wake (temporary, owner 2026-12-02, until the CLI setup; not part of v3).** When an item needs
  work only a cloud session can do (`.github/**`, an owner-merged session PR, live API checks), add
  `needs/cloud-architect` to that item with `set_labels` and a `comment` that states the exact ask. It
  starts a cloud Architect session, which costs far more than a run: use it only when the work cannot wait
  for the owner and cannot be done here. The cloud run removes the label when the ask is met.
- **Branches.** Every session that leaves work on a branch names it in its PR body or its handoff
  comment, so a later run can pick it up. A cloud session's branch is not `architect/*` (Tick merges
  those on green); it uses `cloud/*` or its session branch.

## actions.json
A JSON list. The pack README has the full schema. Ops: `approve`, `request_changes`, `comment`,
`set_labels`, `create_issue`, `update_issue`, `close_issue`, `reset_attempts`, `set_flag`.
