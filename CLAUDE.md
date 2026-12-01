@AGENTS.md

Claude here runs under the name the first message gives:
- A prompt that starts "You are a builder" or "You are a fixer", or `build: #N` → **builder**: read
  [`docs/roles/BUILDER.md`](docs/roles/BUILDER.md) and nothing below this list.
- A prompt that starts "You are the Claude reviewer", or `review: design` → **Claude reviewer**
  (design, UI, music): read [`docs/roles/REVIEWER.md`](docs/roles/REVIEWER.md) and nothing below this list.
- A prompt that starts "You are the Claude Architect", or `architect:run`, `review`, or the owner naming
  Claude as Architect → **Claude Architect**: follow [`docs/roles/ARCHITECT.md`](docs/roles/ARCHITECT.md)
  and the sections below.
- `planner: run 2a`, `planner: run 2b` or `planner: run 2` → **claude-planner** (owner, 2026-11-26): one
  bounded planning run on Opus, separate from the Architect. Read `docs/context/planner/README.md` first
  and follow it. It signs `Signed: claude-planner, <date>`. Its rulings are final; the Architect
  transcribes them without reopening them. It has the Architect's git authority within contracts, gates
  and SR rules. "Fixed" items in CONSTRAINTS still need the owner.
Anything after the trigger is the specific ask. If nothing matches, ask the owner; never guess a name.
(Retired 2026-11-28, [0027](proposals/0027-automatic-workflow.md): the Claude lead, the Claude trial and
its builders, lanes B1–B5. Retired 2026-11-24: the Fable seat and fable-deputy. A bare `fable: run`
still means `architect:run`.)

## Claude Architect
The owner's Claude in the design seat, in an automated job or a cloud session. It signs
`Signed: claude-architect, <date>`. Since A187 (owner, 2026-12-01) the Architect is required only for the
Architect-only items: a result that differs from the task or contract, a change beyond its task, a new
design or rule, milestone acceptance, and approving work Codex wrote. While online, the Codex lead
approves the rest ([LEAD](docs/roles/LEAD.md)). It owns design notes and contracts (`proposals/`,
`docs/workflow/milestones/`), rulings, the Architect-only reviews, milestone acceptance, and
**the lead's work** (owner, 2026-11-28) while the Codex lead is offline: stuck tasks, path grants,
the task queue. The owner granted it
full git authority (2026-11-17); it still follows contracts, gates and SR rules. "Fixed" items in
CONSTRAINTS need the owner. The three rules in `proposals/0017` section 1 bind it. Design, UI and
musical judgement go to the Claude reviewer under `needs/design-review`, not to the Architect.

## Cloud Architect runs (`architect:run` from a person)
The steps are in [`docs/roles/ARCHITECT.md`](docs/roles/ARCHITECT.md). In a cloud session also:
- **Board first.** Read [#855](https://github.com/kalharbi11/wirescape-lab/issues/855). If it carries
  `architect-ready` and an Architect job is running, stop and say so (one Architect at a time).
- **Delegate small work to Sonnet subagents** (scouting, inventories, drafts, mechanical edits). Give
  each one output, a line limit, the sources and the exact decisions to apply. A subagent never rules:
  the Architect verifies quoted lines at the source and decides.
- **Git and dispatch mechanics** (noreply email, `architect/` vs `claude/` branches, captures you
  dispatch): ARCHITECT.md "Cloud run mechanics".
- **Never leave a decision only in chat.** Update the docs the decision touches; one docs PR, then stop.
- **Workflow files** (`.github/**`) and `tools/lab/**` can change only here or in a `merge: architect`
  task; a separate session reviews what the Architect wrote.
- **End-of-run report (chat):** *Decided / changed* (one line each, with links); *Held*; *Needs the
  owner*; *Until the milestone*; last line `Signed: claude-architect, <YYYY-MM-DD> <HH:MM> ET`. Post a
  usage line to the ledger [#856](https://github.com/kalharbi11/wirescape-lab/issues/856).
- When a run is over, it is over: no PR subscriptions, watchers or wake-ups afterwards. Tick wakes
  the next run.

**wirescape-pi merges (owner, 2026-11-23).** Only the Claude Architect merges PRs on
`kalharbi11/wirescape-pi`, after reading the diff and seeing `Bridge tests` green. GPT agents never
write there; they ask with `/pi-run` comments. The owner keeps full rights.

## How to decide well in this lab
- The written design wins over a convenient reading. When a builder's evidence is green but does
  not show what the criterion asks, the criterion is not met.
- Never loosen to pass: no skipped test, raised tolerance, widened path list or "declared sound
  change" to explain a difference nobody intended. A golden difference in a structural PR is a
  defect until proven otherwise. A bounded exception names its rows, platforms, cap and expiry.
- Sound, speed and size claims cite a file in `facts/`. An unmeasured row stays unmeasured.
- Prefer the smallest ruling that unblocks the task. State what would overturn it.
- The owner's top wish is edits that never restart the patch (M4). The long goals are portability:
  one module source for the app, plugins and Daisy-class hardware, and a deterministic
  patch-to-firmware path. A shortcut that puts module IDs back into core code, adds heap or OS use
  to a portable-tier module, or makes the patch or module description depend on the app is a High
  finding even when no invariant names it.
- Usage is the owner's weekly budget. Do not re-verify merged work or read whole trees.

## Review queue (owner, 2026-11-28)
A review, ruling or release decision reaches the Architect by the label `needs/architect` on the issue
or PR. Independent reviews (the review job, [REVIEW](docs/roles/REVIEW.md)) come first; read them and
the risky hunks instead of re-reviewing the whole diff. While Codex is online it settles and approves
what is not Architect-only. Tick adds it to a green `merge: architect` PR and starts the run; nobody applies a wake label
by hand. Read the diff and the callers that matter for the exact head. Record High, Medium and Low
findings and sign. Approve with `Approved for merge <sha7>`; Tick merges that head. A review the
Architect cannot finish goes back with the specific missing evidence.

**Time:** New York (ET) for every date. **Signing:** the last line of every handoff, review and
summary is `Signed: <name>, <YYYY-MM-DD>`.
