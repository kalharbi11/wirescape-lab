<!-- SPDX-License-Identifier: GPL-3.0-only -->
# The automatic workflow: owner's guide

> **Effective at Workflow v3 Stage 3:** the section "Usage line", the two Codex rows under
> "Start, stop, check", the Architect and Lead rows of "What runs when", and every part that names a
> v3 flag (`surfaces`, `owner_answers`, `merge_check`, `approval_role_marker`, `reviewer_needs_lead`, `lead`),
> which applies once PR-A turns it on. Until then the previous version in `main` applies.


Design: [`proposals/0027`](../../proposals/0027-automatic-workflow.md). Scripts:
[`tools/lab`](../../tools/lab/README.md). Roles: [`docs/roles/`](../roles/).

## The three issues
| Issue | What it is |
|---|---|
| [#855 Agent board](https://github.com/kalharbi11/wirescape-lab/issues/855) | The live picture: what runs, what waits, what needs you. Rewritten by Tick |
| [#856 Agent ledger](https://github.com/kalharbi11/wirescape-lab/issues/856) | One line per model job with its tokens (by type), turns and outcome. The CLI's dollar estimate is stored but never used |
| [#857 Codex worker](https://github.com/kalharbi11/wirescape-lab/issues/857) | Codex's presence line. Stale = offline |

## Start, stop, check
| You want to | Do this |
|---|---|
| **Start** | Remove the label `agents/paused` from the board (#855). Nothing else |
| **Stop everything** | Add `agents/paused` to the board. Running jobs finish; nothing new starts |
| See what needs you | The board's first section, "Needs the owner". Tick also mentions you there once per change |
| Answer a question | Comment on the `needs/owner` issue. Tick hands your answer to the Architect |
| Check the setup | Actions → Agent tick → Run workflow → `doctor`. It prints a checklist |
| See what Tick would do | Actions → Agent tick → Run workflow → `dry-run` |
| Change the number of builders | Variable `AGENT_SLOTS` in the `agents` environment (empty uses `slots` in `tools/lab/config.json`: 8 since 2026-12-01, owner, A178; a set variable wins) |
| Add a usage cap (optional) | Variables `AGENT_WEEKLY_TOKEN_CAP` (tokens per ET week, cache reads included) and `AGENT_MAX_JOBS_PER_DAY`. Off by default: Claude's own plan limits are the cap |
| Use Codex | Codex is off (CODEX.md). Ask for it; a session then starts with a role trigger from AGENTS.md |
| Stop using Codex | Close the session. Nothing waits for it |

You never apply `status/*`, `architect-ready` or `lead-ready` by hand. To ask for a design, UI or
musical look at something, add `needs/design-review` to its issue or PR.

## What runs when
| Event | What happens | Tokens |
|---|---|---|
| A task's dependencies merge | Tick sets it `status/ready` | 0 |
| A slot is free | Tick starts a builder job (Haiku, Sonnet or Opus by the task's `effort`) | 2–8M per task (estimate) |
| CI finishes | Tick posts `lab/verdict`; green `merge: lead` PRs are updated and merged | 0 |
| CI is red, or the Architect requests changes | One fixer job, two rounds at most; a `Changes requested:` newer than the last fixer gets a round even on the same head (#899), with or without the `changes-requested` label (A278) | about a builder's cost per round |
| CI is red and the newest trusted Architect comment is `Merge main:`, newer than the last fixer dispatch | Tick calls `update_branch` with the current head and starts no model job (#935). It spends one fix round, so it cannot loop, then waits for the verdict on the new head. If the update fails (a conflict), the next tick sends a fixer as usual | none |
| A task PR is red and its branch is behind `main` (by ancestry, `behind_by`; not by dates, 0040 §3 step 4) | Tick calls `update_branch` once per `main` SHA, whatever the fix rounds (none spent; board: "branch update (main moved)"), not while a fixer runs (#1338) | none |
| CI is red and every failing workflow's latest completed run on `main` failed too | Tick adds `needs/lead` with one comment naming each workflow and its `main` run, and sends no fixer; once per head, so a Lead who removes the label lets the fixer go (#1338) | none |
| A review or ruling waits (`needs/architect`) | Two waiting, or one for 45 minutes, or the pipeline is starved: one Architect job, at least 30 minutes after the last run and at most `architect_max_runs_per_day` a day (40 until v3 activation, then 24; the activation flags PR, PR-A, sets 24; owner, 2026-12-02, A227). Codex is off (CODEX.md), so nobody gets a first look. While the Lead is live, lead items and `role:lead` entries do not count here ("Hosted Lead" below) | about 2M |
| A lead decision waits (`needs/lead`, or a `role:lead` entry) | While the Lead is live: one hosted Lead run ("Hosted Lead" below). With `lead.enabled` off or in fallback: the Architect takes it after 45 minutes, as before Stage 3 | Lead run: unmeasured |
| The queue runs low (open tasks ready, queued or in progress below `queue_low`), `queue_exhausted` off, the Lead live | While the Lead is live: one hosted Lead run per `lead.queue_refill_minutes` window (180), reason `queue`, to file from the pre-approved backlog ([0039](../../proposals/0039-preapproved-backlog-and-lanes.md) §3.2, §4). Not while paused, in a cooldown or a budget hold | Lead run: unmeasured |
| Tick itself | GitHub schedule (`agent-tick.yml`, every 10 minutes off the :00 marks), merge and label events, and the owner's external cron-job.org call every 15 minutes (owner, 2026-11-30: the schedule alone was missing runs). The watchdog below is the last fallback | 0 |
| A design review waits (`needs/design-review`) | One Claude reviewer job (two waiting, or one for 30 minutes) | about 2–4M |
| Claude hits a limit | Board shows COOLDOWN; merges continue; work resumes by itself at the reset | 0 |
| The Architect sets `queue_exhausted` | Tick records when it first saw the flag. Your comment on, or closing of, an `owner-decides` or `needs/owner` issue clears it. While it stays set for more than 6 hours (and `agents/paused` is off), Tick mentions you once on the board with the open `needs/owner` items, at most once per 24 hours | 0 |
| An optional cap you set is reached | Board shows BUDGET HOLD and asks you; merges continue | 0 |

## What still needs you
- **Once:** the GitHub setup below; removing `agents/paused`; later, an hour on the laptop for the Codex worker (W-6).
- **When the board says so:** `needs/owner` items ("Fixed" items in CONSTRAINTS, the required-check
  list, `release: owner` tasks, prepared design decisions).
- **Devices:** `--confirm-audio` / `--confirm-midi` runs and Pi hardware tests.
- **Renewal:** the Claude token lasts one year (set 2026-11; renew 2027-11).

## Inbox and assessment (Stage 1a)
Proposal [0034](../../proposals/0034-workflow-v3.md) §5. Two always-open issues hold questions, handoffs
and flags that have no item of their own: the inbox (#265, `IB-<id>`) and the workflow assessment issue
([#1195](https://github.com/kalharbi11/wirescape-lab/issues/1195), `WA-<id>`). The ID is the comment's ID.
A question about one item stays on that item; the inbox links to it.

- **New entry:** a comment whose first line is `New: <question|handoff|flag> role:<architect|lead|owner>`,
  optionally with `urgent` and `refs:#a,#b`. The rest of the comment is free text. Sign it.
- **Close:** `Update IB-<id>: resolved <link>` or `Update IB-<id>: deferred <link>` (`WA-<id>` on the
  assessment issue). The link points to the ruling, review, merge or result: an `https://` URL or `#n`.
  Without a link the entry stays open.
- Only trusted authors count. A malformed comment is listed under "Unparsed" and never dropped.
- Tick reads only the comments newer than the last one it folded, keeps the state in the board state
  (`surfaces.inbox`, `surfaces.assessment`) and rewrites only the text between
  `<!-- entries:start -->` and `<!-- entries:end -->` in each issue body (appended once if missing), and
  only when it changed. Nobody else edits that section.
- **Board:** each open `role:owner` entry is a line under "Needs the owner", linked to its comment. A
  `Surfaces:` line shows each issue's open count, or `scan failed` when a read failed (the previous state
  is kept; never shown as an empty list).
- **Wakes:** an open `role:architect` entry counts as one `needs/architect` item, a `role:lead` entry as
  one lead item: while the Lead is live it wakes the Lead and is delivered in the Lead's pack; off or in
  fallback the Architect takes it after 45 minutes. An entry counts as seen once a run of the role it
  woke was dispatched after it was posted. `urgent` changes nothing yet.
- **Flag:** `surfaces.enabled` in `tools/lab/config.json`, **off** by default. Off, Tick reads and writes
  nothing for these issues and the board is unchanged.

## Lead runs (W2a)
0034 §6.4. The `lead` block in `tools/lab/config.json` (`enabled` **off** by default) holds the Lead run's settings. Tick counts a run titled `lead …` as a Lead run, not an Architect run, and a `lead/run-*` docs PR from a trusted author in this repository merges on green like the Architect's `architect/run-*` PR.

## Hosted Lead (Stage 3)
0034 §6.3, §6.4 (Pace, Fallback), P13, P16. All of this runs only with `lead.enabled` on; off, Tick behaves as before (lead items reach the Architect after 45 minutes).
- **Lead items** are the open `needs/lead` items without `needs/architect` (the Lead pack's set).
- **Wake.** When one has a key (number, head or body hash, `needs/*` labels) not in the board state's `lead.seen`, Tick dispatches `agent-architect.yml` with role `lead`, reason `item`, and adds every current lead item key to `lead.seen`. One run per item state, so it cannot loop; a changed item (new head, body or labels) is a new state. Keys of closed items are dropped. No daily count. Not during a cooldown or a budget hold.
- **Queue wake.** One more key, `queue:<bucket>` (the time divided by `lead.queue_refill_minutes`, default 180), joins the wake keys while the open task count is below `queue_low` and `queue_exhausted` is off. It is seen once per window, so at most one refill run per window; the gap, lock and `seen` rules apply unchanged. The run's reason is `queue` and its pack opens with "Queue low: n of queue_low open. File from TASKS 'Not filed yet' and proposals/0039 §4 (SR27), two tasks ahead per lane."
- **Pace and lock.** No lead run while one is in flight, nor within `min_gap_minutes` (10) of `lead.dispatched_at`. That key is also the lock: it holds until a lead run is seen in flight (`lead.last_run_at`) or `lock_minutes` (90) pass. No board label.
- **Monitor (A281).** `tools/lab/window_report.py` counts a window of the ledger against 0040 §4; the Lead dispatch's ledger op carries `model`, `model_reason` and `wake`. `monitor: workflow` posts it on #1537 every 3 hours.
- **Model (A275).** Sonnet (`lead.model`) unless an item in the pack is `effort: heavy` or carries a trusted `escalate: opus` newer than the last dispatch; then `lead.escalation_model` (Opus). Attempts, fix rounds, stale and failed items do not escalate. Each dispatch records `lead.last_dispatch`: model, `model_reason`, `model_item`, `wake` (`fresh`, `escalate` or `dispatch`) and the fresh keys; the board's Lead line shows it.
- **Merge-of-`main` heads (A279, A280).** A PR head reached from the earlier head only by verified web-flow merges, with the same verdict, keeps that earlier "content head" (`content_head` in the board state; one compare per new head). The fixer no-push guard, the Lead and Architect wake keys and the stuck timer use the content head, so a branch update wakes nobody and sends no fixer that the earlier head did not. A review of the content head carries too, except on `tools/lab/**` PRs, which stay exact-head (A256). The approval carry is unchanged.
- **Fallback.** A dispatch that fails adds 1 to `lead.failed_launches` (and puts `dispatched_at` and `seen` back); a lead run seen in flight resets it to 0. At `max_failed_launches` (2) Tick stops starting lead runs and lead items go back to the Architect, as when the flag is off. A lead run started by hand, or clearing `lead.failed_launches` in the board state, makes the Lead live again.
- **Disjoint packs.** While the Lead is live, the Architect's wake does not count lead items.
- **Board.** `**Lead:** on|fallback (n failed launches); last run <ET>` under the Architect line, only with the flag on.

## Dispatch requests and workflow reports (WH5)
[0037](../../proposals/0037-workflow-health.md) §2, §7 (A243). Tick is the default scheduler, not the only one.
- **`dispatch` (the Architect only).** `{"op": "dispatch", "role", "number", "reason"}`, with role `builder`,
  `fixer`, `lead`, `reviewer`, `review`, `workflow` or `architect`. A builder names a task issue and a fixer a
  task PR; the other roles name the item the run is for. The reason is required (one line, 500 characters at
  most). At most 10 a run, one per role and item. `architect_apply` posts `Dispatch requested: <role> for #n`
  with the reason, signed, on the item, and only then adds the request to the board state's
  `dispatch_requests` (`{id, role, number, reason, at, run}`; the newest 20 are kept).
- **Served first.** On its next pass, before its own rules, Tick serves each request. A request skips wake
  predicates, seen keys, minimum gaps and queue order. It keeps claims and one job per target, a free slot,
  path overlap (SR16), `needs/owner` and `owner-decides` items, `never_dispatch_paths`, `runner: any` builds
  only (devices off), the budget hold (weekly token cap, daily job cap) and `agents/paused`. Tick's other
  rules leave a served item alone for the rest of that pass.
  **No same-pass pair (A261).** Tick never dispatches the Lead and the `review` or `reviewer` role for one PR in
  the same pass: the Lead's dispatch comes first and the review roles skip every item it carries. The approver
  goes on the next pass, after the review has posted or its job has ended. A review served earlier in the same pass by a `<role>.requested` dispatch is not yet checked against a later Lead dispatch.
  One fixer per PR: none while one runs, was served this pass, or was sent on the same head within
  `claim_grace_minutes`. The daily role caps hold (`*_max_runs_per_day`, A246); a Lead in fallback is refused.
  A `review` (or `reviewer`) dispatch reviews its named item: Tick records it in `<role>.requested`, the pack adds
  that open, trusted item (labelled or not; a reviewed head stays out), and the entry is cleared after one run.
  The pack and apply both read the request from the board state, `<role>.requested` or a still-pending
  `dispatch_requests` entry for that role, never from the pack's `items.json` (A250).
- **Claude limit.** The Claude-limit cooldown is a limit, not a wake rule. While it holds, every request stays
  in `dispatch_requests` as it is (no try counted, nothing dropped) and the board says
  `**Dispatch requests:** n wait for the Claude limit`. Tick serves them on the first pass after the cooldown
  ends.
  - **builder:** a `status/ready` task, or a `status/queued` one whose reason names each open `depends:`
    issue (`#n`) and says why it does not bind; never `release: owner`. Tick writes the claim as for any
    build, and the attempt counts.
  - **fixer:** a red, conflicting or changes-requested task PR. Past `max_fix_rounds` it may run one extra
    round, once per head (board state `dispatch_over_cap`, `{pr: head}`).
  - **lead:** one hosted Lead run (reason `dispatch`) unless one is queued or running; needs `lead.enabled`.
  - **reviewer**, **review:** one run of that role unless one is running or was dispatched within
    `architect_lock_minutes`.
  - **architect:** one follow-up Architect run (reason `follow-up`), at least 30 minutes after the request
    and not while one runs. Until then the request waits.
  - **workflow:** dropped with "Workflow Reviewer not enabled" while `workflow_reviewer.enabled` is absent or
    false. Otherwise one run unless one is running or was dispatched within `architect_lock_minutes`; its daily
    cap is `workflow_reviewer.max_per_day` (WH4).
- **Cannot start.** Tick comments `Dispatch request dropped (<role>, requested <ET>): <why>.` on the item and
  drops the request. A failed dispatch call puts the request back once; a second failure drops it.
- **`report_attention`** (Architect, Lead, design reviewer, technical reviewer): `{"op": "report_attention",
  "number", "evidence"}`. It posts `Workflow report (<role>): <evidence>`, signed, and adds
  `workflow/attention`. At most one per item per role in 6 hours: a trusted comment with that prefix in the
  last 6 hours refuses it, and the run report lists it as skipped. Never on the health issue #1381
  (`health.issue` in the config overrides the number). The reviewers report only on items in their pack.
  A builder or fixer writes one handoff line `Workflow report: <evidence>`; `publish.py` turns it into the
  same report (role `builder` or `fixer`) on the issue or the PR. `none` posts nothing, and a failed report
  never fails the job. A report is a signal; it does not change the workflow state.
- A plain `comment` op cannot start with `Dispatch request` or `Workflow report`: both are control prefixes.

## Merge-time check (W2d)
0034 §3.2, §3.1, P7–P10. Flag: `merge_check.enabled` in `tools/lab/config.json`, **off** by default; off, Tick merges as before. On, Tick merges a green PR only when all of these hold; otherwise the board's `next:` names the missing one (`merge check: …`):
1. **Role-marked approval (P7).** The latest valid `Approved for merge <sha7>` is by the App with the last line `Lab role: architect` or `Lab role: lead`, or by the owner's login. A `lead` approval does not count on a PR with `needs/architect`, one that touches the design record, or one that touches `architect_only_paths` (config and gate code; W2p, A227); Tick then adds `needs/architect`.
2. **No protected path (P9).** No changed path matches `owner_merge_paths` (`.github/**`, `.claude/**`, `docs/roles/**`, `AGENTS.md`, `CLAUDE.md`, `CODEX.md`). Such a PR gets `needs/owner` with `Protected path: the owner merges.`, once per head; the owner merges it. Unknown changed paths also block.
3. **Lab tooling reviewed (P10).** A PR touching `tools/lab/**` (alone or mixed with other paths) also needs an independent `Reviewed <sha7>: ok` at its head.
4. **An approval answers every change request (A261, #1453).** Always on, whatever the flag. When the head carries a trusted `Changes requested:` comment, the latest `Approved for merge <sha7>` counts only if it is newer than that comment **and** its body has a line `Answers changes <comment id>: <one-line reason>` for each such request (the id is the request comment's id). Otherwise Tick does not merge: it adds `needs/lead` with "approval does not answer the change request <id>", and the merge check reports the same reason. A request comment with no id is unanswerable: the reason reads "approval does not answer the change request (request has no id)". A later trusted `Changes requested:` voids an earlier approval on the same head. Requests older than the head push do not count. LEAD.md and ARCHITECT.md state the format in their approval steps.
5. **Approved head is the merged head (P8, unchanged).** A verified merge of `main` keeps the approval.
6. **Every tracked PR (W2g, #1232).** The path part of 2 and 3 applies to every PR Tick tracks, whatever its class or branch says: the class is the strictest one of its actual paths (STANDING "Path classes"). A run's own docs PR passes only when every file is inside its role's doc paths.
7. **Flags agree (W2p, D6).** While `merge_check.enabled` and `approval_role_marker` differ, Tick merges nothing and the board says `**Merges paused:**`.

**Non-`done` handoffs (W2p, A227, A230).** Independent of the flag: when a builder's or fixer's handoff Status is not `done`, the publish step holds the PR with `needs/lead`. An existing PR is labelled before the push; a new PR opens as a draft, is labelled and commented, then is marked ready last, so any failure leaves a held draft. The hold lifts only when the Lead removes `needs/lead`.

### Stage 3 switches (activation checklist)
One config PR, PR-A (A227), sets them together after the acceptance record below. All are off or absent today:
`surfaces.enabled`, `owner_answers.enabled`, `merge_check.enabled`, `approval_role_marker` (P7: without it `architect_apply` writes no role marker and Tick refuses App approvals), `reviewer_needs_lead` (P17, F11) and `lead.enabled` become true; `architect_max_runs_per_day` becomes 24 and `review_max_runs_per_day` 20; `snapshot_shadow.enabled` stays false. `merge_check.enabled` and `approval_role_marker` are always equal: while they differ, Tick merges nothing (W2p, D6). The one-line `lead.enabled: false` rollback (Q5) may merge at once and be reviewed afterwards.
Evidence before the first switch: the Stage 0 canary run; the W2f–W2k chain (#1231–#1236) merged; `docs/workflow/V3_ACCEPTANCE.md` green at that head; an independent lost-rule check of the cutover PR at its final head. A green suite with the flags off is not activation evidence.

## v3 meter and archive (W2m)
When `usage_checkpoints` in `tools/lab/config.json` holds a `v3` entry and its start has passed, Tick posts
**once** to the ledger (#856) one fenced JSON line `{"kind":"archive", "boundary", "checkpoints", "sha"}`:
the frozen totals of every earlier checkpoint (`ledger.archive_record`), `boundary` the `v3` start, `sha`
the entry's `sha`. The state key `checkpoint_archive` (`{boundary, comment_id, jobs}`) makes it idempotent;
if the state is lost, Tick reads the whole ledger and finds the line by its `boundary`, so it never posts
twice. A failed post is retried next tick. Board #855 then shows `**Archive (before v3):** <link>` under the
usage lines and the frozen checkpoints leave the live lines. A late completion of a frozen period changes the
fold's totals only; the board adds `archived totals exclude N late lines`. Raw ledger lines are never edited
or deleted. With no `v3` entry nothing changes.

## Owner answers (Stage 2a)
0034 §6.2. An owner answer moves a `needs/owner` item to `needs/architect` and clears the
queue-exhausted flag. With `owner_answers.enabled` (`tools/lab/config.json`, **off** by default), Tick
checks the comment with `tools/lab/owner_answer.py`, not only the login:
- A comment posted through an app (`claude`, `chatgpt-codex-connector`), one that carries a `Signed:`
  line or one that starts with a generated prefix is not an answer. "Recorded on behalf of the owner"
  is direction, not an answer.
- The comment must answer an open `Owner question:` on the same item. With no such question on the
  item, a comment does not count: ask with `Owner question:`. An issue whose body starts
  `Owner question:` (trusted author) counts: its body is the question.
- A close counts only if no agent comment from the owner's login came within
  `owner_answers.close_window_seconds` (120) of it. A close event does not show which app made it.
- Off, the owner's login alone counts, as before.

## Shadow reader (Stage 1b)
With `snapshot_shadow.enabled` (**off** by default), every `every_n_ticks`-th Tick run (by run number)
also builds `tools/lab/snapshot.py`'s view and prints each difference from Tick's own read to the job
log. The board shows `Shadow: <n> differences (tick <run number>)`. A section whose read failed is
listed as "not compared", never as a match. The shadow reader never changes an action.

## GitHub setup (once)
1. **Agent App** (Settings → Developer settings → GitHub Apps): webhook off; repository permissions
   Contents, Pull requests, Issues, Commit statuses, Actions = read and write; Checks, Metadata = read;
   **Workflows and Administration = no access**; installed on `wirescape-lab` only (and
   `wirescape-test` if wanted; never `wirescape-pi`).
2. **Claude token:** run `claude setup-token` once on any machine and copy the token.
3. **Environment `agents`** (Settings → Environments): deployment branches = protected branches only
   (`main` is the only protected branch that may deploy). Secrets
   `CLAUDE_CODE_OAUTH_TOKEN`, `AGENT_APP_PRIVATE_KEY` (the whole `.pem`). Variables `AGENT_APP_ID`,
   `OWNER_LOGIN`.
4. **Branch protection on `main`:** required approvals 0; the App is **not** on the bypass list. Keep
   the seven Lab CI jobs as required checks (desktop, foundation, linux-arm64, linux-x64, sanitizers,
   studio, windows-x64). "Require branches to be up to date" and `lab/verdict` follow the table below.
5. **Repository settings:** allow auto-merge; delete head branches automatically; Actions workflow
   permissions = read. Leave "Allow GitHub Actions to create and approve pull requests" **on** for now
   (see the note under the table); the other settings follow the table below.
6. **Claude plan:** leave extra paid usage off, or cap it, so a job stops at the plan limit.

### Settings Doctor checks (`doctor_expect` in `tools/lab/config.json`)
| Setting | Expected | Read from |
|---|---|---|
| `agents` environment deployment branches | protected branches only, and `main` is the only protected branch | `environments/agents`, `branches?protected=true` |
| Actions can approve pull request reviews | `true` for now (see below) | `actions/permissions/workflow` |
| Fork PR approval | `all_external_contributors` | `actions/permissions/fork-pr-contributor-approval` |
| Required status checks `strict` on `main` | `false` (Tick updates branches itself) | `branches/main/protection/required_status_checks` |
| `lab/verdict` among the required checks on `main` | `false` (Tick enforces it at merge time) | same response, `contexts` and `checks[].context` |

The "Actions can approve" row stays `true` until `.github/workflows/facts.yml` opens its `facts-auto` PR
with the App token instead of `github.token` (proposal 0032 §4 item (e)); that one switch covers both
creating and approving, so turning it off earlier would break the facts PR. When that lands, set it to
`false` here, in `doctor_expect`, and in the repository setting.

Change a default in `doctor_expect` to expect the other value (the last two take `true` or `false`).
Run `doctor` after any change here. Each setting prints one `PASS:` or `FAIL:` line with the actual and
expected values; a FAIL makes Doctor exit nonzero. The hosted Doctor uses the App token, which has no
Administration access, so reads of protection and environment settings it may not make print
`UNKNOWN: needs an admin read` and do not fail. To get a real answer for those lines, run Doctor with a
read credential that has Administration read (for example the owner's token on the laptop).

## Making `lab/verdict` a required check (optional)
`lab/verdict` is a commit status that Tick posts on **every open PR from this repository by you or the
agent App** (any branch name), green only when Lab CI and the Golden and M1 checks passed on that
exact head. Tick enforces it when it merges, so it is **not** required on `main` by default
(`required_lab_verdict` is `false`). If you add it under Settings → Branches (or Rules → Rulesets →
"Require status checks to pass"), set `required_lab_verdict` to `true` in `doctor_expect` so Doctor expects
it. GitHub offers a check in that list only after it has reported in the last 7 days. To undo, remove it
from the list and set the value back to `false`.

If a PR is ever stuck on "Expected: waiting for status", Tick has not seen it: check that it is not
from a fork and that Tick is running (a paused board still posts verdicts, nothing else).

## When something looks stuck
| Sign | Meaning | Who acts |
|---|---|---|
| A task sits in `status/in-progress` with no job | The job died; Tick releases it after the claim's grace time and tries once more | nobody |
| `status/blocked` + `needs/lead` | Two attempts failed, a file was out of path, or two fixer rounds did not get green | the hosted Lead while it is live; off or in fallback, the Architect within 45 minutes |
| A PR is green but not merged | It waits for a branch update (one at a time), an Architect approval, or a design gate. The board says which | nobody |
| A `runner: local` task is not under "Ready" on the board | While Codex is offline (#857 status line) Tick lists it under "Waiting for Codex"; it still counts toward `queue_low`. When Codex is online it is under "Ready" again | nobody |
| Board says COOLDOWN with no time | The reset time could not be read; Tick probes hourly | nobody |
| Nothing happens at all | Check the board's last tick time; run `doctor`; look at Actions → Agent tick | you |

## Known limits
- Scheduled runs can start late on GitHub's side. Events (a merge, a finished CI run) drive the loop;
  the 10-minute cron is the safety net.
- Usage is reported in tokens: total, new (input + output + cache writes), cache reads and output. Cache
  reads are about 98% of all tokens and the plan may weight them differently, so compare runs with the
  same measure and do not read the total as a share of your allowance. The CLI's dollar estimate is kept
  in the ledger but is not used for anything. The board also shows one line per named checkpoint in
  `usage_checkpoints` (config), from its time on and not reset by the week, with `meter at start`: the
  first `seven_day` utilization at or after it (rounded by the CLI, so ±0.01), or `not seen`.
- Ledger lines carry an optional `dispatched_by` (`tick`, `schedule`, `workflow_dispatch:<actor>`, `codex`),
  taken from `GITHUB_EVENT_NAME` and `GITHUB_ACTOR`; it is absent when run outside Actions and on lines
  written before W-9. A job line with outcome `no_commit` also carries `no_commit_reason`: `no_handoff`, or
  `<Status value>: <first 160 characters of Done>`. `collect.py` passes both through and counts lines by
  `dispatched_by` in `summary.md`. A job started by the Tick app's own dispatch shows
  `workflow_dispatch:<the app's login>`; any other actor is a hand start.
- A cloud Architect session cannot read its own token use. Prefer the automated Architect job when
  you want numbers.
- Builder model jobs reach only the Anthropic API (`160.79.104.0/23`, `2607:6bc0::/48`): an
  `iptables` owner rule on the `agent` user, checked before any model tokens are spent (A155). An
  `apps/` task installs its packages before the limit applies. The Architect job's `architect` and `review`
  roles get the same limit (0034 Stage 0). The `reviewer` (design) role keeps web access for WebFetch and
  WebSearch. The `lead` role gets the limit at Stage 3.
- Every model job runs `claude -p` with `--setting-sources user --strict-mcp-config --settings
  '{"disableAllHooks": true}'`, so settings, hooks and MCP servers in the checked-out tree (`.claude/**`,
  `.mcp.json`) are ignored (0034 Stage 0). `tools/lab/settings_canary.py` checks this on PRs that touch
  agent workflows or `tools/lab/**` (`agent-canary.yml`). `.claude/**` and `.mcp.json` are control paths:
  `publish.py` refuses a builder push that touches them in any new commit, a rename's source or a change
  reverted before the head included; an Architect docs PR checks every commit the same way. Not covered by
  the canary: `.claude/agents/**` and `.claude/skills/**` on a branch (protected and never pushed instead).
- The model jobs learn the App's login from the variable `AGENT_APP_SLUG` (value: the App's slug, without
  `[bot]`). While it is unset they fall back to minting a metadata-only App token (A155).
- Agents cannot change `.github/**`. Workflow changes are Architect cloud runs. `tools/lab/**` changes
  are `merge: architect` builder tasks that the Architect files and approves (A153).
- Nobody hand-edits the lab-state JSON: a running tick overwrites it. Use a command Tick reads
  (`Released: reset`); if none covers the case, the Architect files a task for one (A153).
- PR CI (`ci.yml`) already cancels an older run of the same PR. If an old run holds a PR's group again,
  note the run id and workflow name for the Architect before cancelling it.

## Watchdog (A153, A155)
`agent-watchdog.yml` runs hourly at :37 with no model and no App key (`tools/lab/watchdog.py`). It starts
`agent-tick.yml` once when `last_tick` is over 30 minutes old **and** no Tick run was created in the last
30 minutes or is queued or running, and never while #855 carries `agents/paused`. Tick refreshes
`last_tick` only on a change or every 30 minutes, so the run check keeps a quiet, healthy Tick from being
started twice. To see its decision without acting, start it by hand with mode `dry-run`.

### Watchdog routine (owner-run fallback)
Until `agent-watchdog.yml` has merged and shown hourly runs in the Actions tab, the owner may run this routine
every 3–4 hours until 2026-12-02 ET. It never dispatches the Architect or a builder, and never edits
labels or state; Tick does that once it runs.

> Read the board issue #855 of kalharbi11/wirescape-lab. If its lab-state `last_tick` is more than 30
> minutes old, start the `agent-tick.yml` workflow on `main` once (`gh workflow run agent-tick.yml`),
> and nothing else. Do not change labels, comments or the state. Then post one line on #856:
> `monitor <YYYY-MM-DD HH:MM> ET: last_tick <age> min, tick started yes/no, <tokens> tokens`. Stop
> for good if #855 carries `agents/paused`, or after 2026-12-02 23:59 ET.

## Usage line (a session a person starts)
The last step of every hand-started session is one comment on the ledger
[#856](https://github.com/kalharbi11/wirescape-lab/issues/856) with one fenced `json` block. The parser
reads only the first block in a comment, so post one line per comment. A value you cannot read is
`null`, never `0`.

````
```json
{"t":"<UTC ISO>","kind":"manual","role":"<role>","engine":"<claude|codex|chatgpt>","model":"<model>","venue":"<cloud|pi|windows|chatgpt>","pool":"<claude|codex|chatgpt-subscription>","issue":null,"pr":null,"minutes":12,"tokens":{"input":null,"output":null,"cached":null},"limits":{"five_hour_left":null,"week_left":null},"outcome":"<one line>"}
```
````

`limits` holds what the CLI's status shows, when it shows it.

## Stuck list
`tools/lab/stuck.py` (W3c, #1336) runs after every Tick (`--mode run`, only when the file exists) and reads live state only.
It lists open `task/*` PRs and `status/ready` tasks with no build or Architect job, no CI run in progress and no change
(head push, label, comment, check completion) for `stuck.minutes` (45), with the board's `next:` reason, in one comment on #855
starting `<!-- lab-stuck -->`, edited in place. With `stuck.label` on it adds `needs/lead` once per item and head, never to an
item with a `needs/*` label, and lists a green `owner-reviews` item as "waits for the owner". It never fails the Tick job.

## Workflow health
`tools/lab/health.py` (WH1, #1382, A243) only observes, in every Tick pass at 0 tokens. It groups signs (thresholds in `config.json` `health`) into incidents,
counts one seen on two passes 20 min apart (critical at once) and suggests stable, degraded, critical or unknown (a failed read): lab-state `health`, one board line.
`agent-health.yml` (WH6, #1387, A247) is a second path to the urgent Architect that does not depend on Tick: every 30 min, by hand, and when `urgent-architect` is added to #1381, it runs `health.py --check-urgent` with `GITHUB_TOKEN` and no model.
It dispatches `agent-architect.yml` (role `architect`, reason `urgent`) only when the label is on #1381 without `needs/owner`, no Architect run is queued or running, none was
created in 15 min, and fewer than `urgent.max_per_day` (6) `architect urgent` runs started in 24 h. A failed or incomplete read exits 1 and dispatches nothing.

## Workflow Reviewer (WH4)
[0037](../../proposals/0037-workflow-health.md) §3 (A243), #1385. Flag: `workflow_reviewer.enabled` in
`tools/lab/config.json`, **off**; off, Tick neither wakes the role nor touches its board state, and a `workflow`
dispatch request is dropped. Role file: [WORKFLOW_REVIEWER](../roles/WORKFLOW_REVIEWER.md); signer
`claude-workflow-reviewer`.
- **State.** The one `health/<state>` label on the health issue #1381 (`health.issue` overrides the number):
  stable, degraded, critical or recovering. With more than one, the worst counts; with none, stable.
- **Wake** (`workflow_wake`, each pass before the health pass). By the label's cadence, `every_minutes`
  (stable 120, degraded 60, critical 30, recovering 30) since the last dispatch, and only when something is new
  since it (A284): the health record (state and incident keys), the open reports, or an open `task/*` PR head or
  ready/queued task changed (`workflow.sig`). Earlier, on an open item with
  `workflow/attention` that no dispatched run has covered (reason `report`), or when health.py's suggested state
  is worse than the label on two passes in a row (reason `worse`, once per disagreement; recovering ranks with
  degraded, unknown is worse than stable only). Never within `min_gap_minutes` (20) of its last dispatch or run,
  never past `max_per_day` (30, the day's `workflow_runs`), never while a `workflow …` run is in flight or one was
  dispatched within `architect_lock_minutes`. Paused, cooling down or on a budget hold, it dispatches nothing.
  A served `workflow` dispatch request counts as the wake for that pass.
- **Model.** `model` (haiku); `escalation_model` (sonnet) while the label is critical or recovering.
  `max_turns` 40, `budget_usd` 2.
- **Runs.** `agent-architect.yml` with role `workflow`. Tick counts a run titled `workflow …` as the Workflow
  Reviewer's, never the Architect's, and its ledger line clears `workflow.dispatched_at`.
- **Pack** (`architect_pack.py --role workflow`): the state label, the health incidents with first and last seen,
  its last five assessments on #1381, the open `workflow/attention` reports with their latest report comment,
  the last 6 h of runs of every role, the last recovery and its effect. A failed read is listed as unknown,
  never as healthy. Its first prompt line is `You are the Workflow Reviewer`, which reads the role file first.
- **Ops** (`architect_apply.py --role workflow`): `comment` on #1381 (one assessment a run); `set_labels` on
  #1381, only the four `health/*` labels (exactly one kept) and adding `urgent-architect`; `ack_attention`
  `{number, note}` on an open item with `workflow/attention` (posts `Workflow report acknowledged: <note>`,
  signed, then removes the label). Nothing else, and no other item.

## Urgent and full-review Architect runs (WH3)
[0037](../../proposals/0037-workflow-health.md) §4, §6 (A243). Two Architect runs the ordinary wake never holds back
(`needs/architect`, the wake gap, seen keys, `architect_max_runs_per_day`). Tick dispatches them with the workflow reason
`urgent` or `full-review` (run-name `architect urgent`, `architect full-review`) and records `architect.mode` in the
lab-state; the pack and `architect_apply.py` take the mode from the reason. Neither counts in `day.architect_runs`. Both
wait while an Architect job runs, and `agents/paused`, the budget hold and the Claude-limit cooldown hold them.
- **Urgent.** `urgent-architect` on the health issue (`health.issue`, 1381), added by a trusted login (the label's last
  `labeled` event among the issue's newest 100 label events, one GraphQL read), starts one on Tick's next pass. A read
  that fails or comes back malformed starts no urgent run that pass, and the board says `**Urgent Architect:**
  unknown`. If the label's `labeled` event falls outside the newest 100 (a busy issue), remove and re-add the
  label. Tick and `agent-health.yml` (WH6) share one cap,
  `urgent.max_per_day` (6): runs titled `architect urgent`, or their ledger lines (reason `urgent`), in the last 24 h
  (lab-state `urgent_runs`). Every urgent run since the label is an attempt, whoever started it (lab-state `urgent`:
  `label_at`, `runs`, `last_at`, `sent`, `stopped`). The label stays until a run sends `ack_urgent`. Without one, Tick
  starts another `urgent.retry_minutes` (15) after the last attempt; after `urgent.max_attempts` (3) it sets
  `health/critical` (the only `health/*` label) and `needs/owner` on the health issue, comments once and starts no more
  until the label is removed and added again. The board line `**Urgent Architect:**` shows the attempts.
- **`ack_urgent`** `{"op": "ack_urgent", "incident", "plan"}`: the Architect only, in an urgent run, while the label is
  on the health issue, once a run. It posts `Urgent acknowledged: <incident>` with `Plan:` (signed) on the health issue,
  removes `urgent-architect` and every other `health/*` label, and adds `health/recovering`. `Urgent acknowledged` is a
  control prefix. The urgent pack adds `urgent.md`: the health lines and incident keys, the incidents' items, earlier
  sightings, related blockers, runs per role in 6 h, failed ops (Tick ledger errors, skipped ops, dispatches with no
  run), unserved dispatch requests, and earlier acknowledgements and escalations on the health issue.
- **Full review.** While development is active (an open `task/*` PR, a ready or queued task, or a merge to `main` in
  24 h), one starts `full_review.every_minutes` (180) after the last full review started, at most
  `full_review.max_per_day` (8) a day (`day.full_review_runs`; lab-state `full_review`: `last_at`, or `since` when the
  clock started at the first active pass with none on record). A due review waits for a running Architect and starts
  when it ends; an urgent run goes first. A284: it is skipped while nothing is new since the last one (the same
  open `task/*` PR heads and ready/queued tasks, `full_review.sig`); a task merge counts, Tick's own record merges
  do not. The pack adds `review.md` (`tools/lab/review_pack.py`): merges per ET day by
  merge class and PR-open-to-merge times (7 days), the queue and why each task cannot start, runs per role in 24 h with
  outcomes, LOOP items, CI red signatures, health history, `needs/owner` items with their wait, the last 10 rulings
  with their overturn conditions, and TASKS "Not filed yet". The README lists the seven 0037 §6 questions as guidance.
  A read that fails is written as unknown.

## Must-pass job
`tools/lab/mustpass.py` (W3d, #1337) runs in the non-required `must-pass` job of `ci.yml`, only when the file exists in `main`.
For a `task/<n>-*` PR it reads issue n and trusts the block only from a trusted author with a `status/*` label, then runs each
`must_pass` line with `bash -c` on the PR head (20 min per line, `GH_TOKEN` removed). Only lines naming `/opt/inputs` are
`skipped`. It writes a table to the step summary, exits 1 on a failed line, exits 2 (nothing run) when `OWNER_LOGIN`/`APP_SLUG` are unset, and writes nothing to GitHub.
