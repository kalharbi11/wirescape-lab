<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0034: Workflow v3, Claude-first, provider-neutral roles (final proposed text)

**Status: ACCEPTED (owner, 2026-12-02, #929).** The owner accepted this note and the recommended answers
to D1–D11 (§9). Stages switch on as their acceptance tests pass (§8.1). The #929 HOLD is lifted for the
build plan of §8.2; the product pause ends when the Stage 0 workflow PR (S-A) merges (D9). The Architect
drafted this note (PR #1156); the Planner review run (Fable, 2026-12-02) revised it (PR #1162).

**Inputs:** the [decision log](../docs/context/planner/v3/01_DECISION_LOG.md) (cited as A1…E), the
[verified state](../docs/context/planner/v3/02_VERIFIED_STATE.md) (facts F1…F23; F14 to F23 were added by
the Planner run), [0032](0032-workflow-revision.md), A187, the owner's consolidated summary on #929
([7336241451](https://github.com/kalharbi11/wirescape-lab/pull/929#issuecomment-7336241451), "the summary"),
and two owner directions given in the Planner session on 2026-12-02 ("session direction"):
1. Speed matters now. Work that implements the workflow goes first and should fill the builder slots.
   Work the workflow does not need moves later and runs next to ordinary product tasks.
2. A Raspberry Pi 5 (4 GB) will run a Claude CLI all the time. It is the primary external runner and
   needs no owner authorisation per use. The Windows laptop is not always on and needs the owner's
   authorisation. Each gets its own trigger and its own status line on the board. Repository agents
   must be able to request and use both without the owner. The owner sets the Pi up after the docs are final.

Later owner direction wins: C3 to C6 replace the Codex-first parts of B1 and B4.

## 1. What v3 is

Four pillars, all from the summary:
- Claude agents in the repository do the work by default. Codex is prepared but switched off.
- Roles are defined once and do not depend on the provider.
- Scripts find work and models judge it.
- Usage is observed, not restricted.

The main optimisation is a hosted Lead on Sonnet that takes routine operations, so that Opus Architect
runs are spent on design authority (C6). The evidence: 6 of 36 Architect runs held only lead items, and
an Architect run has a median of 923k tokens (0032 §1). What a lead run costs is **unmeasured**. The
Architect draft said "about one fifth"; that number has no source in `facts/` and is removed. The Stage 3
pilot measures it (§6.4).

What the Planner changed in the Architect's draft, with reasons, is in Appendix C. In short:
1. The stages are no longer a strict sequence. The Lead does not depend on the snapshot consolidation
   or on the claims library, so those no longer stand in front of it (§8).
2. The urgent wake is not a new mechanism. Tick already has a starved wake (F16); v3 widens its
   condition and removes its gap (§6.3).
3. Owner answers get a trusted signal that exists today: GitHub records which app posted a comment
   (F14, §6.2).
4. "Control path" meant two different things. It is now two classes (§3.1).
5. Independence is stated as what the code can enforce (§3.2).
6. The external venues are the Pi and the Windows laptop, with different authorisation (§6.5).

## 2. Operating model

Claude repository agents run every role on hosted jobs that Tick starts. Normal operation and recovery
need no Pi, no laptop, no Codex and no GPT (C3.4). Four optional additions sit on top, and none is a
dependency:
- the Pi 5 worker, always on, for work that needs a network, `gh`, or a branch on a protected path;
- the Windows laptop worker, only while the owner runs it, for Windows-only work;
- owner-started sessions in any role (cloud or local);
- the owner-scheduled GPT Monitors.

Codex integration is kept but switched off (`codex.enabled: false`) until the owner asks (C3.1).

Each run records six things separately: role, provider, model, venue, scope and authorisation. Being
available never authorises a dispatch. A model escalation never widens a role's authority (C4).

## 3. Authority matrix (the single source; STANDING "Who decides" becomes this section)

| Action | Owner | Architect | Lead | Technical reviewer | Design reviewer | Monitor | Builder | Tick |
|---|---|---|---|---|---|---|---|---|
| Fixed constraints, repository settings, required checks, `release: owner`, sound by ear, IDs before release, who runs | **decides** | proposes | — | — | — | flags | — | — |
| Protected paths (§3.1) | **merges** after an independent review | prepares | prepares | reviews | — | reviews (extra) | — | never merges them |
| Architect-only items: (a) a result that differs from the task or contract; (b) a change beyond its task; (c) a new design or rule; (d) milestone acceptance (A187 a–d). Includes the design record (§3.1) | approves changes to roles or setup | **decides** | escalates with a prep | findings | — | flags | — | routes |
| Approve a `merge: architect` PR that applies written design (exact head green, nothing High) | — | may | **approves** | never | never | never | never | merges |
| Lab tooling and other docs (§3.1; R6 as revised by D2) | — | may | **approves** lab tooling | reviews | — | reviews (extra) | — | merges |
| Stuck task, SR7 path grant, SR21 split, `reset_attempts`, re-tier, `Merge main:`, queue filling, in-scope rulings that apply written design | — | covers when the Lead is off or its job failed twice | **decides** | — | — | — | — | applies |
| Approve a routine validation run (for example a workshop `action_required` T0/T1) | — | may | **may**, if delegated | — | — | — | — | — |
| Waive a gate, add a tolerance, skip a test | the required-check list (SR3) | a bounded exception only: named rows, platforms, cap and expiry; never a required check, and never to pass a PR that is failing the gate (0017 §1 rule 2) | never | never | never | never | never | never |
| Design, UI or musical judgement | follow-up review | — | routes it | — | **prepares** | — | — | dispatches |
| Ask for a session on the Pi (§6.5). Windows work is asked for by a task with `runner: windows` | yes | yes | yes | — | — | — | — | **decides** |
| Open docs-correction PRs | — | yes | yes | — | — | yes (D5) | — | — |

Every row keeps these rules: the exact head, no self-review or self-approval, pause before refill, and
SR19 (a question blocks only its own task). "How to decide well", the Fixed constraints, never-loosen,
the devices rule and the realtime rule are unchanged.

### 3.1 Path classes (one table; a mixed diff takes the strictest class in it)

| Class | Paths | Who merges | What the merge needs |
|---|---|---|---|
| Protected | `.github/**`, `.claude/**`, `docs/roles/**`, `AGENTS.md`, `CLAUDE.md`, `CODEX.md` | the owner | an independent review at the exact head |
| Lab tooling | `tools/lab/**` | Tick | `merge: architect`; an independent `Reviewed <sha7>: ok`; the lab suite green; an approval by the Lead (by the Architect when the item is Architect-only) |
| Design record | `proposals/**`, `docs/workflow/STANDING.md`, `docs/context/CONSTRAINTS.md`, `docs/workflow/milestones/**` | Tick | written by the Architect in its run, or approved by the Architect |
| Other docs | any other docs-only diff | Tick | an independent `Reviewed <sha7>: ok` and green checks (R6, SR13) |
| Product | everything else | Tick | the task's merge class |

Why two classes where there was one: `config.json` lists `tools/lab/**` under `control_paths`, R2 has the
owner merge "control paths", and R6 lets Tick merge `tools/lab/**`. Both rulings are right only if
"protected" and "lab tooling" are different sets. The draft's merge-time check ("no control path unless
the owner merges") would have stopped every R6 merge. `control_paths` in config stays as it is: it means
"always `merge: architect`". A new key `owner_merge_paths` holds the protected class.

One thing is unchanged on purpose: the Architect's own run docs merge on green with no second review
(F18). They are the record of its rulings, and `architect_doc_paths` limits what they may contain.

"Tick merges" means the PRs Tick tracks: task PRs and a run's own docs PR. A PR that a session or the
Monitor opened is merged by the owner, or by an Architect session after an independent review (F18).
A Fixed item in CONSTRAINTS needs the owner whatever the path class says; no code checks this.

### 3.2 Independence and the merge-time check

**Independent** means: the reviewing or approving run wrote no commit on that head.

What enforces it, by where the work was written:
- **Hosted work.** The builder, the reviewers, the Lead and the Architect are separate Actions runs,
  and each role can only use its own op list (`architect_apply.py`). So a hosted approval is
  independent by construction. What is missing today is the role in the record: Tick cannot tell an
  Architect approval from any other App comment (F15). v3 adds a role marker that only the trusted
  apply step writes, and Tick accepts an approval only from the roles `architect` and `lead`. The marker can be
  trusted for two reasons. The apply step refuses any model-written comment that contains it, as it
  already refuses one that starts `Approved for merge`. And only the `approve` op sets the
  `architect-approved` label. The Lead's op list cannot remove `needs/architect`, so the Lead cannot
  clear that label and then approve.
- **Session work** (a cloud or local session, the Monitor, Codex). Tick never merges such a PR (F18).
  It is merged by the owner, or by the session's own role authority for the design record. Sessions
  share the owner's login, so Tick cannot tell two sessions apart. The rule is therefore a convention:
  a session never approves or merges code another session wrote without an independent review by a
  hosted run or a different provider. A session may approve hosted work as it does today, with
  `Approved for merge <sha7>` and the `architect-approved` label, signed. Protected paths always wait for the owner.

**Merge-time check.** Tick merges only when all of these hold at the moment of the merge:
- the full head SHA is the one approved. A verified merge of `main` keeps the approval, as today, and
  the verdict must be green again at the new head;
- where the path class or the task asks for an approval (§3.1), that approval is from the App with the
  role marker `architect` or `lead`, or from the owner's login (the owner, or an Architect or Lead
  session, as today); a Lead approval is not on an Architect-only item;
- the required CI and design verdicts are green at that head;
- no file the PR really changes is in the protected class. Today the path classes are checked only when
  the task block is parsed (F19).

A cross-engine review found real defects that the author missed (0032 §1, #1054). With Codex off that
benefit is optional, not lost: a GPT Monitor or an owner-started Codex review is a welcome extra on
protected paths. It is never a requirement.

## 4. Roles and venues

| Role | Default (provider, model) | Started by | Reads first |
|---|---|---|---|
| Architect | Claude Opus | Tick (batch, wait, starved); owner | `docs/roles/ARCHITECT.md` |
| Lead | Claude Sonnet; Opus by §6.4 | Tick; owner | `LEAD.md` |
| Builder / fixer | Claude by tier (Haiku, Sonnet, Opus) | Tick; owner (`build: #N`) | `BUILDER.md` |
| Technical reviewer | Claude Sonnet | Tick | `TECHNICAL_REVIEWER.md` (was REVIEW.md) |
| Design reviewer | Claude Opus | Tick | `DESIGN_REVIEWER.md` (was REVIEWER.md) |
| Monitor (review, docs) | GPT via ChatGPT | owner schedule | `MONITOR.md` |
| Planner | Claude Fable | owner | `PLANNER.md` |
| Any role on Codex | Codex | **off** until the owner asks | `CODEX.md`, then the role file |

| Venue | What it is | Who may start work there | Can do | Cannot do |
|---|---|---|---|---|
| `hosted` | GitHub Actions job | Tick | every role; the model step has no `gh`, no push, and acts through `actions.json` or a handoff | protected-path branches; use the network (a firewall on build jobs; tool rules only on the Architect workflow, F20) |
| `pi` | Raspberry Pi 5, 4 GB, always on | Tick, with no owner step | sessions that need a network or `gh`; branches on protected paths (the owner still merges); `runner: pi` tasks | Windows tests; large C++ builds (unmeasured, §6.5); audio or MIDI devices |
| `windows` | the owner's laptop | Tick, **only while the owner runs the worker** | `runner: windows` tasks; Windows-only checks | anything while the owner has not started it |
| `cloud` | a Claude cloud session | the owner | any role the owner names | run unattended (not validated, C3.4) |

A venue is not a role and not an authorisation. The role's authority is the same in every venue.

## 5. State surfaces

| Surface | Holds | Written by | Read by |
|---|---|---|---|
| Board #855 | live state: jobs, PRs, queue, one presence line per venue, scan status, "Needs the owner" | Tick only | everyone |
| Ledger #856 | one usage and outcome line per run (§6.7) | trusted scripts; manual lines | Tick, the owner, the Monitor |
| Inbox #265 (repurposed) | questions, handoffs and escalations that have no item of their own | any role, by comment | Tick → the Lead's and Architect's packs |
| Workflow assessment issue (new, always open) | workflow flags, evidence, change requests | any role, by comment | Tick → packs, the owner |
| Task issues and PRs | work and its review evidence | as now | as now |

**Entry grammar** (one parser for both issues; trimmed from the draft, see Appendix C item 7):
- A new entry is a comment whose first line is `New: <question|handoff|flag> role:<architect|lead|owner>`
  with optional `urgent` and `refs:#a,#b`. The rest of the comment is free text.
- The entry's ID is its comment's ID. Tick shows it as `IB-<id>` or `WA-<id>`.
- To close an entry, comment `Update IB-<id>: resolved <link>` or `Update IB-<id>: deferred <link>`. The
  link points to the ruling, review, merge or result. Without a link the entry stays open. On the
  assessment issue the ID reads `WA-<id>`. Tick reads entries only from trusted authors, as it does
  every comment.
- Tick folds the entries into a table in the issue body and nobody else edits that body. A malformed
  entry is listed under "unparsed"; it is never dropped.
- A question about one item lives on that item. The inbox links to it and does not copy it.
- An entry with `role:owner` is printed under "Needs the owner" on the board. That board line is the
  owner's attention signal. No new label is added (D4).
- Tick reads only the comments newer than the last one it folded, and keeps the open entries in its
  state. An always-open issue otherwise reaches the 1,000-item read limit (F8).

## 6. Contracts

**6.1 Who holds an item.**
- **Hosted runs:** Tick puts an item in at most one live pack. `architect_apply` already refuses an
  approval of an item outside the run's pack and of a head that has moved (F15). That is the fencing
  hosted work needs, and it exists.
- **The Lead and the Architect may run at the same time.** Their packs are disjoint, and the workflow
  already runs different roles concurrently (F15).
- **Sessions a person starts** read the board first and leave items in a live pack alone.
- **Hand-started builders** keep today's claim comment
  (`Claimed: builder/<provider>; <UTC>; expires <UTC>; branch: …`), which Tick already releases and
  supersedes.
- **External workers** (§6.5) need more, because a second trusted writer appears. One claim record per
  assignment: `Claim: <item> epoch:<n> holder:<role>/<provider>/<venue> expires:<ISO>`. Only Tick writes these records, so two holders can never pick the same epoch: a worker asks and Tick
  writes. The latest epoch wins; a release or takeover posts epoch n+1; `architect_apply`, `publish` and the merge refuse
  an op from a holder whose epoch is no longer current. A stale claim (two renew periods missed) is a
  flag. Taking it over is an explicit Lead or Architect act that keeps the branch, the PR and the
  evidence. The five-hour idle threshold for temporary GPT builders also only raises a flag (B4).
  This library is built with the worker, not before the Lead (Appendix C item 3). It also fixes F2.
- **Recovery:** each Lead and Architect pack starts with the stale and failed items: an expired
  claim, a dispatch that failed, a verdict that is stuck. The run takes them over or re-requests them.

**6.2 Owner answers.** Tick treats a comment or a close from the owner's login as owner-typed only if
all of these hold:
1. GitHub's `performed_via_github_app` field is empty. Cloud Claude sessions post through the app
   `claude` and ChatGPT posts through `chatgpt-codex-connector`; a comment typed on github.com has no
   app (F14). This is trusted state, not a convention.
2. It carries no agent signature line (`Signed: <role name>`) and does not start with a generated marker.
   This catches a local CLI session, which posts with the owner's token and shows no app (F14).
3. For an answer to a gate question: it answers an open `Owner question:` on the same item.

A comment headed "Recorded on behalf of the owner" is owner **direction**. It is not an answer to a gate
question until the owner confirms it on github.com. Agents never write answer-shaped text for the owner.

What is left open: a local CLI session that omits its signature still looks like the owner. The Pi and
the Windows worker would add many such posts. They therefore get their own GitHub identity before they
go live (D3-b, §6.5). Two things are unverified. A builder has no network, so V3-11 codes the cautious rule and a session
samples both and files the result in `facts/` before W1 trusts a close: that GitHub Mobile shows no app,
and that a close event carries the same app field as a comment. Until the second is shown, a close
counts as the owner's only when no agent comment came with it.

**6.3 Who is woken, and when.** Tick gives each open `needs/*` item, inbox entry and tracked PR one class:

| Class | Examples | Wakes |
|---|---|---|
| actionable | a ruling or review that waits; a green `merge: architect` PR with an independent review | its role |
| stale or failed | an expired claim, a failed dispatch, a stuck verdict, a task that used its attempts | the Lead |
| waiting | CI pending, a fixer running, a dependency open | nobody |

- **Which role.** An item is for the Architect when it carries `needs/architect`, or when its diff
  touches the design record (§3.1). Everything else actionable is for the Lead. The Lead moves an
  Architect-only item across by swapping the label and adding a short prep. The snapshot cannot judge
  A187 (a) to (c); the label is the trusted record of that judgement. "Do not wake a model just to
  inspect healthy CI" (B1).
- **The Lead** is woken for its actionable and stale items (§6.4).
- **The Architect** keeps today's rule: two items waiting, or one for 45 minutes, at least 30 minutes
  after its last run (F10).
- **Starved wake (this is the "urgent" wake).** Tick already wakes the Architect early when no build
  or fix job runs and something waits, with a 30-minute gap (F16). v3 changes the condition to the
  owner's (B1): fewer than 3 build or fix jobs active **and** at least 2 actionable Architect items,
  **or** every ready and queued task waits behind an Architect item. The gap becomes 0 and the run does
  not count toward the daily number. One starved run per set of items and heads, until that state
  changes. A fourth starved run in one ET day posts an assessment flag and is not blocked (D6). This
  replaces the condition of F16. Pending CI and running fixers need no separate test: such items are
  classed waiting and do not count.
- **Nobody needs to request it.** Tick evaluates the condition on every pass from its own snapshot, so
  a request adds no evidence (A197). A reviewer, the Monitor or anyone else who sees a blocked item
  posts an inbox entry with `role:architect`. The entry is an Architect item and counts. That is the
  owner's "reviewers may request an urgent Architect run", with one mechanism instead of two.
- **Tick's own failure.** Tick cannot judge it. The watchdog detects that no Tick has completed for 30
  minutes and re-runs it once (today). New: after a second failure it posts one `role:owner` inbox entry
  with the failing run. An owner-started session, or the Pi, recovers from there.

**6.4 The hosted Lead.**
- **Job.** A `lead` role in `agent-architect.yml` with its own block in `config.json`, its own pack
  and its own op list. It acts only through `actions.json`.
- **Ops** (the Lead column of §3): `approve`, `request_changes`, `comment`, `set_labels` (add
  `needs/architect`, `needs/owner`, `needs/design-review`; remove `needs/lead`; `status/*`),
  `create_issue`, `update_issue`, `close_issue`, `reset_attempts`, `set_flag`, the `Merge main:`
  comment, and `request_run` (§6.5). `approve` is refused on an item that carries `needs/architect`
  and on a diff that touches the protected class or the design record. It is also refused when the
  same batch adds `needs/architect`, `needs/owner` or `needs/design-review` to that PR, and when a
  re-read just before applying finds a changed head or file list, or labels other than those read at
  validation as changed by this batch's own applied `set_labels` on that PR (A202).
- **Files.** The Lead's run may change only `docs/workflow/TASKS.md`, `docs/workflow/CURRENT.md` and
  `facts/**` (`lead_doc_paths`). It edits no proposal, STANDING, CONSTRAINTS or gate (A187).
- **Delegation.** The Lead hands build work to builders by filing task issues. It does not build. It
  may use Opus subagents (C4, F5).
- **Model.** Sonnet. Tick picks Opus when any of these is true: the item used 2 or more attempts or
  fix rounds; the task is `effort: heavy`; a lead run left `escalate: opus` on it; it is classed stale
  or failed. No AI router (C4).
- **Pace.** A lead run starts for one actionable or stale item, at least 10 minutes after the last lead run.
  One run per item state, so it cannot loop. These values are first settings, not measurements; the
  pilot tunes them. There is no daily count (B4).
- **Fallback.** The item goes to the Architect's next run when the lead job failed to launch twice
  or `lead.enabled` is false. That is R1-B, so switching the Lead off needs no other change.
- **Pilot.** One week of numbers, collected while everything else continues: lead items resolved
  without the Architect; tokens per item by model against the Architect baseline; the seven-day
  utilisation reading at the start and end (WR-10); reverts and red `main` runs traced to a
  lead-approved merge. During the pilot the Architect pack lists the Lead's approvals since its last
  run, one line each, so a wrong one can be undone. The pilot does not hold other stages back.

**6.5 External venues: the Pi and the Windows laptop** (R4, C3.4, session direction 2).
- **One worker.** `codex_worker.py` becomes `lab_worker.py` with a provider adapter (Claude on, Codex
  off) and a venue: `--venue pi` or `--venue windows`. It runs only assignments Tick wrote. It reports
  a typed outcome: offline, launch, auth, limit or ok (A3). The Codex worker's run caps (F3) are not
  carried over: a provider limit is reported as `limit` and the lab enforces none (B4).
- **The Pi.** A service starts the worker at boot. Tick may assign work to it whenever its presence
  line is fresh; no owner step. It is the default external venue for any provider and model the owner
  enables.
- **The Windows laptop.** The owner starting the worker is the authorisation, and it ends when the
  worker stops. Tick never wakes the laptop. Work that needs Windows is **parked**: it holds no slot,
  blocks no other task, and the board lists it under "Waiting for the Windows laptop".
- **Triggers.** A task names its venue in the task block: `runner: pi` or `runner: windows`
  (`runner: local` stays as an old name for `windows`). A Lead or Architect run asks for a session
  with the op `request_run`: role, `venue: pi`, scope, reason. Tick checks the request against the
  list below and writes the assignment. There is no `request_run` for Windows: an agent asks for
  Windows work by filing or editing a task with `runner: windows`, and it waits parked. A person at either CLI uses the ordinary role triggers.
- **What Tick may assign to the Pi without the owner:**
  1. a `runner: pi` builder or fixer task;
  2. an Architect or Lead session for a named scope that a hosted job cannot do: preparing a branch
     and PR on a protected path, fetching allowlisted evidence over the network, or recovery when
     hosted jobs cannot start.
  The session has its role's authority and no more. It never merges: its design-record changes go out
  as an `architect/…` PR, which Tick merges under the same path limit as a hosted run's (F18). Devices stay off: the device
  rule does not change because the machine is a Pi.
- **Deadlines.** External work has a start deadline. Past it, work a hosted job can do returns to the
  hosted route; work that truly needs the venue is parked. A venue that is offline is never a blocker
  for anything else.
- **Credentials.** The worker holds the GitHub token. It starts each model process without that
  token and publishes the result itself, after the same path checks as the hosted publish step. The
  token belongs to a separate GitHub identity with access to this repository only (D3-b). With a
  separate identity, GitHub itself can require the owner's review on protected paths; today nothing
  enforces that for a session on the owner's login. Repository settings are the owner's.
- **Board.** One presence line per venue: `Pi: idle | running <role> #N | offline since <time>`,
  `Windows: authorised (worker running) | offline`, `Cloud Claude: <session> | none`, `Codex: off`.
- **Unmeasured.** What the Pi can build in 4 GB is not known. Its first task measures a headless build
  and the lab suite on the Pi and files the numbers in `facts/`. Until then Tick sends it no task that
  needs a native build.
- **Cloud route.** A cloud Claude route without a person is used only after a validated trial (C3.4).

**6.6 Cross-repository bridge and the workshop** (B1, R7; after the workshop's V5). It works by pull:
- The Lab posts request records: ID, repository, task, allowed paths, depends, and the requesting
  run's ID. A request is deduplicated by its ID.
- The receiving repository's trusted script validates each record and files its own task.
- Results come back as the SHA and CI links, read by polling.
- GC-2's read-only fetch grows into allowlisted evidence collection.
- No model job holds a write token for another repository.

Workflow experiments run in the workshop first (R7), then come to the Lab as a PR that cites those runs.

**6.7 Ledger v3.**
- The line already has `event_id`, `engine`, `role`, `model`, `run` and `by_model` (F9, F23). v3 adds
  `venue` (hosted, pi, windows, cloud, chatgpt), `pool` (claude, codex, chatgpt-subscription),
  `duration` and `escalation` (why a lead run got Opus).
- An unknown value is `null`, never `0` (A189).
- A `v3` checkpoint starts at the activation SHA. Earlier checkpoints are frozen in one archive
  comment with their start, end and totals. A run that crosses the boundary counts where it started.
- Claude totals never include other pools. An all-engine view shows its denominator.
- No limits are derived from these numbers (B4).
- Later, with the worker: `gpt-lead` becomes `codex-lead` (old lines still parse); Codex usage
  monitoring is a research task.

**6.8 Monitor** (owner-scheduled GPT; never a dependency; C5).
- **Both modes may:** comment on issues and PRs; post inbox and assessment entries; open docs-correction
  PRs. Tick does not merge a session's PR (F18): the owner merges it, or an Architect session does
  after an independent review.
- **Both modes may not:** apply or remove labels; approve; merge; rule; edit the board or a rendered
  table; create authority.
- **Review mode** (`gpt-monitor-review`): reviews eligible heads that have no `Reviewed <sha7>` or
  `Changes requested:` at that exact head. It looks at a head again only when there is new evidence.
- **Docs mode** (`gpt-monitor-docs`): reconciles docs against merges and rulings since its last run.
  Its cursor is the merge SHA in its last assessment entry. It does no PR reviews. It works on one
  branch per topic and checks for an open PR on the same files first.

**6.9 Owner-started and temporary sessions** (B4).
- Any provider may run any role for a scope the owner names. The session states role, provider, venue
  and scope in its first comment, and signs with the role and provider.
- When it ends, it leaves the AGENTS.md handoff and posts one usage line.
- It gets no permanent authority.
- GPT builders take only independent, nonurgent tasks that their runtime can actually execute.

## 7. Documents

One definition per role. Every cross-role rule appears once. Provider files say only how to load a role.

| File | Holds |
|---|---|
| `AGENTS.md` | the universal rules; the role index; triggers; "How to decide well" (moved from CLAUDE.md, because it binds every role); the handoff template |
| `CLAUDE.md` | Claude entry: how a hosted job and a session load a role; venues; subagents; what a session does at its start and end |
| `CODEX.md` | Codex and GPT entry: off until the owner asks; signatures; the laptop notes |
| `docs/roles/{ARCHITECT,LEAD,BUILDER,TECHNICAL_REVIEWER,DESIGN_REVIEWER,MONITOR,PLANNER}.md` | the same skeleton: Purpose, Authority (a link to §3 only), Inputs, Steps, Outputs and ops, Hand-offs, Venue notes |
| `docs/workflow/STANDING.md` | the SRs; "Who decides" = §3 with §3.1 and §3.2 |
| `docs/workflow/AUTOMATION.md` | the mechanics. Each wiring task (§8.2) updates the section for what it switches on |

**Two PRs, not one.** Builders read `proposals/0034` from `main`, so this note has to merge when the owner
accepts it. The role files must not change before the Lead exists. So:
- **The package PR** holds this note, the pack and the parity list. It touches no protected path. It
  merges on the owner's acceptance.
- **The cutover PR** holds the rewritten files at their real paths, each headed "Effective at Workflow
  v3 Stage 3". It stays a draft and the owner merges it at activation. Before that, an independent
  session checks that no live rule was lost (0032 §5.3); the PR carries the old-rule map for that check.

Left for later, next to product work: the "Superseded by 0034" lines on 0027, 0028 and 0032; moving the
planner run 1–3 files to `docs/archive/`; TASKS, DEV_RUN, README, PRIORITY and ROADMAP wording (B12–B18).

## 8. Activation

### 8.1 Stages and what each depends on

The stage numbers are the draft's, so "Stage 3" still means activation. They are no longer a queue:
a stage starts when the stages in its "Needs" column are done.

| Stage | Contents | Needs | Acceptance (trusted, deterministic) | Rollback |
|---|---|---|---|---|
| 0, security and truncation (authorised: #1038 §9; not v3) | F6: every model job (architect, lead, review, reviewer, build, fix, probe) ignores settings and hooks from the checked-out tree; `.claude/**` joins the protected class and `never_dispatch_paths`. F8: `get_all` raises at its cap unless the caller opts in. Recommended in the same PR: the egress allowlist on the Architect job's non-reviewer roles (F20) | a workshop trial of the same settings (R7) | per job type, a trusted canary: a hook planted in `.claude/settings.json` and `.claude/settings.local.json` on the branch does not run; a server in a planted `.mcp.json` is not connected; the role file still reaches the model; a truncation test | revert the PR |
| 1a, surfaces | the entry parser; Tick reads #265 and the assessment issue, renders their bodies, prints `role:owner` entries and the scan status on the board; an entry for the Lead or the Architect counts as an item for that role's wake | 0 | tests: malformed entry listed; resolved without a link stays open; an API error shows "scan failed", never an empty queue; only newer comments are read | `surfaces.enabled: false` |
| 2a, owner answers and ledger fields | §6.2; §6.7 fields | 0 | tests: an app-posted comment, an agent-signed comment and a "Recorded on behalf" comment are not answers; a close with an agent comment is not an answer; `null` never becomes `0` | flags |
| **3, hosted Lead (v3 activation)** | §6.4; the role marker and merge-time check (§3.2); Tick routes green `merge: architect` PRs and lead items to the Lead; the `lead` role has the build job's egress allowlist from its first run (F20); **the cutover PR merges with the flag** | 0, 1a, 2a | tests: each Lead op accepted; each Architect-only op refused; the design reviewer may add `needs/lead` (F11); a review role cannot approve; a push after approval, and a PR that really changes a protected file, are not merged; Opus is chosen on each §6.4 trigger; the design reviewer is still dispatched on `needs/design-review` | `lead.enabled: false` (R1-B) |
| 4, starved wake and watchdog entry | §6.3 | 3 | tests: fires only on the condition; pending CI and a live fixer do not count; one run per state; the fourth-run flag; the three watchdog cases | `starved_v3: false` |
| 6, external venues | §6.5 and the claim record of §6.1: the Pi first, then Windows | 3; D3-b; the owner's Pi set-up | an end-to-end assignment on the Pi; no GitHub token in the model's environment; offline returns to hosted by the deadline; Windows-only work is parked; each typed failure is shown; a stale claim is flagged and never reclaimed by itself | `worker.enabled: false` |
| 1b, one reader | `snapshot.py` runs in shadow next to the old readers, logs differences, then replaces them | 1a | zero differences over a window that holds at least 10 dispatches, 10 merges and 3 `needs/*` changes (first values, not measured); then the old readers are removed | `snapshot.only: false` |
| 5, temporary roles | §6.9 wording for GPT builders; the five-hour idle flag | 6 | the flag is raised and never reclaims | docs only |
| 7, cross-repo | §6.6 | workshop #103 and V5 | request dedup and path rejection tests in both repositories | bridge off |
| Codex | re-enabled only when the owner asks; tried in the workshop first (R7) | owner | | |

**On the path to activation:** 0, 1a, 2a, 3. **Next, because the owner wants the Pi:** 6. **Beside product
work:** 4, 1b, 5, 7 and the later documents (§7).

**What waits on the owner.** For activation: accepting this note (§9), and three merges that the path
rule gives the owner: the Stage 0 workflow PR, the Stage 3 workflow PR (the `lead` role), and the
cutover PR. For Stage 6: setting up the Pi and its GitHub identity (D3-b). Every other change is lab
tooling and merges by §3.1; a stage switches on by a one-line config PR when its acceptance tests are
green. The draft's D7 said the owner's merge gates each stage. That is true only
for those three (Appendix C item 8).

**Activation boundary.** v3 is active from the merge SHA of the cutover PR. The `v3` ledger checkpoint
starts there. Each stage's switch is recorded in RULINGS.

### 8.2 Build plan: how the slots are filled

Eight builders run at once, but Tick starts only one task per path set (SR16), and almost every v3
change would touch `tick.py` (1,878 lines) or `config.json`. Filed naively, the plan runs one task at a
time. So the work is cut in three kinds:

1. **Library tasks.** New behaviour is a new module with its own test file. It does not edit `tick.py`
   or `config.json`, so nothing runs it yet and all of them build at once. (`snapshot.py` was merged
   this way.)
2. **Wiring tasks.** Each connects libraries to Tick behind a flag that defaults to off. They run one
   after another, and each is small. Each also updates its section of AUTOMATION.md.
3. **Session PRs.** `.github/**` cannot come from a builder. An Architect session prepares them and the
   owner merges. Today the owner starts that session; after Stage 6 the Pi runs it.

All tasks are `merge: architect` (lab tooling). Tiers are first guesses.

| ID | Kind | Paths | Delivers | Stage | Depends |
|---|---|---|---|---|---|
| V3-01 | library | `tools/lab/gh.py`, new `tests/test_gh.py`, `tests/test_collect.py` (one assertion that expects the silent cut, line 103) | `get_all` raises at the cap unless the caller opts in. The error is a `GitHubError`, so no current caller needs a change | 0 | — |
| V3-10 | library | new `tools/lab/entries.py`, new test | the entry grammar: parse, fold, render, "unparsed", newer-than cursor | 1a | — |
| V3-11 | library | new `tools/lab/owner_answer.py`, new test | §6.2 as pure functions over a comment or close event; fixtures use the F14 shapes | 2a | — |
| V3-12 | library | new `tools/lab/model_select.py`, new test | the Lead's model rule | 3 | — |
| V3-13 | library, heavy | `tools/lab/architect_apply.py`, its test | the `lead` op list and refusals; `lead_doc_paths` docs PR; the role marker on approvals; `needs/lead` for the design reviewer (F11); `Merge main:` for the Lead; a read of the PR's changed files for the Lead's approve. `request_run` waits for W4 | 3 | — |
| V3-14 | library | `tools/lab/architect_pack.py`, new test | the `lead` pack and prompt; the recovery list; the pause line; the new role-file names, used only when the file exists, so today's prompts stay valid | 3 | — |
| V3-15 | library | `tools/lab/snapshot.py`, its test | item classes (§6.3); unlabelled items; a scan-status record; a pure difference function against the old readers | 1a, 1b | — |
| V3-18 | library | `tools/lab/collect.py`, new `tests/test_collect_pilot.py` | the pilot report from the ledger: lead items resolved and handed over, tokens per item by model, the Architect baseline beside it | 3 | — |
| V3-16 | library | `tools/lab/ledger.py`, its tests | `venue`, `pool`, `duration`, `escalation`; helpers for the `v3` checkpoint (a run counts where it started) and the archive record | 2a | — |
| V3-17 | library, heavy | new `tools/lab/lab_worker.py`, new test | the worker of §6.5 from `codex_worker.py`: adapters, venues, typed outcomes, a token-free model process, no run caps. It reads tasks through `snapshot.py` and has its own small claim reader, which W5 moves into `snapshot.py`. It writes nothing to GitHub until W4 | 6 | — |
| V3-19 | library | `tools/lab/block.py`, its test | `runner: pi`, `runner: windows`, `local` as an old name. The two new values are accepted only while `worker.enabled` is on: before W4, Tick would send them to a hosted builder (`tick.py:943,968`) | 6 | — |
| S-A | session PR | `.github/workflows/agent-*.yml`, `tools/lab/config.json`, `tools/lab/publish.py` | Stage 0 for F6, tried in the workshop first (R7) | 0 | — |
| S-B | session PR | `.github/workflows/agent-architect.yml`, `agent-watchdog.yml` | the `lead` role with an egress allowlist; the watchdog may post one inbox entry | 3 | V3-13, V3-14 |
| W1 | wiring | `tools/lab/tick.py`, `config.json`, tick tests, AUTOMATION.md | surfaces and owner answers switched on; entries count as items for the wake rules; shadow differences logged | 1a, 2a | V3-10, V3-11, V3-15 |
| W2 | wiring, heavy | the same files | the Lead: wake, lock, model, fallback, routing, merge-time check | 3 | W1, V3-12, V3-13, V3-14, S-B |
| W3 | wiring | the same files, `tools/lab/watchdog.py` | the starved rule; the watchdog entry | 4 | W2 |
| W4 | wiring (split when filed) | the same files, `architect_apply.py`, `publish.py` | Tick assigns to venues; presence lines; deadlines and parking; the claim record and its fencing | 6 | W2, V3-17, V3-19 |
| W5 | wiring | the same files, `architect_pack.py` | the old readers are switched off behind `snapshot.only`; a later task deletes them once the switch has held | 1b | W1, shadow acceptance |

**What runs when.** The first wave is the eleven library tasks. No two share a file (each new test is
`tools/lab/tests/test_<module>.py`), so all are ready at once and the eight slots are full from the
first Tick. S-A runs beside them in a session. The longest chain to activation is three steps: a
library task, then W1, then W2, with S-A, S-B and the cutover PR merged by the owner along the way.
V3-16's new fields need no wiring task. Its checkpoint helpers do: W2 calls them, so that a run which
crosses the boundary counts where it started, and W2 posts the one archive comment. Stages 5 and 7 have no tasks yet; they are planned when their stage starts.

**What the library tasks touch.** V3-10, V3-11, V3-12 and V3-17 add new files only. V3-13, V3-14,
V3-15, V3-16, V3-18 and V3-19 extend modules that run today; each keeps the existing tests green and
adds cases. Anything a current run could see sits behind a key that is off by default and is read with
`cfg.get`, so no library task edits `config.json`. V3-01 changes behaviour on purpose: a read that
was cut silently now fails the Tick pass (Stage 0). How long that takes is unmeasured; it depends
on review rounds and on how soon the owner merges S-A, S-B and the cutover PR. Product tasks use the
slots the wiring phase leaves free, if the owner lifts the pause (D9).

**Ready to file.** The eleven issue bodies are in
[03_LIBRARY_TASKS.md](../docs/context/planner/v3/03_LIBRARY_TASKS.md), with the row for TASKS.md, `order` 250
to 260 (before every open task) and the default-off keys. Each task block passes `block.parse_block`, and
no two `paths` overlap under `block.paths_overlap`. Three tasks may need a second job on the same file,
one after the other: V3-13 (ops and marker, then the Lead's docs PR), V3-15 (item classes, then scan status
and the difference function) and V3-17 (core, then publishing and presence). The drafter's choices where
this note was silent are listed at the end of that file. They are drafts: the Architect checks them when
filing.

### 8.3 Parity list: each rule and what must exist before Stage 3

"Has" = in `main` at `d38f35a`. "Build" = the task that adds it. Each row's test is in that task.

| # | Rule (where it is written) | Has | Build |
|---|---|---|---|
| P1 | Model jobs ignore settings and hooks from the tree (§8.1 Stage 0) | nothing pins them (F6) | S-A: canary per job type |
| P2 | `.claude/**` is protected and never dispatched (§3.1) | `control_paths` and `never_dispatch_paths` lack it (F6) | S-A |
| P3 | A read that hits its cap fails loudly (§5) | silent cut at 1,000 (F8) | V3-01 |
| P4 | Each role uses only its op list (§3) | `architect_apply.py:36-45,85`; an unknown role gets the reviewer list (F15) | V3-13: `lead` list; a test that a `review` or `reviewer` run cannot approve |
| P5 | The Lead cannot approve an Architect-only item, a protected path or the design record (§6.4) | absent | V3-13 (refusal by label and by changed files) |
| P6 | The Lead's run changes only `lead_doc_paths` (§6.4) | docs PR exists for the Architect only (`architect_apply.py:403-423`) | V3-13; the key in W2 |
| P7 | An approval names its role; Tick accepts `architect` and `lead` only (§3.2) | any trusted comment that matches the pattern counts (F15) | V3-13 writes the marker and refuses a model-written comment that contains it; W2 checks it |
| P8 | The approved head is the merged head (§3.2) | `tick.py:634-641`; merge-of-`main` carry `:150-164` | W2 keeps its tests |
| P9 | Tick does not merge a PR that really changes a protected file (§3.2) | paths are checked at block parse and at publish only (F19) | W2 (uses `_changed_paths`) |
| P10 | Lab tooling needs a review, the lab suite and an approval (§3.1) | the lab suite runs in `foundation` (`ci.yml:53-55`); the review job exists (WR-14) | W2: the gate for `tools/lab/**` PRs, with one test per missing condition (no review, red lab suite, no approval, approval from another role) and one on a mixed-path PR |
| P11 | A `lead` role exists as a job (§6.4) | `agent-architect.yml:13-17` lists three roles; no config block (F1) | S-B; W2 (the `lead` block) |
| P12 | Tick tells a lead run from an Architect run (§6.1) | `runs()` reads the title prefix; `lead…` would count as architect (`tick.py:322-328`) | W2 |
| P13 | The Lead and the Architect run at the same time on disjoint packs (§6.1) | concurrency is per role (`agent-architect.yml:23-25`); packs select by label (`architect_pack.py:24-25`) | V3-14, W2: an item is in one live pack |
| P14 | Green `merge: architect` PRs go to the Lead first; the design record and `needs/architect` go to the Architect (§6.3) | Tick adds `needs/architect` to all of them | W2 |
| P15 | The Lead's model rule (§6.4) | the model comes from one config value per role | V3-12; W2 passes it to the job |
| P16 | The Lead falls back to the Architect after two failed launches or when off (§6.4) | `lead_counts` hands lead items to the Architect after 45 minutes (`tick.py:1026-1049`) | W2 |
| P17 | The design reviewer may add `needs/lead` (F11) | absent: `architect_apply.py:39` and `architect_pack.py:255` omit it | V3-13, V3-14 |
| P18 | The Lead may post `Merge main:` (§3) | Architect only (`architect_apply.py:148`) | V3-13 |
| P19 | Owner answers follow §6.2 | login only (`tick.py:1243-1256,1264-1273`) (F4) | V3-11; W1 |
| P20 | Entries are parsed, folded, never dropped; `role:owner` reaches the board (§5) | nothing reads #265 (F7, F13) | V3-10; W1, which also files the assessment issue |
| P21 | A failed scan is shown as failed (§5, B4) | API errors raise and the pass ends | V3-15; W1 |
| P22 | Role files are found under their new names (§7) | prompts name REVIEW.md and REVIEWER.md (`architect_pack.py:305-307`); a test asserts the old path | V3-14; the stubs keep the old paths valid |
| P23 | Ledger lines carry venue and pool; unknown is `null` (§6.7) | `event_id`, `role`, `model`, `by_model` exist (F9, F23) | V3-16 |
| P24 | The pilot numbers can be read (§6.4) | `by_model` and the checkpoint meter exist (F23, WR-10) | V3-18 (the report); W2 (the Architect pack lists the Lead's approvals) |
| P25 | Pause comes before refill (§3) | `agents/paused` stops dispatch; the Lead's queue step is new | V3-14 (the pack states the pause); W2 |
| P26 | Held by role text only, with no code behind it: the Monitor's limits (§6.8; it is a session on the owner's login, F4); delegated approval of a routine validation run (§3); what a session may merge (§3.2). SR19 is existing Tick behaviour | — | none; the cutover docs state each one, and the Monitor's review mode reports a breach |

After Stage 3, before their own stage: the starved rule (W3: `tick.py:1086-1148,1436`); the watchdog entry
(S-B, W3); venues, `runner` names, the claim record and its fencing (V3-17, V3-19, W4); one reader (W5).

## 9. Decisions for the owner (answer per number)

**Owner's answers (2026-12-02, recorded on #929):** yes to D1–D11 as recommended, with these
clarifications:
- **D10.** The Pi is always online and pre-authorised. Windows is only for non-urgent, owner-started work,
  like hardware testing today. The Architect may ask for Windows-specific work when needed (a
  `runner: windows` task, parked until the owner runs the worker), but Windows availability never blocks
  ordinary development.
- **Planner runs** are review-only unless the owner's brief says otherwise (confirmed).
- Codex stays off; no new usage limits.

D1 to D7 keep the draft's numbers. D8 to D11 are new. A plain yes to a number accepts each lettered part of it; the parts can also be answered one by one.

| # | Question | Recommendation | Alternative |
|---|---|---|---|
| D1 | Replace R1-B with the hosted Claude Lead (Stage 3), with a one-week pilot that holds nothing else back? | **Yes** | keep R1-B |
| D2 | Without Codex: (i) "independent" means the run wrote no commit on that head, enforced as §3.2 says; (ii) lab tooling merges on a hosted review, a green lab suite and a Lead approval; other docs merge on a hosted review and green checks? | **Yes** to both. The owner still merges protected paths | no R6 merges while Codex is off: the Architect approves all of them |
| D3 | Owner answers: (a) the §6.2 rule, which uses GitHub's app field; (b) a separate GitHub identity for the Pi and the Windows worker? | **(a) now; (b) before Stage 6.** Cloud sessions and ChatGPT are already told apart by (a) | (a) only |
| D4 | Surfaces: repurpose #265 as the inbox, open one workflow assessment issue, use the entry grammar of §5, add no attention labels? | **Yes** | separate labels per surface |
| D5 | Monitor scope as in §6.8 (no labels, no approvals; docs PRs)? | **Yes** | let the Monitor remove stale labels |
| D6 | The urgent wake is the existing starved wake with the owner's condition, no gap and no daily count (a fourth run in a day only raises a flag)? | **Yes** | a separate request-driven wake |
| D7 | Accept the package once. Stages then switch on as their tests pass. Your three merges (§8.1) are your gates | **Yes** | a separate yes before each stage |
| D8 | The order of §8.1: activation needs only Stages 0, 1a, 2a and 3; the Pi (Stage 6) comes next; the rest runs beside product work? | **Yes** | the draft's strict order 0 to 7 |
| D9 | When does the product pause end? | **When the Stage 0 workflow PR is merged.** v3 tasks keep the lower `order` numbers, so they take slots first | at activation (Stage 3) |
| D10 | External venues as in §6.5: the Pi always on and pre-authorised for the two kinds of work listed; Windows only while you run its worker; `runner: pi` and `runner: windows`; `request_run` for agents? | **Yes** | the Pi also needs a per-use yes |
| D11 | Start now, before D1 to D10 are all answered: (a) file the eleven library tasks of §8.2; (b) start the S-A session? Ten of the eleven change nothing a current run does; V3-01 is Stage 0. This lifts the HOLD for those tasks only | **Yes**, once this note is on `main` | wait for every answer |

Settled without asking (inside existing direction): a Planner run is review-only unless its brief says
otherwise (PLANNER.md); the name "Workflow v3"; the file renames; the Lead's
model rule (C4); the ledger fields; Codex off; no usage limits; the entry grammar's details.

## 10. What would overturn this

- The pilot: the Lead resolves fewer than half of its items without the Architect, or costs more per
  item than the Architect baseline. Then return to R1-B (`lead.enabled: false`).
- A High is found after a lead approval, or a revert traces to one. Then review that approval class.
- The shadow reader disagrees with the old readers on real data. Then W5 does not run.
- The Stage 0 canary fails on a job type, or the workshop's V2/V5 shows a boundary failure that applies
  here. Then nothing after Stage 0 switches on.
- The Pi cannot run the lab suite, or the worker cannot keep the token out of the model process. Then
  Stage 6 stops and control-path sessions stay owner-started.

## Appendix A. #1142 checklist → section

| Checklist line | Covered by |
|---|---|
| A1–A3, A8–A9 (entrypoints, Codex identity, protected merge) | §3, §3.1, §4, §7 |
| A4–A7, A22–A23 (triggers, subagents, Planner authority) | the cutover PR: AGENTS.md triggers, CLAUDE.md, PLANNER.md |
| A10–A12, B4, B12 (lead role, claims, manual claims) | §6.1, §6.4, §6.9 |
| A13–A15, B9 (Architect role, routing, urgent, queue floor) | §3, §6.3; the queue floor stays at 18; pause before refill |
| A16–A17, B13 (builder venues, GPT builders) | §4, §6.5, §6.9; BUILDER.md |
| A18–A21, B2, C7–C9 (reviewers, independence, F11) | §3.2, D2; P17 |
| A24, B28 (acceptance and tests) | §8.1, §8.3 |
| B1, B5, B6 (STANDING) | §3 replaces "Who decides" |
| B3, B25 (SR4, cross-repo, settings) | §6.6; Stage 0 |
| B7–B11 (AUTOMATION) | §5, §6.2, §6.3, §6.7; each wiring task updates its section |
| B14–B23 (DEV_RUN, README, CURRENT, PRIORITY, ROADMAP, RULINGS, 0027, 0028, 0032) | §7 "left for later" |
| B24, B27 (tools/lab parity) | §8.3 |
| B26 (owner-only constraints) | unchanged; §3 row 1 |
| C1–C6 (#1125 role text) | replaced by §3 and §4; C5 and C6 are kept in BUILDER.md |

## Appendix B. Independent review of the Architect's draft (Codex, gpt-6.2-sol, read-only, 2026-12-02)

Codex returned 29 findings on the draft; its verdict was "revise before owner acceptance". The Architect
adopted these: 1.2, 1.3, 1.6, 1.7, 1.8, 1.10, 1.11, 1.12, 1.13, 2.15, 2.16, 2.18, 3.19, 3.20, 3.21, 4.24,
4.25, 4.26, 4.27, 4.29. It kept 4.22 and 4.23 with their limit stated. It did not adopt 1.1, 1.5, 1.9,
2.14, 2.17 and 4.28.

The Planner's view of the six not adopted: 1.5, 1.9, 2.14 and 2.17 stay not adopted. 4.28 (who may request
an urgent run) no longer applies, because nobody needs to request one (§6.3). 1.1 said Stage 0 is not
authorised. The Planner agrees with the Architect that #1038 §9 covers it, and D11 asks the owner anyway.
The full list is in the first commit of PR #1156.

## Appendix C. Planner review: what changed from the Architect's draft, and why

1. **Stage order (overturned).** The draft ran Stages 0 to 7 in order. The Lead needs a role in the
   workflow, a pack, an op list and routing (F1, F15). It does not need the three readers merged into
   one (the lead pack reuses the Architect's reader) and it does not need claim epochs (hosted runs are
   fenced by their packs). Two stages stood in front of the summary's main optimisation without being
   needed by it. The 48-hour shadow and the one-week pilot were also waits. Under the product pause a
   48-hour shadow sees almost no events, so it would prove little; the acceptance is now a count of real
   events. The pilot is an observation with an overturn rule, not a gate.
2. **Urgent wake (overturned).** The draft added a request-driven wake. Tick decides from its own
   snapshot, so a request carries no evidence, and the starved wake already exists (F16).
3. **Claims library (moved).** F2 is a Codex worker bug, and Codex is off. The epoch record and its
   fencing are needed when a second trusted writer exists. That is the Pi worker, so they are built
   with it.
4. **Owner answers (strengthened).** The draft called its rule "a convention, not authentication" and
   made a separate identity a precondition for Stages 6 and 7. GitHub's app field already separates
   cloud Claude and ChatGPT from typed comments (F14). The identity is needed for the workers only, so
   it no longer gates Stage 7.
5. **Control paths (contradiction fixed).** See §3.1.
6. **Independence (restated).** The draft had Tick compare run IDs of approvers and commit writers.
   No trusted record links a commit to the run that wrote it (F17), and hosted roles are separate runs
   anyway. What was actually missing is the role on the approval (F15). For session work the honest
   statement is that Tick cannot enforce it, and Tick never merges that work (F18).
7. **Entry grammar (trimmed).** Eight positional fields became two required ones. `either`, `head:`,
   `next-check:`, severity and three of five status words are gone: Tick already knows the head and the
   last action, and each extra field is one more way for an entry to be malformed. The read cursor is
   new (the draft's inbox would have hit F8).
8. **D7 (corrected).** Most stages are lab tooling, which Tick merges. The owner's merge gates three
   PRs, not every stage.
9. **Missing connections, now written:** who classes an item Architect-only (§6.3); which files the
   Lead may change (§6.4); the Lead's `Merge main:` (P18); that the Lead and the Architect run together
   (§6.1); that stale items wake the Lead (the draft's classes woke nobody for them); how the pilot
   finds a wrong approval (§6.4); that the Architect job, which the Lead shares, has no egress
   allowlist (F20); that `.github/**` changes need a session and so two owner merges sit on the path
   (§8.1); that MONITOR.md cannot be "live at Stage 1" inside a PR that merges at Stage 3.
10. **The docs are two PRs** (§7).
11. **Restrictions removed or not added:** the daily ceiling on urgent runs stays out (B4); the Lead does
    not wait for a batch (one item is enough, with a 10-minute gap between runs); the builder's handoff gains a "Noticed" line so a narrow task can
    still report a related problem (A3); a reviewer who sees an Architect matter says so in one line
    instead of being silent about labels it cannot set.
12. **Kept from the draft as it stood:** the four pillars; the role table and model defaults; append-only
    entries with the comment ID as the entry ID; the watchdog owning Tick's failure; the Monitor's two
    modes and limits; the ledger rules; parking for work only one machine can do; the cross-repo bridge.

Signed: claude-architect, 2026-12-02 (draft)
Signed: claude-planner (Fable), 2026-12-02 (this text)

## Appendix D. Independent review of this text (Codex, gpt-6.2-sol, read-only, 2026-12-02)

The owner made Codex available for this run as a reviewer. It was given this note and the verified
facts, with no tools, and returned 25 findings; its verdict was "revise". This text has the changes.

**Adopted:**
- 2: the approval rule in the merge check applied to classes that need no approval; D2 left out green checks.
- 3: the exception row now says it never serves a PR that is failing the gate.
- 4: how an agent asks for Windows work.
- 5: the list of what waits on the owner was incomplete.
- 6: stale items start a lead run; the fallback and Appendix C agree.
- 7, 8: F10 against F16; the "Has" cell of P17.
- 9: the Codex worker's run caps must not reach the new worker.
- 11: why the role marker can be trusted; the Lead cannot remove `needs/architect`.
- 12 (in part): close events are unverified and say so.
- 13 (in part): a Pi session's design-record PR goes through Tick.
- 14 (in part): only Tick writes claim records.
- 15 (in part): the `WA-` form; entries come from trusted authors only.
- 16, 17, 18, 19: the build plan's dependencies, file overlaps, the critical path and W5's rollback.
- 20: the workshop trial as a need of Stage 0; `.mcp.json` in the canary; egress for the `lead` role.
- 21, 22, 23: tests for P10; the pilot report (V3-18); rules held by text only (P26).
- 24 (in part): lettered parts can be answered one by one.
- 25: the hard daily cap is not offered; it would be a new limit (B4).

**Not adopted, with the reason:**
- 1: a verified merge of `main` keeps an approval. This is today's rule and the run was told not to
  change the exact-head rule. The verdict must still be green at the new head.
- 10: the Architect's own docs merge without a second review. This is its ruling record (F18, 0027),
  bounded by `architect_doc_paths`.
- 12, 13 (the rest): removing the owner's credentials from every agent session is a larger change than
  this package. D3-b covers the workers; §6.2 states what stays open.
- 15 (the rest): any role may resolve an entry. A wrong resolution is visible in the table's history,
  and a starved run fires once per state.

An independent audit of the cutover docs (a separate Opus session, 2026-12-02) also found points in this
note, now fixed: a session's approval still counts as it does today (§3.2); who merges a PR that a
session or the Monitor opened (§3.1, §6.8); inbox entries count as items from Stage 1a, not Stage 4
(§8.1); a Fixed item in CONSTRAINTS is the owner's even though the file is in the design record (§3.1).

Signed: claude-planner (Fable), 2026-12-02

## Appendix E. What this Planner run cost

Read from the session's own transcripts by a Haiku subagent: `message.usage` summed once per API
response, for the main session and each subagent. Snapshot at 2026-12-02 06:59 UTC, 40 minutes after the
run started and before its last commits, so the final figure is somewhat higher. These are token counts,
not a cost in money.

| Part of the run | Model | API calls | Cache write | Cache read | Output | Total |
|---|---|---:|---:|---:|---:|---:|
| Main session: review, 0034, the docs rewrite, the PRs | Fable 5.2 | 54 | 417,164 | 12,877,301 | 190,868 | 13,485,449 |
| Drafting the eleven tasks (with one Sonnet scout) | Opus 5.5 | 32 | 253,030 | 4,163,808 | 64,167 | 4,481,071 |
| Lost-rule audit of the cutover docs | Opus 5.5 | 13 | 125,777 | 910,118 | 26,532 | 1,062,455 |
| Code facts for the parity list | Sonnet 5.5 | 15 | 88,665 | 810,085 | 16,695 | 915,477 |
| Claude Code settings lookup (F21) | Haiku 5.5 | 10 | 135,390 | 763,371 | 15,075 | 913,856 |
| This token tally | Haiku 5.5 | 8 | 51,293 | 291,292 | 10,096 | 352,697 |
| **All Claude** | | **132** | **1,071,319** | **19,815,975** | **323,433** | **21,211,005** |
| Codex review of 0034 (gpt-6.2-sol, from its own log) | | 1 | | | | 25,933 |

Uncached input was 278 tokens in all. Cache reads are 93% of the total: each call re-reads the context
the session already holds, at the cache-read rate. New work is the cache writes and the output, about
1.39M tokens. By model: Fable 13.49M, Opus 5.46M, Haiku 1.27M, Sonnet 1.00M.
