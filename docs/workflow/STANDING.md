<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Standing rulings: what the lead decides without asking
Accepted by Fable, 2026-11-16 (ET). These rulings apply to every active contract, unless a contract says otherwise.
The lead acts, records the SR number in the PR and in CURRENT, and does not queue a question.

**Bounds on every SR (B1–B6).** B1: never weaken a gate, tolerance, invariant or acceptance
criterion. B2: never change architecture, the meaning of a protocol command or measurement,
`module2.h`, public engine API, module/port/parameter IDs, or a Fixed constraint. B3: devices off.
B4: no force-push, history rewrite, repository-setting change or admin merge. B5: one writer per
file. B6: if an SR does not clearly fit, escalate and name the SR that almost fits.
**SR1 CI speed and structure.** The lead may file and merge CI tasks (parallelism, sharding,
job split, path-scope rules) that touch only workflows and `tools/ci/`. Bound: CI1 K1–K5 hold
(same test list at base and head, no skip/retry/timeout raise/`continue-on-error`, every job on
`main` push and manual run); before/after times go in `facts/tests/`. Precedent: Q6.
**SR2 Caches.** Allowed on any CI job: `main` and manual runs build cold and save, pull requests
only restore; key includes OS, arch, compiler identity and flags. Keep-or-drop is fixed in advance:
keep only if a warm PR run saves at least 2.0 min; else close the PR and file the
numbers. Cold or missing-cache runs prove nothing either way. Precedent: Q9, CI1 K7/K8.
**SR3 Required check names.** The lead may rename jobs and add literal aggregate jobs, so the seven
required names always report. An aggregate passes only if exactly one matching job in the same run
attempt concluded `success`. Logic lives in `tools/ci/` with unit tests for each failing case. No job
succeeds without checking. The required list itself is the owner's. Precedent: Q7.
**SR4 Workflow permissions (amended 2026-11-28, 0027).** Job-level `contents: read` and `actions: read` only, on the job that needs them; `github.token` only, sent as a header to
`api.github.com`, never printed, stored or output. Every HTTP error fails; no retry, no anonymous
fallback. Any other scope, secrets and `pull_request_target` are reserved. Exception (owner, 2026-11-28, 0027 §8): `agent-*.yml` workflows use the agent App's token and the `agents` environment's secrets. Precedent: Q12.
**SR5 Red and flaky checks.** Infrastructure failure (runner lost, cache/API 5xx/403/429,
checkout timeout): one full "re-run all jobs" per head, with the error quoted in the PR. A test
failure is never rerun to green: diagnose it. A test that fails then passes on the same head is
logged as a fact in `facts/tests/flaky.md` and becomes a task; it is never marked flaky, retried or
skipped. Merge needs a fully green exact-head run. Precedent: Q12 point 5, Q14.
**SR6 After two correction rounds.** Work ordered by a ruling uses no round and resets nothing.
After round 2, pick the first that fits, with no question: (a) the failing items existed before:
revert each to the PR's previous state, file a neutral disagreement or fact row, and merge if every
criterion still holds; (b) one final packet, if the fix stays in allowed paths, the lead can write
the exact rule and the new tests, and no invariant moves; (c) otherwise, or if (b) fails: close
the PR unmerged, keep the branch, file a new task issue under the same contract with the findings.
Escalate only if refiling needs a contract change. Precedent: Q13 point 5, Q14 point 6.
**SR7 A file outside the task's paths.** The lead may grant up to 3 extra files when the edit is
forced by the contracted change and mechanical: removing or renaming uses of a symbol the task
deletes, an include, a CMake list entry, a test expectation that names that symbol. No new
behaviour, no new feature test, no edit to `module2.h`, protocol spec meaning, `proposals/`,
CONSTRAINTS or a contract. Not when the file is another open task's single-writer area (order the
tasks instead). List files and reason in the PR and CURRENT. Precedent: Q15.
**SR8 Test wiring.** A task's own tests with no CI hook get a new workflow file, modelled on
`continuity.yml`: pull requests touching the test directory or the workflow, plus manual runs; one
job; no `continue-on-error`; not a required check. `ci.yml` is edited only by its single writer.
The file counts as part of the task's allowed paths. Precedent: Q11.
**SR9 Evidence substitutions.** Hosted-runner results satisfy a criterion that names no machine.
Hosted timing is an advisory fact, never a pass mark. Device-only rows stay device-only: no agent
run fills them. `/dev-run` and local builds support diagnosis; merge needs hosted exact-head CI. "Golden
24 identical" is always three platforms. Precedent: R2, M0 acceptance table.
**SR10 Unmeasured rows.** Record `unmeasured`, `not_built_*`, `unavailable` or `device-only`
with the reason. Never zero, never interpolated or copied from another row. Carry it into the
acceptance report as an exception; no claim may cite it until it is measured. Precedent: R4,
M0 acceptance (`ringmod2`).
**SR11 Contract review.** A reviewer independent of the lead and builder checks the quoted
  invariants and evidence at the exact head. Nothing High means the lead can merge under the
  existing contract. Routing (amended 2026-12-01, A187): the independent reviewer is the review job, Codex, or
  a subagent of a cloud session, never the author ([REVIEW](../roles/REVIEW.md)). It posts findings and
  `Reviewed <sha7>: ok` or `Changes requested:`. The approval is separate: the Architect or the Codex
  lead posts `Approved for merge <sha7>`, never the author's engine. Tick starts the Architect run
  (0027 §6) only for Architect-only items; nobody applies a wake label by hand.
  Builders and the lead keep unrelated work moving.
**SR12 Staffing (amended 2026-11-28, 0027).** Builders are slots that Tick fills. A task moves to another engine or tier through its claim (expiry, attempts), not by naming another builder: when an attempt gives no PR, Tick starts a second attempt one tier up; after two it sets `status/blocked` and `needs/lead`. The lead (the Codex lead while online, otherwise the Architect) may re-tier or split a stuck task. The branch, PR and round count carry over. Lead changes are the owner's. Precedent: Q15 staffing, CURRENT.
**SR13 Doc-only PRs.** CURRENT, LOG, QUESTIONS and `facts/` PRs merge on green under the scope
rule. A facts PR also gets a neutral-wording review. A required check that hangs on a doc-only PR is
a CI defect to fix under SR3, never a waiver. Precedent: Q7, CODEX_LEAD step 5.
**SR14 Tooling pins.** The lead may pin or bump CI tooling (actions, runner image, Python/Node for
`tools/ci/`) to fix CI, if the test list is unchanged. Product dependencies (`URL_HASH`, app
lockfile versions) change only when a task names them. The seeding recipe in CURRENT stays
byte-identical. Precedent: CI1.3, CURRENT seeding rule.
**SR15 Paths after the rename.** Contract paths are written in the names the tree had when the
contract was accepted. After M1 S6 they mean wherever the S6 script moved them. The lead writes
the mapped paths into the task issue. Not a contract change.
**SR16 Order between ready tasks (amended 2026-11-28, 0027).** Order is the block's `order`, then issue number. Tick does not start a task whose `paths` overlap a task in flight: one task in flight per path set. When the Architect sets `order`, the default priority is: M1 stages first, then the M4 chain and what it depends on (the owner's top wish), then M5, then the rest of M3, then M6 and M7, then M8, M9, M10, M11, M12 in number order. M10 batch 0 (facts) and M12 P0 are class A and never wait. A path set with nothing ready does not wait: take the next milestone.
**SR17 Protocol additions.** Every task that adds or changes a command, reply field or capability
also changes `docs/specs/protocol.schema.json`, regenerates, and keeps the drift check green, in
the same PR. Those files count as part of its allowed paths once M2 PV1 is merged.
**SR18 Facts tasks.** The lead may file and merge class-A tasks (`bench/`, `facts/`, advisory
workflows) that measure or inventory something an active or queued contract will need. A facts
file states numbers and sources; it never says what should be done.
**SR19 Nothing waits for the design authority.** A question or review that is pending blocks only
the task it names. Every other ready task proceeds. An acceptance report is filed when a
milestone's tasks are merged; the next milestone's tasks start on their own "Depends on" cells.

**SR26 Architect merges safe PRs (owner, 2026-12-02 23:15 ET, A232).** The owner authorized the Architect
to merge any PR that needs no owner decision: docs, release notes and install guides, rulings, facts, and
reviewed green PRs within their contract. A cloud Architect session merges its own such PR once required
checks pass; it never leaves it for the owner. The owner is asked only for big workflow changes (v3
activation, caps, required checks, new automation), "Fixed" CONSTRAINTS items, `release: owner`, and sound
by ear. Overturned only by the owner.

**SR20 Fewer stops (amended 2026-11-28, 0027; Architect, 2026-11-24, run 29, A57; owner: "move forward without many stops
until merge-ready").** (a) **Self-release:** Tick releases the next task when every `depends:` issue is closed
(`release: auto`); if the issue does not exist the Architect files it quoting the contract row.
No lead assignment comment is needed. (b) **Low findings never block a merge.** They become one
follow-up line in the task's handoff note or a queued task. (c) **`merge: lead` with no review condition:** a green
`lab/verdict` on the exact head plus the handoff note are enough; Tick merges that head
without a separate pinned request. (d) **Facts-only PRs** (`facts/` only, no product
path) auto-merge on required checks under SR18. (e) **Rulings travel:** when a written ruling
covers a case (for example A58's OSC fix routing), the lead releases the task without asking the
Architect again. (f) A Claude contract-review is asked **once**, at the head the builder calls
merge-ready; intermediate heads are not reviewed. None of this changes a gate, a tolerance or a
"Fixed" item.

**SR21 Split, don't wait (amended 2026-11-28, 0027; Architect, 2026-11-25, run 37; owner: "B4 is stuck because of B1").**
(a) When a task needs a file that another task is still writing in an open PR, the part inside
its own paths ships on its own. The part that touches the other task's file becomes a
follow-up task, released when that PR merges. The whole PR never waits for another track.
(b) The lead (the Codex lead while online, otherwise the Architect) names the split in the task
block or a comment. A split needs no Architect ruling unless it changes a contract gate. (c) Work that
has not started yet moves to the track whose paths fit it, even when an earlier contract row named another.

**SR22 Where rulings live (Architect, 2026-11-26, run 47; Planner run 1, [`0023`](../../proposals/0023-review-and-replan.md) W3).**
A ruling binds only once it is a revision line in the contract it changes, or in this file, with its
date and a source link. A commit message, PR or issue comment is evidence, not a rule. A-numbers are
optional labels; [RULINGS.md](RULINGS.md) maps each live one to its line.

**SR23 Reading budget (0023 W4).** An agent's mandatory reading is AGENTS.md, its role brief, its lane
row and its task's contract row: at most 400 lines. Accepted contracts (M0, M1, M2, CI1) and parked
ones carry a one-line banner and are read only when a task names them. Closed questions live in
[QUESTIONS_HISTORY.md](../archive/workflow/QUESTIONS_HISTORY.md). ROADMAP keeps one row per item, each cell at most 40
words, with no appended deltas; CURRENT holds deltas and is trimmed weekly.

**SR24 No renewed exceptions (0023 W5).** A bounded exception names its rows, platforms, cap, expiry
and its structural fix. If the same class recurs, the fix is scheduled instead of a new exception.
MB2 is the fix for the instruction-gate codegen class (A39, M7 r1.6/r1.6a expire at MB2).

**SR25 Evidence workflows (0023 R1.5).** One-off evidence uses `/dev-run` or a dispatch of an existing
workflow. A new workflow file needs a second user and the lead's approval. The lead deletes an
evidence workflow (its facts stay) once the milestone that cites it is accepted: `continuity-e5*.yml`,
`e5v-keyboard-attribution.yml` and `quad-vca-d5.yml` with M4/M7; `choke-listening.yml` with M7;
`osc-gate-snapshot-witness.yml` and `ob-c-a10.yml` with OB-g/OB-c.

## Who decides what
A187 (owner, 2026-12-01).
1. **Owner:** the Fixed constraints; the required-check list and repository settings (SR3);
   `release: owner`; sound by ear; IDs before release; who runs. Merges `.github/**` and role-file PRs
   (AGENTS.md, CLAUDE.md, CODEX.md, `docs/roles/**`) after another engine's review.
2. **Architect:** design authority: proposals, contracts, milestones, STANDING, non-Fixed CONSTRAINTS,
   milestone acceptance, `release: architect`, control-path code from cloud runs. Does the lead's work
   whenever Codex is away. Required only when: (a) a result differs from what the task or contract
   expected (a deviation, a gate, tolerance or golden question, an unexplained sound or number change);
   (b) a change reaches beyond its task (other tasks, contracts, interfaces, IDs, formats, ABI, protocol,
   realtime ownership, portability goals); (c) a new design, design question, or new or changed rule;
   (d) milestone acceptance; (e) approving work Codex wrote.
3. **Codex lead (while online):** settles and approves everything else: stuck tasks, SR7 grants, SR21
   splits, in-scope rulings that apply written design, queue filling, and `Approved for merge <sha7>` on
   green exact heads with nothing High. It edits no proposal, STANDING, CONSTRAINTS or gate.
   See [LEAD](../roles/LEAD.md).
4. **Independent reviewer:** findings and prep only; never approves or rules ([REVIEW](../roles/REVIEW.md)).

A question names its rung. SR19 applies: a pending question blocks only its task.

**Merges (A212, owner direction 2026-12-02).** Tick is the default merger. A PR Tick cannot merge (draft,
session branch, owner-merge path) whose work was discussed and approved may be merged by the Architect at
the exact head carrying an independent review, `Approved for merge <sha7>`, green `lab/verdict` and every
acceptance gate. The owner has approved the remaining accepted 0034 merges through activation in advance,
the cutover #1163 included (no duplicate owner click). Native auto-merge only where branch protection
enforces all of these. SR3, protected-path rules, B4 and P9 (Tick fails closed on protected paths) are
unchanged. A new decision needs the owner's approval; a gate-loosening answer needs the owner's own reply
until the owner rules otherwise.

Signed: Fable, 2026-11-16
Amended (A187): Signed: claude-architect, 2026-12-01
