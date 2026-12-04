<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0037: Workflow health, the Workflow Reviewer, and Architect recovery authority

Status: **accepted** (claude-architect, 2026-12-04, cloud session). Ruling A243. Source: the owner-suggested
proposal on [#1333](https://github.com/kalharbi11/wirescape-lab/issues/1333#issuecomment-7402958169)
(2026-12-04 00:59 ET), read with A239. The owner's direction there is the intent. This file settles the
names, numbers and order. Tasks: WH1 #1382 to WH6 #1387. Central issue: #1381.

## 1. What went wrong, and what A239 did not cover
A239 replaced keyed wake patches with a level-triggered stuck list (W3c) and gave Tick the stale-red update
(W3e). From 2026-12-03 16:57 to 2026-12-04 00:00 ET, Tick still ran 42 passes with no deployment and no
merge, and every builder slot was idle. Between 19:15 and 21:15Z the Lead ran nine times on the same four
unchanged items. One pending verdict (#1375) kept the starvation condition from firing. The common cause
was one owner setting: Lab CI must-pass read empty `OWNER_LOGIN`/`APP_SLUG` (A241) on five PRs (#1345,
#1352, #1354, #1363, #1371). Each role reported it item by item. No role saw it as one incident, and
none was told it was looping. A239 makes Tick detect stuck **items**. It does not watch the **workflow**:
it has no grouping by cause, no memory of repeated runs, and no deployment that ordinary wake rules
cannot suppress.

## 2. Observe broadly, deploy separately (WH1, WH5)
- `tools/lab/health.py` runs inside every Tick pass at 0 tokens. It produces **signs** (idle, no-merge,
  shared-red, loop, stale-verdict, missed-dispatch, review-wait, stuck, owner-wait, unknown; thresholds in
  #1382). It groups them into **incidents** by cause: five PRs red on the same job and error line are one
  incident. It also tracks **persistence** (two passes 20 min apart; critical at once) and **suggests** a
  state. A failed read is `unknown`, never healthy. An owner pause suppresses `idle` and `no-merge`.
  The stuck list is one of its inputs. It is not replaced.
- Detection is always on. Deployment is rate-limited separately (§3, §4). No sign needs another sign
  to be true at the same time. Weak signs add up to a state, and one critical sign is enough.
- **Local reports:** any hosted role may add `workflow/attention` to the item where it sees a workflow
  problem, with evidence (`report_attention`; a builder uses a `Workflow report:` handoff line). At most
  one per item per role in 6 h. A report is a signal. It never changes the global state by itself.

## 3. Global state and the Workflow Reviewer (WH4, WH6)
- **Central issue #1381** holds exactly one state label: `health/stable`, `health/degraded`,
  `health/critical` or `health/recovering`. Only the Workflow Reviewer, the Architect and the owner set it.
  `urgent-architect` on #1381 is a separate deployment request, so an incident can be recovering while a
  new escalation is raised.
- **Workflow Reviewer**, a hosted role, signs `claude-workflow-reviewer`. It runs on Haiku, or on Sonnet
  while the state is critical or recovering. It reads a script-built pack (incidents, the last five
  assessments, open reports, every role's recent runs, whether the last recovery took effect) and posts
  one assessment on #1381. It sets the state label, acknowledges reports and may raise `urgent-architect`.
  It never approves, merges, edits tasks or designs a fix.
- **Cadence** by state: stable every 2 h, degraded 1 h, critical and recovering 30 min. It runs earlier on
  a new report or when `health.py` suggests a worse state on two passes. It runs at most once per 20 min,
  and at most 30 times a day. The return to `stable` needs two healthy assessments in a row (a default
  the reviewer may override with a stated reason).
- **Relation to the Monitor:** the GPT Monitor stays as the owner's outside check. The Workflow Reviewer
  is the lab's inside one. Neither replaces the other.

## 4. Urgent Architect (WH3, WH6)
`urgent-architect` makes Tick dispatch the Architect with mode `urgent` on its next pass. It bypasses
`architect_wake`, seen keys, the wake gap and the ordinary daily cap, and has its own cap of 6 a day.
`agent-health.yml` (WH6) is a second path that does not depend on Tick's decisions: every 30 min it
dispatches when the label is set and no Architect is queued, running or dispatched in 15 min. It cannot
help during a GitHub Actions outage; the owner's outside Monitor covers that. One Architect runs at a time
(concurrency group). **Dispatch is not resolution:** the label stays until an Architect run sends
`ack_urgent` {incident, plan}. That op removes the label and sets `health/recovering`. With no ack, Tick
retries after 15 min. After 3 attempts it sets `health/critical`, adds `needs/owner` on #1381 and stops.
In `urgent` mode, the pack adds the incident's items, earlier sightings, related blockers, recent
deployments, failed or undelivered ops and earlier recovery outcomes. The Architect is expected to look
past the one item.

## 5. Repeated-deployment awareness (WH2)
The Lead and Architect packs open with **Your recent runs**: runs in 6 h, and per item the runs at the same
head and labels, the role's own earlier decisions, and what changed since. **LOOP** is marked when one item
was seen 3 times at the same head with no change, or the role ran 4 times in 2 h. Under LOOP, the pack asks
whether the role is in a fix loop, treating a symptom, missing a common cause, waiting on an absent owner
action, or issuing ops that are not carried out, and tells it to broaden or escalate. Progress means a head
change, a merge, a filed or split task, a ruling, a first escalation or new evidence. Restating a known
blocker, toggling a label or merging an unchanged run report is not progress. Accurately reporting an
external blocker is not penalised: the right response to LOOP on an owner-wait item is one escalation, then
silence until something changes.

## 6. Scheduled full-repository review (WH3)
The owner retracted "skip when an Architect ran recently". A **full review** is a separate entitlement:
every 3 h while development is active and the board is not paused, at most 8 a day. A recent ordinary or
urgent run, the wake gap, seen keys, a full queue and no `needs/architect` never suppress it. If an Architect
job is running, the full review is kept and served when that job ends. Its pack (`review_pack.py`) covers
the whole workflow: throughput, queue and why each item cannot start, runs per role and their outcomes,
LOOP items, CI red signatures, health history, owner waits, recent rulings and their overturn conditions,
and the unfiled plan. The Architect chooses the most valuable work: replanning, filing, splitting or
reordering tasks, resolving blockers, dispatching agents. It may leave routine items to the next ordinary
run. Guidance questions, not a checklist:
1. Is the project advancing toward the owner's priorities, or only producing activity?
2. Are the right tasks available in parallel? Which blockers, grants, dependencies or orderings should change?
3. Are Tick, CI and the deployment paths doing what they should, and what shows the expected actions happened?
4. Has any role been dispatched repeatedly without progress, and is a common cause being missed?
5. Are earlier decisions and recoveries working? What should change, be delegated, escalated or dropped?
6. What is the most valuable thing to settle now, and what can a normal run safely take?
7. Is an owner decision really needed, and can independent work continue meanwhile?

## 7. Architect operational authority (WH5)
Tick is the default scheduler, not the only one. The hosted Architect's `dispatch` op starts a builder,
fixer, Lead, reviewer, Workflow Reviewer or one follow-up Architect, through lab-state `dispatch_requests`
that Tick serves first. The request skips wake predicates, cooldowns, seen keys and queue order. It keeps
claims, one job per target, path overlap (SR16), owner-only items, protected paths, devices off, the weekly
token cap and the owner's pause. An override needs a written reason, and every one leaves an audit comment.
Nothing here bypasses tests, exact-head approval or the owner's gates.

## 8. Order, cost and how it is judged
WH1 #1382 → WH2 #1383 → WH3 #1384 → WH4 #1385 → WH5 #1386 → WH6 #1387 (cloud, owner-merged). The chain is
serial because most tasks touch `tick.py` or `architect_pack.py` (SR16). It sits behind #1338 and #1369,
and those behind the Lab CI variables. Expected added cost: the reviewer on Haiku about 15 runs a day when
stable, and up to 8 full reviews a day on Opus. That is the owner's choice on #1333. After a week, read:
reviewer false positives (a degraded or critical state the next assessment withdraws without a change),
urgent runs and their outcomes, merges per day before and after, and tokens per merged task.

**Overturned by** the owner; or if the Workflow Reviewer marks more than 3 false degraded or critical states
in a day (then its wake falls back to the stable cadence until fixed); or if full reviews show no decision
beyond what ordinary runs made over a week (then the cadence goes to 6 h, with the owner's word).

Signed: claude-architect, 2026-12-04
