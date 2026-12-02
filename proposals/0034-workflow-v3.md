<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0034: Workflow v3, Claude-first, provider-neutral roles (Architect draft for Fable)

**Status: PROPOSED. Nothing here is in force.** This draft sits under the #929 implementation HOLD and the
product pause. It is the Architect's draft of the package #1142 asks for. The order is: Fable reviews it
and finishes it, then the owner accepts or amends it per decision (§9). Activation then goes stage by
stage (§8). A favourable review is not owner approval.

**Inputs:** [decision log](../docs/context/planner/v3/01_DECISION_LOG.md) (log entries are cited as
A1…E), [verified state](../docs/context/planner/v3/02_VERIFIED_STATE.md) (facts are cited as F1…F13),
[0032](0032-workflow-revision.md), A187, and the owner's consolidated summary on #929
([7336241451](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7336241451), "the summary"
below). Later owner direction wins: log entries C3 to C6 replace the Codex-first parts of B1 and B4.

## 1. Assessment of the owner's consolidated summary

**It holds.** It has four pillars:
- Claude agents in the repository do the work by default. Codex is prepared but switched off.
- Roles are defined once and do not depend on the provider.
- Scripts find work and models judge it.
- Usage is observed, not restricted.

It agrees with 0032's principles, and it fixes the one place where 0032 is now wrong. 0032's R1 option A,
a hosted single-item lead job, was set aside only on cost. The summary makes it the main optimisation,
and the numbers support that: 6 Architect runs held only lead items, at a median of 923k Opus tokens per
Architect run (0032 §1). A Sonnet lead job of comparable size is about one fifth of that price per token.
That last figure is estimated, not measured. The Stage 3 pilot measures it.

**What this draft adds or changes, in order of consequence:**
1. **Independence when Codex is off.** A187(e), R2 and R6 relied on Codex being *another engine*. In a
   Claude-only workflow that safeguard disappears without anyone noticing. Proposed replacement:
   independent means a run that took no part in the change. Tick checks this from trusted records: the
   reviewing or approving run's ID must not appear among the runs that wrote any commit on that head
   (the ledger and the claims keep those run IDs). Role is not a test, so a Lead that played no part may
   approve another Lead's preparation. Control paths keep the owner's merge. A GPT Monitor or a Codex
   review is a welcome extra, never a requirement. Owner decision D2.
2. **Security before more automation.** F6: hosted jobs do not pin their settings sources. A
   `.claude/settings.json` on a task branch loads in the next fixer job. Adding a lead job before this is
   fixed would widen the exposure. This is Stage 0 work, under the #1038 §9 approval of credential
   isolation.
3. **One reader before new surfaces.** v3 adds an inbox and a monitoring issue, but three readers already
   disagree (F7) and `get_all` truncates silently (F8). Stage 1 makes `snapshot.py` the only reader and
   makes it fail loudly. Only then does a new surface become visible to anyone.
4. **Owner answers cannot be authenticated by login** (F4), because every agent posts as the owner.
   Short of giving agents separate GitHub identities, the fix is a parse rule (§6.2). It catches
   mistakes. It is not a security boundary, and the draft says so.
5. **Append-only entries.** If several agents edit one issue body, they overwrite each other. Inbox and
   monitoring entries are therefore comments. An entry's ID is the ID of its own comment, so two
   entries can never collide. Tick folds the entries into a table in the issue body. Nobody else edits
   that body.
6. **An urgent wake is a hint; Tick decides.** A requester flags an item. Tick checks the trigger
   condition against the snapshot. A requester's claim is never evidence (A197). Because the request
   itself carries no authority, anyone may make one.
7. **Attention without new labels.** The owner asked for agreed attention labels. This draft gets the
   same effect from data. Tick reads the inbox and the monitoring issue in full on every pass. It wakes
   the Lead or the Architect from the entries it counts there, using §6.3 and §6.4. It prints any
   entry with `role:owner` under "Needs the owner" on the board. The board line is the owner's
   attention signal, as `needs/owner` is today. The only label that gains a meaning is `lead-ready`,
   which the hosted lead reuses. Under D4 the owner can still ask for explicit labels instead.

**The summary items this draft keeps:** the role table with its model defaults, the continuous loop, the
state surfaces, the two Monitor modes, the documentation layout, and the twelve flags (each one maps to
a section below). Planning estimates (Architect 1 to 6 runs a day) stay estimates.

## 2. Operating model

Claude repository agents run every role on hosted jobs that Tick starts. Normal operation needs no laptop,
no Codex and no GPT. Three optional additions sit on top of that, and none of them is a dependency:
- an external Claude (local CLI or cloud), for work that needs its tools or hardware;
- owner-started sessions in any role;
- the owner-scheduled GPT Monitors.

Codex integration is kept but switched off (`codex.enabled: false`) until the owner asks for it.

Each run records six things separately: role, provider, model, venue, scope and authorisation. Being
available never authorises a dispatch. A model escalation never widens a role's authority.

## 3. Authority matrix (the single source; STANDING "Who decides" becomes this table)

| Action | Owner | Architect | Lead | Technical reviewer | Design reviewer | Monitor | Builder | Tick |
|---|---|---|---|---|---|---|---|---|
| Fixed constraints, repository settings, required checks, `release: owner`, sound by ear, IDs before release | **decides** | proposes | — | — | — | flags | — | — |
| Merge `.github/**`, role files, AGENTS/CLAUDE/CODEX | **merges** after an independent review | prepares | prepares | reviews | — | reviews (extra) | — | — |
| New design, rule, contract, STANDING or non-Fixed CONSTRAINTS; milestone acceptance; deviation from a task or contract; change beyond a task (A187 a–d) | approves rule changes to roles or setup | **decides** | escalates | findings | — | flags | — | — |
| Approve `merge: architect` work that applies written design (exact head green, nothing High, not its own) | — | may | **approves** | never | never | never | never | merges |
| `tools/lab/**` and docs-only merges (R6, revised by D2) | — | may | **approves** after an independent `Reviewed ok` and a green lab suite | reviews | — | reviews (extra) | — | merges |
| Stuck task, SR7 path grant, SR21 split, `reset_attempts`, re-tier, queue filling, routine in-scope rulings that apply written design | — | covers when the lead is unavailable, or the item is urgent | **decides** | — | — | — | — | applies |
| Approve a routine validation run (for example a workshop `action_required` T0/T1) | — | may | **may**, if delegated | — | — | — | — | — |
| Waive a gate, add a tolerance, skip a test | the required-check list (SR3) | a bounded exception only: named rows, platforms, cap and expiry (CLAUDE.md "How to decide well"), never a required check | never | never | never | never | never | never |
| Design, UI or musical judgement | follow-up review | — | routes it | — | **prepares** | — | — | dispatches |
| Request an urgent Architect run | yes | — | yes | yes | yes | yes | — | **decides** (§6.3) |
| Open docs-correction PRs | — | yes | yes | — | — | **yes** (D5 scope) | — | — |

Every row keeps these rules: the exact head, no self-review or self-approval, pause before refill, and
SR19 (a question blocks only its own task). Every rule maps to an op allowlist in `architect_apply.py`
and to a positive and a negative test (§8).

**One merge-time check.** Tick merges only when all of the following hold at the moment of the merge:
- the full head SHA equals the one approved;
- the approval comes from an eligible run (§1.1);
- the required CI and design verdicts are green at that head;
- no path in the diff is a control path, unless the owner is the one merging.

A push after approval voids the approval. This is how Tick behaves today for approvals. v3 adds the
eligibility and mixed-path tests.

## 4. Roles, venues and capabilities

| Role | Default (provider, model) | Venue | Started by | Reads first |
|---|---|---|---|---|
| Architect | Claude Opus | hosted job; cloud or local session | Tick (batch or urgent); owner | `docs/roles/ARCHITECT.md` |
| Lead | Claude Sonnet, Opus by §6.4 | hosted job (new role in `agent-architect.yml`); owner-started session in any provider | Tick; owner | `LEAD.md` |
| Builder / fixer | Claude by tier (Haiku, Sonnet, Opus) | hosted job; external Claude for `runner: local`; temporary GPT, owner-started | Tick; owner | `BUILDER.md` |
| Technical reviewer | Claude Sonnet | hosted review job | Tick | `TECHNICAL_REVIEWER.md` (was REVIEW.md) |
| Design reviewer | Claude Opus | hosted reviewer job | Tick | `DESIGN_REVIEWER.md` (was REVIEWER.md) |
| Monitor (review, docs) | GPT via ChatGPT | owner schedule | owner | `MONITOR.md` |
| Planner | Claude Fable | owner session | owner | `PLANNER.md` |
| Codex (any role) | Codex | laptop worker | **off** until the owner asks | `CODEX.md`, then the role file |

Venue capabilities:
- **Hosted jobs:** no network except the Anthropic API, no `gh`, no `git push`. They act through
  `actions.json` or a handoff, and trusted scripts carry out those actions.
- **Cloud sessions and the laptop:** they hold the owner's GitHub token. Rulings A195 and A197, and
  §6.2 below, apply to them.

## 5. State surfaces

| Surface | Holds | Written by | Read by |
|---|---|---|---|
| Board #855 | live state: jobs, PRs, queue, presence (local Claude, cloud Claude, Codex), scan status | Tick only | everyone |
| Ledger #856 | one usage and outcome line per run, versioned (§6.7) | trusted scripts; manual lines | Tick, the owner, the Monitor |
| Inbox #265 (repurposed) | operational questions, handoffs, escalations, urgent requests | any role, by comment | snapshot → Tick, Lead, Architect |
| Workflow assessment issue (new, always open) | workflow flags, evidence, change requests, owner-policy flags | any role, by comment | snapshot → Tick, Lead, Architect, the owner |
| Task issues and PRs | work and its review evidence | as now | as now |

**Entry grammar** (one parser for both issues). A new entry is a comment whose first line is
`New: <kind> <severity> <priority> role:<architect|lead|either|owner> refs:#a,#b head:<sha7> next-check:<ISO>`.
The entry's ID is the comment's ID, which Tick shows as `IB-<id>` or `WA-<id>`.
- **Updating an entry:** post a comment `Update IB-<id>: <status> [claim:<epoch>] [evidence:<link>]`.
- **Status words:** OPEN, IN PROGRESS, WAITING, RESOLVED, DEFERRED. RESOLVED or DEFERRED counts only
  with an evidence link to the ruling, review, merge or result. Tick strikes the row and keeps it in
  the table's history.
- **Assessment entries** also carry `owner-review:yes|no` (a change to roles, setup or usage policy) and
  a disposition.
- **Body table:** Tick renders it, including the last action and the next check. A malformed entry is
  listed under "unparsed"; it is never dropped.
- **Duplicates across surfaces:** a question lives on its item. The inbox links to it and does not copy
  it.

## 6. Contracts

**6.1 Claims.** One claim record per item:
`Claim: <item> epoch:<n> holder:<role>/<provider>/<venue>/<session> expires:<ISO> [releases:<epoch>]`.
- The latest epoch wins. A release or a takeover posts epoch n+1.
- Tick records the claims for its own jobs. Manual sessions post their own claims. The worker and Tick
  both read the same library function.
- A claim on a stale heartbeat (two renew periods missed) is a flag. Taking it over is an explicit Lead
  or Architect act that keeps the branch, the PR and the evidence.
- **Fencing:** `architect_apply`, `publish` and the merge refuse any consequential op from a holder
  whose epoch is no longer current.
- Claims Tick issues for its own jobs are posted by the App and are trusted. A manual session's claim
  is posted under the owner's login, so it has the same limit as §6.2: it guards against mistakes, not
  against impersonation.
- **Reciprocal recovery:** each Lead or Architect run first lists the other role's items that are IN
  PROGRESS with expired claims, and the dispatches that failed. It takes them over or re-requests them.
- This fixes F2. It also covers the 5-hour idle threshold for temporary GPT builders. That threshold
  raises a flag; it never reclaims work by itself. It excludes pending CI and dependency waits.

**6.2 Owner answers.** Tick treats a comment from the owner's login as an owner answer only if both hold:
1. it carries no agent signature line (`Signed: <role-name>` other than the owner's) and does not start
   with a generated marker; and
2. it answers an open `Owner question:` on the same item.

A comment headed "Recorded on behalf of the owner" is owner **direction**. It is not an answer to a gate
question unless the owner confirms it. Agents never write answer-shaped text for the owner.

The same rule applies to closes: an item closed from the owner's login counts as an owner answer only
when Tick finds no agent comment posted with the close.

This is a convention that catches mistakes, not authentication (F4). While every session shares the
owner's login, no owner gate is protected against an agent that ignores the rules. The real fix is
separate GitHub identities for cloud sessions and ChatGPT (D3-b). This draft makes D3-b a precondition
for Stages 6 and 7, which put more sessions on that login.

**6.3 Urgent wake and recovery.** Anyone may post an inbox entry of kind `urgent` with links and a
reason. Tick starts **one** scoped Architect run only if the snapshot shows both of these:
- fewer than 3 build or fix jobs active, together with at least 2 distinct Architect-only items that are
  actionable (excluding pending CI, live fixers and dependency waits); **or** a blocked lane, pipeline
  or Tick failure that is classified as such;
- no live lock, no pause, and no provider cooldown.

The run may skip the minimum gap and the daily count. Repeats are prevented by deduplication: one
urgent run per set of items and heads, until that state changes. There is no daily ceiling. A fourth
urgent run in one ET day raises a monitoring flag, to be looked at, and is not blocked. Tick records
why each run fired and whether the item cleared.

**Tick failure is not an urgent wake.** Tick cannot judge its own failure. The watchdog workflow, called
by the external cron, detects that no trusted Tick has completed for over 30 minutes. It then:
1. re-runs Tick once;
2. if that fails, posts a `role:owner` inbox entry with the failing run.

An owner-started session recovers from there with the same claim semantics. Tests cover a watchdog
call while Tick is healthy (no op), one failure (re-run) and two failures (entry posted once).

**6.4 Lead dispatch and model choice.** Tick wakes the hosted lead only for items the snapshot
classifies as **actionable**, drawn from:
- `needs/lead`;
- inbox entries with `role:lead` or `role:either`;
- stuck items.

The snapshot gives every `needs/*` item one class: actionable ruling or review; struggling (attempts
used, or a concrete blocker); CI pending; fix in progress; waiting on a dependency; stale or failed.
Only the first two classes wake anyone.

It uses the existing batch and wait timers with the lead's own block in `config.json`. If the lead job
fails to launch twice, or the lead is switched off, the items go to the Architect's next run.

The lead hands scoped build work to builders by filing task issues (`create_issue`). It does not
build.

The model is Sonnet. Tick picks Opus when any of these is true:
- the item has used 2 or more attempts or fix rounds;
- it carries an `escalate: opus` request from a lead run;
- it is classified as workflow recovery.

There is no AI router. The lead acts only through `actions.json`. Its op allowlist is the Lead column of
§3. Lead items go to the Architect only when one of these holds:
- the lead job has failed twice;
- the item is Architect-only;
- the lead is switched off.

**6.5 External execution** (R4, narrowed by C3.4; pilot in Stage 6).
- `codex_worker.py` becomes `lab_worker.py`. A Claude adapter (`claude -p`) is on by default; the Codex
  adapter is off.
- It runs only assignments Tick wrote. It reports a typed outcome: offline, launch, auth, limit or ok.
- Its presence is per venue and is shown on the board.
- **Assignment.** Tick assigns a role to an available venue per item. Examples: a local Architect for
  an item that needs the laptop; a cloud Lead when hosted jobs are down. A venue is not tied to one
  role.
- **Deadlines and parking.** Work placed on the laptop has a start deadline. When the deadline passes,
  work that a hosted job can do falls back to a hosted route. Work that truly needs the laptop or the
  owner is **parked** as WAITING. It holds no hosted slot and blocks no other task.
- **Credentials.** The worker holds the GitHub credentials. It starts each model process with no GitHub
  token in its environment, and it publishes the result itself. This is the hosted two-job split,
  applied on the laptop. A cloud session still uses the owner's token until D3-b is done.
- **Cloud route.** A cloud Claude route is used only after a validated trial (0032 §8).

**6.6 Cross-repository bridge and the workshop** (B1, R7; Stage 7, after the workshop's V5). It works by
pull:
- The Lab posts request records: ID, repository, task, allowed paths, depends, and the requesting
  run's ID. Each request is deduplicated by its ID, and a replay is ignored.
- The receiving repository's trusted script validates each record and files its own task.
- Results come back as the SHA and CI links, read by polling.
- GC-2's read-only fetch also grows into allowlisted evidence collection: workflow-dispatch results,
  logs and artifacts of named workflows.
- No model job holds a write token for another repository.

Headless joins after the workshop has run the bridge for a week without error.

**Workflow experiments** run in the workshop first (R7): a hypothesis, the runs and the result. They
then come to the Lab as an ordinary control-path PR that cites those runs, with an independent review
and the owner's merge.

**6.7 Ledger v3.**
- Every line gains `venue` (hosted, cloud, local, chatgpt) and `pool` (claude, codex,
  chatgpt-subscription). The line already has `event_id` and `engine`; it also records `model`.
- An unknown value is `null`, never `0` (A189).
- A `v3` checkpoint starts at the activation SHA and timestamp.
- Earlier checkpoints are frozen in one archive comment that the ledger links to.
- Claude totals never include other pools. An all-engine view shows its denominator.
- No limits are derived from these numbers.
- `gpt-lead` becomes `codex-lead`. Old signatures still parse.
- Lines also carry `duration`, `escalation` (the reason a lead was given Opus) and `by_model`, so that
  usage by Opus subagents is attributed to the run that called them.
- The archive comment keeps each earlier period's start, end and totals as they stood. Runs that cross
  a boundary are counted in the period they started in.
- Codex usage monitoring (B4) is a nonblocking research task, filed after the package is accepted.

**6.8 Monitor** (MONITOR.md; owner-scheduled, not a dependency).
- **Both modes may:** comment on issues and PRs; post entries to the inbox and assessment issue; open
  docs-correction PRs (on non-control paths these merge by their normal class, on control paths the
  owner merges); request an urgent wake.
- **Both modes may not:** apply or remove labels; approve; merge; rule; edit the board or a rendered
  table; create authority.
- They fix stale state by fixing its source, through an inbox entry or a PR.
- **Review mode:** reviews eligible heads that have no adequate review. Adequate means a
  `Reviewed <sha7>` or `Changes requested:` from an eligible run at that exact head. It looks at a head
  again only when there is new evidence. It signs `gpt-monitor-review`.
- **Docs mode:** reconciles docs against merged PRs and rulings since its last run. Its cursor is the
  merge SHA recorded in its last WA entry, so a run that ends early is picked up again by the next. It
  does no PR reviews. It signs `gpt-monitor-docs`.
- **Concurrency:** docs mode works on a branch per topic and checks for open PRs on the same files
  before it opens another.

**6.9 Owner-started and temporary sessions.**
- Any provider may run any role for a named scope. It posts a claim (§6.1) and signs with the role
  and provider (for example `claude-lead (cloud)` or `gpt-builder`).
- When it ends, it releases its claim and leaves an AGENTS.md handoff: PR, branch, head, tests, blockers
  and next steps.
- Such a session gets no permanent authority.
- GPT builders take only independent, nonurgent tasks that their runtime can actually execute.

## 7. Documents (the "draft for new docs")

One definition for each role. Every cross-role rule appears once, in AGENTS.md or STANDING. Provider
files say only how to load a role.

| File | Target size | Holds |
|---|---|---|
| `AGENTS.md` | about 70 lines | the universal rules (labels, merges, control paths, devices, realtime, facts, SPDX, no force-push); the role index (role → file); the handoff template; "How to decide well" (moved from CLAUDE.md, since it binds every role) |
| `CLAUDE.md` | about 30 lines | Claude entry: the trigger map (`architect:run`, `lead:run`, `build: #N`, `review: technical`, `review: design`, `planner: v3`); how to run as a hosted job versus a cloud session (branch `claude/…`, noreply author); subagent and model choice; the venue limits of hosted jobs |
| `CODEX.md` | about 20 lines | Codex and GPT entry: "disabled until the owner asks"; how to load a role; signatures (`codex-lead`, `gpt-*`); tool limits (the read-only sandbox note) |
| `docs/roles/{ARCHITECT,LEAD,BUILDER,TECHNICAL_REVIEWER,DESIGN_REVIEWER,MONITOR,PLANNER}.md` | each under 60 lines | the same skeleton: **Purpose**, **Authority** (a link to the §3 rows only), **Inputs** (pack or snapshot), **Steps**, **Outputs and ops**, **Hand-offs**, **Venue notes** |
| `docs/workflow/STANDING.md` | about 100 lines | the SRs, cut and renumbered only where they become empty; "Who decides" = the §3 matrix |
| `docs/workflow/AUTOMATION.md` | as now | the mechanics: Tick, snapshot, surfaces and grammar (§5), claims, wakes, urgent, ledger |
| `proposals/0027`, `0028`, `0032` | unchanged | each gets one "Superseded by 0034 §…" line at the top |
| `docs/context/planner/*` (runs 1 to 3), `03_PLANNER_REVIEW.md` | | moved to `docs/archive/` |

The rewrite is one PR, with stub redirects at the two renamed reviewer files for one version. Before the
owner merges, an independent session checks that no live rule was lost (0032 §5.3).

## 8. Staged activation (each stage: an owner yes, then tasks; flag-gated, with a rollback)

| Stage | Contents | Acceptance (trusted, deterministic) | Rollback |
|---|---|---|---|
| 0, fixes already authorised (not v3) | F6: pass `--setting-sources user` in **every** model job (architect, review, reviewer, build, fix, probe); the harness plants user settings as root (A195/A197); add `.claude/**` to `control_paths` and `never_dispatch_paths`. F8: `get_all` raises when it reaches the cap unless the caller opts in. Authority: #1038 §9 ("credential isolation", "Tick reliability … failure recovery") and B2 ("continue unrelated work already authorized"). The owner may move either into Stage 1 instead | for each job type, a trusted probe checks that a hook planted on the branch in `.claude/settings.json` and `.claude/settings.local.json` does not run, and that only the planted user settings loaded; a truncation test | revert the PR |
| 1, observe (read-only) | `snapshot.py` runs in **shadow** next to the three old readers and logs differences. It reads #265, the assessment issue and unlabelled open items, paginates, classifies items (§6.4), and shows scan status on the board. After 48 hours without differences it becomes the only reader. MONITOR.md and the assessment issue go live; the Monitor only comments and reviews, so it needs no claims | tests: pagination over 2 pages; a missing label; a malformed entry; an API error shows "scan failed", never an empty queue; a stale claim; a failed dispatch; changes since last seen; each item class in §6.4 | `snapshot.enabled: false` |
| 2, identity and accounting | claims library (§6.1); owner-answer rule (§6.2); ledger fields and the `v3` checkpoint definition (§6.7); the `codex-lead` rename | tests: release then re-claim, a stale heartbeat, simultaneous owner and Tick claims, a forged owner answer (agent-signed) rejected, a historical `gpt-lead` line parsed, `null` never turned into `0` | flags per feature |
| 3, hosted Claude lead (**v3 activation**) | the `lead` role in `agent-architect.yml` and the config block; the lead pack and op allowlist; model selection; Tick routes lead items to the lead first; **the docs cutover PR (§7) merges at the same time** | tests: each §3 Lead-column op accepted; each Architect-only op rejected; the design reviewer may add `needs/lead` (F11, in its own allowlist); the merge-time check (§3) rejects a push after approval, an approver that took part in the change, and a mixed control-path diff; Opus is chosen on attempts ≥ 2; usage by Opus subagents is attributed in `by_model`; the design reviewer is still dispatched automatically on `needs/design-review`. Pilot numbers over one week: lead items resolved, tokens per item against the Architect baseline, and any High found after a lead approval (the A187 overturn test) | `lead.enabled: false` returns to R1-B, with all later rules unchanged |
| 4, urgent and recovery | §6.3 | tests: the trigger fires only when its condition holds; the excluded cases (pending CI, live fixer) do not fire it; deduplication; the fourth-run flag; the reason is recorded; the three watchdog cases | `urgent.enabled: false` |
| 5, temporary roles | §6.9 docs and claims for owner-started and GPT sessions; the 5-hour idle flag | test: the idle flag is raised and never reclaims | docs only |
| 6, external Claude (needs D3-b) | §6.5 worker pilot; per-venue presence on the board | an end-to-end local `claude -p` assignment; no GitHub token in the model's environment; offline falls back by the deadline, and laptop-only work is parked; each typed failure is shown | `worker.claude.enabled: false` |
| 7, cross-repo | §6.6 | after workshop #103 and V5; request dedup and path rejection tests in both repositories | bridge off |
| Codex | re-enabled only when the owner asks; its adapter and instructions are tested in the workshop first (R7) | | |

**Activation boundary.** v3 is "partially active" from the Stage 1 merge and "active" from the Stage 3
merge SHA. The `v3` ledger checkpoint starts there. Each stage's merge is recorded in RULINGS.

## 9. Decisions for the owner (answer per number)

| # | Question | Recommendation | Alternative |
|---|---|---|---|
| D1 | Replace R1-B with the hosted Claude lead (Stage 3), piloted for a week? | **Yes.** It is the summary's main optimisation, and the numbers decide whether to keep it | keep R1-B |
| D2 | Without Codex, does "independent" mean a different session and role (not a different engine)? And may R6 merges happen on an independent hosted `Reviewed ok`, a Lead approval and a green lab suite? | **Yes.** Control paths keep the owner's merge; a GPT or Codex review is an extra | keep R6 tied to Codex (no R6 merges while Codex is off) |
| D3 | Owner answers: (a) the parse convention of §6.2, or (b) also give ChatGPT and cloud sessions a separate GitHub identity? | **(a) now; (b) before Stages 6 and 7.** Until (b), no owner gate is protected against an agent that breaks the rules | (b) first |
| D4 | Surfaces: repurpose #265 as the inbox, open one new workflow assessment issue, use the comment-entry grammar, add no attention labels? | **Yes** | separate labels per surface |
| D5 | Monitor scope as in §6.8 (no labels, no approvals, docs PRs only)? | **Yes** | let the Monitor remove stale labels |
| D6 | Urgent wakes: the §6.3 trigger, deduplicated, with no daily ceiling (a fourth run in a day only raises a flag)? | **Yes** | a hard daily cap |
| D7 | Accept the package once; stages then proceed in order as each meets its acceptance. Your merge of each stage's control-path PR is that stage's gate | **Yes.** Stage 0 proceeds now under #1038 §9 | a separate yes before each stage |

Settled without asking (inside the existing direction):
- the name "Workflow v3" (v1 was 0002/0004, v2 was 0027);
- the file renames;
- the Lead's model rule;
- the ledger fields;
- Codex off;
- no usage limits.

## 10. What would overturn this

- The lead pilot resolves fewer than half of its items without the Architect, or costs more per item
  than the Architect baseline. Then go back to R1-B.
- A High is found after a lead approval. Then review that approval class again (as for A187).
- Stage 1's readers disagree on real data for more than a day. Then stop before Stage 2.
- The workshop's V2/V5 shows a boundary failure that also applies to the lab. Then Stage 0 grows before
  anything else moves.

## Appendix A. #1142 checklist → section

| Checklist line | Covered by |
|---|---|
| A1–A3, A8–A9 (entrypoints, Codex identity, protected merge) | §3, §4, §7 |
| A4–A7, A22–A23 (triggers, Planner authority) | §7 (`planner: v3`, PLANNER.md); v3/README authority |
| A10–A12, B4, B12 (lead role, claims, manual claims) | §6.1, §6.4, §6.9 |
| A13–A15, B9 (Architect role, routing, urgent, queue floor) | §3, §6.3; the queue floor stays at 18 and pause comes before refill |
| A16–A17, B13 (builder venues, GPT builders, DEV_RUN) | §4, §6.9, §7 |
| A18–A21, B2, C7–C9 (reviewers, independence, #1125 routing, F11) | §1.1, §3, D2; F11 is fixed in the design reviewer's own pack and allowlist, tested in Stage 3 |
| A24, B28 (acceptance and tests) | §8 |
| B1, B5, B6 (STANDING) | §3 replaces "Who decides"; §7 |
| B3, B25 (SR4, cross-repo, settings) | §6.6, Stage 0 (F6) |
| B7–B11 (AUTOMATION) | §5, §6.2, §6.3, §6.7 |
| B14–B19 (DEV_RUN provenance, README, CURRENT, PRIORITY, ROADMAP, RULINGS) | §6.2, §7; CURRENT keeps no per-run entries (R5) |
| B20–B23 (0027, 0028, 0032) | §7 supersession lines |
| B24, B27 (tools/lab parity) | F1–F11 → Stages 0 to 3 |
| B26 (owner-only constraints) | unchanged; §3 row 1 |
| C1–C6 (#1125 role text) | replaced by §3 and §4 (it assumed Codex-first) |

## Appendix B. Independent review of this draft (Codex, gpt-6.2-sol, read-only, 2026-12-02)

Codex was given the owner's direction comments, 02 and this draft, and returned 29 findings. Its verdict
was "revise before owner acceptance". This text already has the changes.

**Adopted:**
- 1.2: park work that only the laptop can do; assign roles to venues per item.
- 1.3 and 1.8: the workshop as the path where workflow changes are tried and promoted; evidence fetch.
- 1.6: inbox fields and resolution with evidence.
- 1.7 and 1.13: item classes; waking only on actionable items; reciprocal recovery.
- 1.10 and 1.11: handoff when a session ends; ledger totals and attribution.
- 1.12: the lead delegates by filing tasks.
- 2.15: F11 sits in the design reviewer's allowlist, not the lead's. The draft was wrong.
- 2.16: Tick no longer judges its own failure; the watchdog does.
- 2.18: an entry's ID is its comment's ID.
- 3.19: no daily ceiling on urgent runs.
- 3.20: independence now means taking no part in the change, not a different role.
- 3.21: one acceptance for the package; no single-PR limit for the Monitor.
- 4.24: fencing of claims.
- 4.25: eligibility from trusted run IDs.
- 4.26: the merge-time check.
- 4.27: the boundary of an Architect exception.
- 4.29: a settings probe in every job type.

**Kept, with the limit stated:**
- 4.22: owner answers. The shared login makes real authentication impossible without D3-b, so the
  draft now says that plainly and makes D3-b a precondition for Stages 6 and 7.
- 4.23: the worker's credentials are split. A cloud session keeps the owner's token until D3-b.

**Not adopted:**
- 1.1: Stage 0 is not authorised. It is: #1038 §9 and B2's "continue unrelated work". The owner can
  move it (D7).
- 1.5: explicit attention labels. Data does the same job (§1.7). D4 offers labels as the alternative.
- 1.9: the Monitor removing stale labels. D5 offers it as the alternative.
- 2.14: the Monitor before claims. The Monitor in Stage 1 only comments and reviews, and the reader
  runs in shadow first.
- 2.17: Codex shown as a role. Its row is there only as the off switch.
- 4.28: urgent requests from anyone. A request carries no authority, because Tick checks the condition
  itself.

Signed: claude-architect, 2026-12-02
