<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0032: Workflow revision: one board, one dispatcher, fewer documents

**Status:** proposed 2026-12-01 by the Architect (owner `fable:run`, on #1038). Sections 3 and 4 are under way
inside existing authority and the owner's approval of 2026-12-01 (#1038, "What I approve working on now").
Section 6 changes roles and who merges what. **Nothing in section 6 is in force until the owner answers it.**

Replaces the staged plan in the 2026-12-01 review of #1038 where the two differ. Numbers come from
[`facts/workflow/dispatch-and-ci-2026-12-01.md`](../facts/workflow/dispatch-and-ci-2026-12-01.md) and from that
review's ledger tables.

## 1. What is wrong, in numbers

| Area | Finding |
|---|---|
| Heartbeat | GitHub delivered 4 of about 314 scheduled Ticks in 52 hours (1.3%) and 3 of about 52 watchdog runs. Before the owner's external cron (15 minutes, since 2026-11-30 10:22Z) Tick was silent for up to 352 minutes. Since then the longest gap is 15 minutes |
| Noise | 1,429 Tick runs in 52 hours: 455 cancelled and 271 skipped. Tick is idempotent, so this costs delay (median 58 s), not data |
| Stuck work | PR #1051 waited 15 hours for two reasons that are both code: an attempt reset does not reach an open PR, and an item the Architect has seen never wakes it again |
| Board | The owner section prints titles only. A pull request that is not a task or Architect PR has no line. Reviews are never read, so "changes requested" and "ready for the owner" look the same |
| Four views of the queue | Tick's board, the Architect pack, the Codex worker and `ARCHITECT_SCOUT.md` each work out what is waiting |
| Documents | `CURRENT.md` is 136 KB and grows by about 8 entries a day. 52 documents (about 631 KB) describe retired workflows. `README.md` sends a new lead into 178 KB of superseded text. The same rule is written in up to six places, and three of them disagree on slots and `queue_low` |
| CI | A `tools/lab` change ran the whole product suite: 9 minutes, 45 to 50 runner-minutes, against 41 seconds for a docs change. No CI job ran the lab suite at all |
| Tokens | Builders 57.8%, Architect 32.6% (36 runs, median 923k tokens). 6 Architect runs held only lead items |

One thing worked better than expected. A second engine as reviewer is cheap and finds real defects: Codex
needed four read-only rounds on #1054 and found two Medium faults in round 1 that the author had missed.

## 2. Principles

1. **One dispatcher, one live state.** Tick decides. The board (#855) is the only place that says what is
   happening. Documents never mirror it.
2. **Scripts find work; models do bounded work.** No model session starts in order to learn whether there is work.
3. **Local machines add capacity; they are never a dependency.** Work assigned to the laptop has a start
   deadline. When the deadline passes, the work goes to a hosted route.
4. **Every timer is elapsed time against a stored timestamp.** Never a count of Tick passes.
5. **Try it, then rule.** A small mechanism is built and run (in `wirescape-test` when it needs live Actions
   behaviour) before it becomes a ruling. A ruling cites the run.
6. **Four kinds of document, each with one home** (section 5). History is kept and is out of every read chain.

## 3. Done in this run

| Item | State |
|---|---|
| #1009 fix split from #1038 | PR #1053, 2 files. Codex: `Reviewed 3c90a64: ok`. CI green. **Waits for the owner's merge** |
| Pacing | PR #1054: `tools/lab/**` leaves the product CI (three files stay), the lab suite runs in `foundation`, 8 builders, the Windows console fix. Codex: `Reviewed fa15547: ok` after four rounds. Waits for CI, then the owner's merge |
| PR #1051 unstuck | Spent fix rounds cleared, branch updated; the next fixer round uses A177's path grant |
| Queue | 13 tasks filed, #1055 to #1067 (WR-1 to WR-13). Bodies drafted by Codex from the Architect's spec; every block checked with the lab parser |
| #1038 | Parked. Its lead ruling is not adopted (section 6, R1). Its useful parts are in the tasks |

## 4. Stages

**Stage 1: reliable and visible (now; tasks filed).**

| Task | Fixes |
|---|---|
| #1055 WR-1 | A failed dispatch no longer leaves locks, counters or fix rounds behind |
| #1056 WR-2 | An attempt reset reaches an open PR (the #1051 case) |
| #1057 WR-3 | An item the Architect saw and left wakes it again after 6 hours; the second time it goes to the owner |
| #1058 WR-4, #1059 WR-5 | The board lists every trusted PR with one review state; each owner line says why; tracked PRs show in review, changes requested, correction underway or ready for the owner |
| #1060 WR-6 | An expected branch conflict is not a failed Tick; a snapshot race; the stuck-verdict timer survives missed Ticks |
| #1061 WR-7 | The verdict knows which optional workflows a head must have; docs heads stop waiting 180 s |
| #1062 WR-8 | `publish.py` publishes only for its own claim |
| #1063 WR-9, #1064 WR-10 | Ledger lines carry one event id and fold once; the checkpoint meter reading is found |
| #1065 WR-11 | `doctor` checks the five GitHub settings the workflow relies on |
| #1066 WR-12, #1067 WR-13 | 14 retired documents move to `docs/archive/`; the entry pages point at today's workflow |

`.github/**` items that only an owner-started Architect run may write, for the next such run:
(a) keep skipped Tick runs out of the concurrency group, tried first in `wirescape-test`;
(b) a `pull_request_review` trigger for Tick, once WR-4 reads reviews;
(c) delete the dead App-key fallback in the two model jobs;
(d) move inline workflow shell into `tools/lab` stage scripts, so the next #1009 is a tested Python change;
(e) `facts.yml` opens its PR with the App token, so that Actions' own right to create and approve PRs can be
turned off.

**Stage 2: one snapshot, small documents (after Stage 1 merges; no owner decision needed except 5.3).**
- One `snapshot` module in `tools/lab`. The board, the Architect pack and the Codex worker read it.
  `ARCHITECT_SCOUT.md` goes with WR-12.
- `TASKS.md` state cells are written by a script from the open issues' task blocks. People and agents edit
  only the plan order and the "Not filed yet" table.
- `RULINGS.md` keeps live rows (200 characters, linked to the binding line). Spent and evidence-only rows
  move to `docs/archive/RULINGS_closed.md`.
- A new usage checkpoint `plan-0032` starts when WR-9 merges. Measures: tokens per merged task, Architect
  runs per day and items per run, lead-only runs, hours an item spends under each `needs/*` label, longest
  Tick gap.

**Stage 3: roles and the laptop (after the owner answers section 6, with Stage 1 numbers).**
Built as ordinary tasks and owner-started runs, piloted, then written into STANDING.

## 5. Documents

5.1 **Target.**

| Kind | Home | Size target |
|---|---|---|
| Binding rules | `AGENTS.md` (every cross-role rule, once), `docs/workflow/STANDING.md`, `docs/context/CONSTRAINTS.md`, the active milestone contracts | AGENTS about 60 lines; STANDING about 100 |
| Role instructions | `docs/roles/ARCHITECT.md`, `BUILDER.md`, `REVIEWER.md`, `LEAD.md`. `CLAUDE.md` keeps the trigger map and "How to decide well" (about 30 lines). `CODEX.md` becomes a pointer to `LEAD.md` | each under 60 lines |
| Live state | the board #855, and nothing else | n/a |
| Plan and index | `TASKS.md` (order), `RULINGS.md` (live rows), `ROADMAP.md` | TASKS about 80 lines |
| Technical | `docs/*.md`, `docs/specs/`, `docs/workflow/AUTOMATION.md` | unchanged |
| History | `docs/archive/**` | never read unless a task names a file |

5.2 **Order of work.** WR-12 and WR-13 run now. This run rotates `CURRENT.md` to its newest ten entries.
Next: closed milestone contracts, the planner folder and the old reports move to the archive (their state
was not verified in this run, so each gets a check first). Last: the rewrite of the binding and role files.

5.3 **The rewrite needs the owner.** `AGENTS.md`, `CLAUDE.md`, `CODEX.md`, `docs/roles/**` and STANDING are
binding. An owner-started Architect run prepares one draft PR that only removes duplicates, retired roles
(the planner trigger, Fable, deputy and lane wording) and stale numbers. It changes no rule. Codex reviews
it against the old text for any rule that was lost. The owner approves it. Rule changes from section 6 go in
a second PR after the decisions.

5.4 **Keeping documents true (the owner's Haiku helper).** Recommended order:
1. Remove what drifts. `CURRENT.md` stops taking an entry per run: the run report is already posted on the
   board, and a decision is already written to RULINGS or a contract. This removes about 8 edits a day and
   the largest file from the Architect's reach. (Needs R5.)
2. Generate what can be generated (the `TASKS.md` state cells, Stage 2).
3. Check the rest with a script in `doctor`: dead links, numbers in documents against `config.json`,
   milestone banners against the roadmap. No inference.
4. Only then, a Haiku job at the end of an owner-started session that wrote no handoff. It is given the
   session's final report and may edit only the handoff and index files. Piloted before it is ruled on.

## 6. Decisions for the owner

Each has a recommendation and what would change it. One line per answer is enough.

| # | Question | Options | Recommendation |
|---|---|---|---|
| R1 | Who does lead work (stuck task, path grant, split)? | **A** Tick rules first; then a single-item lead job on hosted Sonnet with validated operations (the 12-01 review's contract); the Architect only for `needs/architect`. **B** As today: the Architect does it, with the Stage 1 fixes. **C** A Codex lead session first (#1038's A177) | **B now, A if the numbers ask for it.** After WR-1 to WR-6 merge, count the lead items that still need a model for a week. Under about two a day, B costs less than building A. C is not recommended: it puts the widest credential in the least contained session and makes the laptop a dependency |
| R2 | Who reviews and who merges control-path PRs? | **A** Another engine reviews when one is available (Codex read-only, as on #1053 and #1054), otherwise a hosted Claude review job; the owner merges. **B** Same review; Tick merges on `Reviewed <sha7>: ok` from another engine, a green verdict and `Approved for merge` | **A now.** Move to B for `tools/lab/**` only, after WR-4 makes the review state visible and five PRs have gone through cleanly. `.github/**` and the role files stay with the owner's merge |
| R3 | What is Codex for? | Reviewer of control-path and `merge: architect` PRs; hard technical diagnosis on request; `runner: local` tasks; lead items when R1 gives it some. Not routine building | Yes. Keep "may build during a Claude cooldown" as the last resort. Its usage is recorded per run in the ledger (WR-9) and reviewed after two weeks |
| R4 | One laptop dispatcher for both CLIs? | **A** Extend `codex_worker.py` into one worker with two adapters: `codex exec` and `claude -p`. It runs only assignments Tick wrote, never chooses work, and reports a typed failure (auth, limit, launch). No line by the deadline means offline, and Tick falls back. First use: "Architect cloud run needed" items start a local `claude -p "architect:run #N"`. **B** Keep Codex only on the laptop | **A, as a pilot.** It removes most hand-started Architect sessions. It needs the owner once, for the setup list in section 7. Claude Code Channels are not the way to start runs (section 8) |
| R5 | Stop the per-run `CURRENT.md` entry? | Yes or no | Yes. The board keeps the run reports; rulings and contracts keep the decisions |
| R6 | May a `tools/lab/**`-only task merge on a Codex `Reviewed ok` plus a green lab suite, without an Architect approval? | Yes or no | Yes, with R2-B, and only for tasks whose paths are all under `tools/lab/**` or docs. Each Architect approval run costs about 923k tokens; ten WR tasks are in the queue |
| R7 | Where do workflow experiments run? | `wirescape-test`, each as an issue with a hypothesis, the run links and the result | Yes. No third repository yet |

## 7. What needs the owner's hands

1. Merge #1053, then #1054 when its CI is green. Both are reviewed.
2. GitHub settings (2026-12-01 review, 1.5): restrict the `agents` environment to `main`, and set fork
   approval to all external contributors. `strict` stays off, because Tick updates branches itself; WR-11
   corrects the document. **Do not turn off "Allow GitHub Actions to create and approve pull requests"
   yet:** `facts.yml:236` opens its `facts-auto` PR with the built-in token, and that one switch covers both
   creating and approving. It can go off after that step uses the App token (item (e) in section 4).
3. External cron: every 5 minutes instead of 15, and one call an hour to the watchdog workflow.
4. For R4, if chosen: one scheduled task on the laptop that runs the worker at login. Nothing else to install.
5. Answers to R1 to R7.
6. Still open from before: #1036 (M4 continuity capture at `main`).

## 8. Considered and not chosen

- **Claude Code Channels** to start or wake local sessions. A custom channel needs an interactive session
  and a development flag with a dialog, and that flag is ignored by `claude -p`. Events reach only an open
  session and are dropped otherwise. It may later nudge a session the owner already has open; nothing here
  depends on it.
- **Cloud scheduled tasks fired by API** as the fallback when the laptop is off. Possible (a research
  preview, 30 fires an hour per task, billed to the subscription). Worth one trial in Stage 3 as the route
  for "Architect cloud run needed" when the laptop is offline.
- **A supervisor with leases and heartbeats on the laptop.** Not needed if the worker only executes
  assignments and Tick observes the start.
- **An hourly model run to tidy documents.** Section 5.4 gets the same result with no inference.
- **Cutting the verdict settle window to 60 s.** Tried in #1054 and reverted on review; WR-7 is the real fix.

## 9. What would overturn this plan

- Lead items stay above about two a day after Stage 1: build R1-A.
- The weekly Claude meter binds once the queue is released: route reviews and lead items to Codex first.
- A `tools/lab` change breaks a product job that was skipped: add the file to the code set in
  `tools/ci/changed_scope.py` (a test pins the set today).

Signed: claude-architect, 2026-12-01
