<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Standing rulings: what the lead decides without asking

> **Effective at Workflow v3 Stage 3; until then the previous version in `main` applies.**

The cutover changes "Who decides what" and the wording of SR11, SR12 and SR21(b).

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
tasks instead). List files and reason in the PR and CURRENT. Precedent: Q15. The grant is an
`update_issue` edit of the block's `paths` (A239): the script enforces the block, never a comment.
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
  existing contract. Routing (amended for Workflow v3): the independent reviewer is anyone who did not write
  the work ([TECHNICAL_REVIEWER](../roles/TECHNICAL_REVIEWER.md)). It posts findings and
  `Reviewed <sha7>: ok` or `Changes requested:`. The approval is separate; "Who decides what" below
  says who gives it. Tick starts the Architect run only for Architect-only items; nobody applies a
  wake label by hand. Builders and the Lead keep unrelated work moving.
**SR12 Staffing (amended 2026-11-28, 0027).** Builders are slots that Tick fills. A task moves to another engine or tier through its claim (expiry, attempts), not by naming another builder: when an attempt gives no PR, Tick starts a second attempt one tier up; after two it sets `status/blocked` and `needs/lead`. The Lead (or the Architect when it covers) may re-tier or split a stuck task. The branch, PR and round count carry over. Lead changes are the owner's. Precedent: Q15 staffing, CURRENT.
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
(b) The Lead (or the Architect when it covers) names the split in the task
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

## EA-1: expanded authority window
**Ruling A244. Current window (owner, 2026-12-04 16:15 ET, `architect:run` session): from 2026-12-04
16:15 ET (21:15Z) until 19:15 ET (2026-12-05 00:15Z); scope: all open lab work.** The owner's words: "adjust
the authorization to be 3hrs only, its effective immediately"; asked for the scope, the owner chose all open
lab work. At 19:15 ET it is void without any action; a stale banner is harmless, and the Architect or the
owner removes it. Only the owner may extend it, widen it or end it early, and no change made under EA-1 may
alter its own scope, expiry or "Never lifted" list.
**Codex as Lead (owner, same message), 16:15 to 19:15 ET only, not retroactive:** the owner's local Codex CLI
may do Lead tasks with the Lead's authority, signing `codex-lead`. This switches Codex on for that use only
([CODEX.md](../../CODEX.md)); the Codex worker and `lead-ready` stay off.
**History (superseded, not in force):** the first window (owner, 02:30 ET, cloud session) ran from 02:30 ET
with the scope 0037 WH1 #1382 to WH6 #1387 and the v3 items #1338, #1368, #1369 (all closed by 16:15 ET),
paused 04:00 to 10:00 ET, and was due to end 20:30 ET. Neither that end nor the pause extends the current
window.

**Scope.** All open lab work until 19:15 ET. Outside the window, the rules below this section apply
unchanged. **Precedence:** within the scope and until expiry, the numbered items override "Who
decides what", "Path classes" and "Independence and the merge" only where they say so.

**What it lifts, for the Architect and the Lead.** Items 1 to 3 need `gh`, so they are for sessions; a
hosted run acts through its ops, and item 4 is what changes for it.
1. **Dispatch.** Tick is not the only dispatcher. A session may start builder, fixer, reviewer, Lead or
   Architect jobs directly (`workflow_dispatch` of `agent-build.yml` or `agent-architect.yml`) or build
   with its own subagents. Tick's wake rules, gaps, seen keys, daily run caps
   (`architect_max_runs_per_day`, `review_max_runs_per_day`, `reviewer_max_runs_per_day`), queue order and
   `release:` gates hold no one back, and neither does a `depends:` line that only orders work on the same
   files (SR16) once the dependency's code is in the branch being built.
2. **Merge.** Tick is not the only merger. An Architect or Lead session may squash-merge a PR, its own
   included, only with a green `lab/verdict` at the exact head, every design-review verdict and
   acceptance gate that applies to the PR (no `needs/design-review`, `needs/owner` or `release: owner`
   open), and the evidence under "Never lifted". The Lead: outside the protected class. The Architect:
   outside `.github/**` and `.claude/**`, lab tooling and `architect_only_paths` included.
3. **Role and entry files.** Only an Architect session merges changes to `docs/roles/**`, `AGENTS.md`,
   `CLAUDE.md` and `CODEX.md`, on the same evidence. `.github/**` and `.claude/**` stay owner-merged.
4. **Lead, any venue.** For work in scope, the Lead may also do these, and only these: approve `merge:
   architect` PRs (Architect-only items included), release, reset, re-tier, split and file tasks, and lift
   the fix-round and attempt caps (`max_fix_rounds`, `max_attempts`). Rulings, proposals, contracts,
   milestone acceptance and the other Architect-only decisions in "Who decides what" stay the
   Architect's. A hosted Lead's approval still passes every check the trusted scripts run
   (`architect_only_paths`, `needs/architect`, protected and design-record paths). A hosted Lead that sees
   one of those on a PR requests `set_labels` `needs/architect` with a one-line `comment` in place of
   `approve`, so the item reaches the Architect with no wait; protected paths stay owner-merged.
5. **Ceremony.** A session may build several tasks in one PR (it names the issues it closes), skip the
   per-run docs PR and the full handoff template (one signed line on each issue is enough), and need not
   wait for a hosted run, an optional workflow or an advisory check. It still posts one usage line.
6. **Who reviews session work.** A separate Claude session that wrote nothing on the head counts in place
   of "a different provider".

**Never lifted (code and repository safety):**
- B1 to B4: never weaken a gate, tolerance, test or acceptance criterion; no skipped test and no re-run to
  green; devices off; no force-push, history rewrite, direct commit to `main`, repository-setting or
  required-check change, or admin merge.
- **CI is never skipped, docs included.** Every merge is a PR whose required checks and Lab CI are green
  at the exact head. (A docs-only PR already runs only the scope and foundation jobs.)
- **One independent review per merge:** `Reviewed <sha7>: ok` at the exact head, nothing High open, from a
  hosted run or a separate session that wrote no commit on that head. Never a subagent of the merging
  session (CLAUDE.md "Subagents").
- No secrets. A hosted job never pushes `.github/**`, `.claude/**` or `.mcp.json`. Realtime and
  portability rules. Fixed constraints, `release: owner` and sound by ear stay the owner's, and so do
  budgets: `weekly_token_cap`, `slots`, models and budgets in `config.json`.
- The owner's pause (`agents/paused`).

**Where it is seen:** this section, a banner at the top of `AGENTS.md`, `docs/roles/ARCHITECT.md` and
`docs/roles/LEAD.md` (each read at the start of every run), and RULINGS A244.

## Who decides what
Workflow v3 ([0034](../../proposals/0034-workflow-v3.md) §3). It replaces the A187 ladder and keeps
A187's Architect-only list. This section is the only place where authority is written; role files
link here.

| Action | Owner | Architect | Lead | Technical reviewer | Design reviewer | Monitor | Builder | Tick |
|---|---|---|---|---|---|---|---|---|
| Fixed constraints, repository settings, required checks (SR3), `release: owner`, sound by ear, IDs before release, who runs | **decides** | proposes | — | — | — | flags | — | — |
| Protected paths | **merges** after an independent review | prepares | prepares | reviews | — | reviews (extra) | — | never merges them |
| Architect-only items (list below), the design record, `release: architect` | approves changes to roles or setup | **decides** | escalates with a prep | findings | — | flags | — | routes |
| Approve a `merge: architect` PR that applies written design (exact head green, nothing High) | — | may | **approves** | never | never | never | never | merges |
| Lab tooling and other docs | — | may | **approves** lab tooling | reviews | — | reviews (extra) | — | merges |
| Stuck task, SR7 grant, SR21 split, `reset_attempts`, re-tier, `Merge main:`, queue filling, in-scope rulings that apply written design | — | covers when the Lead is off, failed twice, or the pipeline is starved | **decides** | — | — | — | — | applies |
| Approve a routine validation run (for example a workshop `action_required` T0/T1) | — | may | **may**, if delegated | — | — | — | — | — |
| Waive a gate, add a tolerance, skip a test | the required-check list (SR3) | a bounded exception only: named rows, platforms, cap and expiry (SR24); never a required check, and never to pass a PR that is failing the gate (0017 §1 rule 2) | never | never | never | never | never | never |
| Design, UI or musical judgement | follow-up review | — | routes it | — | **prepares** | — | — | dispatches |
| Ask for a session on the Pi (once the board shows the Pi) | yes | yes | yes | — | — | — | — | **decides** |
| Open docs-correction PRs | — | yes | yes | — | — | yes | — | — |

**Venues before Stage 6 (A227, owner Q6).** A `runner: cloud`, `local`, `pi` or `windows` task stays
`status/blocked`, with its venue and a launch command in the body, and is listed under "Needs the owner"
until the owner starts a session for it. It is never sent to a hosted builder.
**Filing rule (A227).** Every `must_pass` line runs green at `main` when the task is filed, or it names its
expected-red rows.
**Emergency rollback (A227, owner Q5).** The Architect may merge the one-line `lead.enabled: false` at once
and get it reviewed afterwards. Turning the Lead back on follows the normal path.

Every row keeps these rules: the exact head; no self-review and no self-approval; a pause comes before
refilling the queue; SR19 (a pending question blocks only its task). A question names the role it is for.

**Architect-only items (A187, owner, 2026-12-01).** The Architect is required when:
(a) a result differs from what the task or contract expected: a deviation, a test someone thinks is
wrong, a gate, tolerance or golden question, an unexplained sound or number change;
(b) a change reaches beyond its task: other tasks' dependencies, contracts, interfaces, IDs, formats,
ABI, protocol, realtime ownership, or the portability goals;
(c) a new design, a design question, or a new or changed rule;
(d) milestone acceptance.
An item is routed to the Architect when it carries `needs/architect` or its diff touches the design
record. The Lead judges (a) to (c) on what reaches it and moves the item across.

### Path classes
A diff that touches more than one class takes the strictest one. "Control paths" in task rules means the
protected class and lab tooling together: they are always `merge: architect`.

| Class | Paths | Who merges | What the merge needs |
|---|---|---|---|
| Protected | `.github/**`, `.claude/**`, `docs/roles/**`, `AGENTS.md`, `CLAUDE.md`, `CODEX.md` | the owner | an independent review at the exact head |
| Lab tooling | `tools/lab/**`, `.mcp.json` (a hosted job never pushes it; Tick never dispatches it) | Tick | `merge: architect`; an independent `Reviewed <sha7>: ok`; the lab suite green; an approval by the Lead, or by the Architect for an Architect-only item. **A change to `architect_only_paths`** (`tools/lab/config.json` and the gate code `tick.py`, `verdict.py`, `architect_apply.py`, `publish.py`, `block.py`) **needs the Architect**, enforced by Tick; caps and models also need the owner's word (A227, owner Q4) |
| Design record | `proposals/**`, this file, `docs/context/CONSTRAINTS.md`, `docs/workflow/milestones/**` | Tick | written by the Architect in its run, or approved by the Architect. A Fixed item in CONSTRAINTS needs the owner |
| Other docs | any other docs-only diff | Tick | an independent `Reviewed <sha7>: ok` and green checks (SR13) |
| Product | everything else | Tick | the task's merge class (`merge: lead` or `merge: architect`) |

"Tick merges" means the PRs Tick tracks: task PRs and a run's own docs PR. A run's own docs PR
(`architect/run-*`, `lead/run-*`) is its record: it merges on green without a separate review when every
file is inside that role's doc paths (`architect_doc_paths`, `lead_doc_paths`); otherwise its strictest
class applies. The "Other docs" row is for task and session docs PRs. A PR that a session or the
Monitor opened is merged by the owner, or by an Architect session at the exact head that carries an
independent review, `Approved for merge <sha7>`, a green `lab/verdict` and every acceptance gate (A212(2)).

### Independence and the merge

- **Independent** means: the reviewing or approving run wrote no commit on that head.
- **Hosted work:** each role is a separate run with its own op list, and an approval records its role.
  Tick accepts an approval only from the roles `architect` and `lead`.
- **Session work** (a cloud or local session, the Monitor, Codex): Tick does not merge it. A session
  never approves or merges code that another session wrote without an independent review by a hosted
  run or a different provider. A session may approve hosted work with `Approved for merge <sha7>` and
  the `architect-approved` label, signed. Protected paths always wait for the owner.
- **Tick merges only when**, at that moment: the head is the approved head (a verified merge of `main`
  keeps the approval); where the class or the task asks for an approval, it is from an allowed role or from the owner's login
  and, for a Lead approval, the item is not Architect-only; the required CI and design verdicts are green at that head; and no file the PR
  changes is protected.
- A review from another provider (a GPT Monitor, an owner-started Codex session) is a welcome extra on
  protected paths. It is never required.

**Merges (A212, owner direction 2026-12-02).** Tick is the default merger. A PR Tick cannot merge (draft,
session branch, owner-merge path) whose work was discussed and approved may be merged by the Architect at
the exact head carrying an independent review, `Approved for merge <sha7>`, green `lab/verdict` and every
acceptance gate. The owner has approved the remaining accepted 0034 merges through activation in advance,
the cutover #1163 included (no duplicate owner click). Native auto-merge only where branch protection
enforces all of these. SR3, protected-path rules, B4 and P9 (Tick fails closed on protected paths) are
unchanged. A new decision needs the owner's approval; a gate-loosening answer needs the owner's own reply
until the owner rules otherwise.

**Break-glass for the control path (A239, owner 2026-12-03).** A PR that repairs Tick's own merge, wake
or verdict logic, which that logic stops Tick from merging, is never gated by the code it repairs. It
merges after one independent `Reviewed <sha7>: ok` at the exact head and a green Lab CI: by the owner's
click, or by an Architect session under A212(2). Nobody waits for a cloud session to be started for it.

Signed: Fable, 2026-11-16
Amended (A187): Signed: claude-architect, 2026-12-01
Amended (Workflow v3, 0034): drafted by claude-planner (Fable), 2026-12-02; in force from the owner's merge of the cutover.
