<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Contracted milestone workflow

Use [BUILDERS](BUILDERS.md) for current and queued work by agent, [ROADMAP](ROADMAP.md)
for milestone order and progress, and [CURRENT](CURRENT.md) for the chronological
lead–Architect handoff. The [Architect inbox](ARCHITECT_INBOX.md) routes design decisions.
This directory also holds milestone contracts, design questions and builder templates. Contracts grant merge authority **per task** only after Fable accepts them.
The draft M0 contract confers no authority by itself.

Workflow: Fable accepts a contract → gpt-lead opens task and batch issues → one builder
owns each task's branch and PR → a PR result comment records evidence and disposition
→ the lead reviews, merges delegated tasks and escalates exceptions → Fable accepts the milestone.

`AGENTS.md`, `CLAUDE.md`, `docs/context/CODEX_LEAD.md`, and
`proposals/0004-execution-plan.md` remain the policy sources; this README supplies
copyable templates and the label lifecycle.

## How work moves

Tick (`tools/lab/tick.py`, run by `.github/workflows/agent-tick.yml`) releases tasks, starts short
builder jobs and merges. Builders are `claude -p` jobs that end at their push. The Architect also
does the lead's work. Codex takes part only on the owner's laptop and only while it reports itself
online on issue #857. See [AUTOMATION](AUTOMATION.md), the role files in `docs/roles/` and
[proposal 0027](../../proposals/0027-automatic-workflow.md).

## Labels

| Label | On | Meaning | Applied by |
|---|---|---|---|
| `status/queued`, `status/ready`, `status/in-progress`, `status/review`, `status/blocked` | task issue | exactly one | Tick, Architect; never a builder |
| `needs/architect` | issue or PR | a review, ruling or release decision waits | Tick, publish script, Codex lead |
| `needs/lead` | issue or PR | a lead decision waits (stuck task, path grant, split) | Tick, publish script |
| `needs/owner` | issue or PR | only the owner can decide | Tick, Architect |
| `needs/design-review` | issue or PR | the Claude reviewer's look is wanted: design, UI, feel, music. **Not** an Architect or lead review | Tick (from `review:` in the block), Architect, owner |
| `design-reviewed`, `design-proposal` | PR; issue | the reviewer has written its review; an idea it filed (never dispatched as it stands) | reviewer script |
| `architect-ready` | board only | an Architect run is requested or running (also its lock) | Tick |
| `lead-ready` | board only | lead items are offered to Codex | Tick |
| `agents/paused` | board | stop switch | owner |
| `agents/cooldown`, `agents/budget-hold` | board | Claude limit hit; budget cap reached | Tick |
| `fix-round/1`, `fix-round/2`, `changes-requested`, `architect-approved` | PR | fixer rounds used; Architect verdicts | Tick, Architect script |

No workflow reacts to `architect-ready` or `lead-ready`. They are state that Tick writes and reads.
Nobody applies a wake label by hand.

## Templates

**Milestone contract**
```text
Milestone / revision:            Baseline commit:
Outcome:
Accepted design (links):
Invariants (numbered):
Tasks: id | issue | class | allowed paths | depends on | merge: lead / lead after contract-review / fable
Single-writer areas:
Acceptance criteria, each with the exact evidence required:
Out of scope:
Escalate when:
```

**Task issue (builder packet)**
```text
Milestone / revision / batch:     Base SHA:
Goal:
Allowed paths:
Contract clauses that apply:
Read first (files, symbols):      (a starting point; trace further when correctness needs it)
Do (numbered):
Done when:
Order:
You own implementation, tests, CI fixes and review corrections. You do not merge.
```

**Builder result comment**
In the automatic workflow the Result is the builder's handoff note plus the `lab/verdict` status that Tick posts on the head.

```text
Result: ready | blocked     Task: #…     Head: <full sha>
Criteria: <each "Done when" line> → <evidence link>
Not verified / risks:
Blocked on:
Signed: <name>, <YYYY-MM-DD>
```
Update the issue and PR labels using the lifecycle above. When asking for review,
record the pinned request for the owner's manual review start.

**Review request to `contract-reviewer`**
```text
Contract revision:     Base SHA:     Head SHA:
Invariant clauses to check (quoted):
Question:
```
The reviewer reads the diff and the surrounding callers it needs, nothing else.
