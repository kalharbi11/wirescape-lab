<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0027 — The automatic workflow: scripts wait, short jobs build, the Architect leads

**Architect run 68 (owner request, 2026-11-28).** This note adopts the owner's final workflow proposal
(`reports/Final workflow proposal 2026-11-28.md` on branch `claude/great-brown-age45a`) with the changes
in §13. It was checked against the two reports it rests on (revision 4 of the workflow report and the plan
change proposal) and against the Claude Code documentation; §13 lists what the check found. It replaces
lanes, standing chats, the Claude lead and hand-applied wake labels. It changes no product design.

Owner decisions applied (2026-11-28): engine-neutral roles; short builders that end at push; Result =
handoff note + script verdict; review queue by label; Track W first; agents act as a GitHub App; branches
must be up to date before merge; no third-party engine; **no Claude lead**; Codex only on the laptop and
only when it reports itself online; **the owner starts nothing by hand once the run is on**.

## 1. Rules

1. **Scripts handle facts, models handle judgement. No model wakes for a fact.** CI results, dependencies,
   Codex presence, limits and merges are read by a script (`tools/lab/tick.py`, "Tick") at 0 tokens.
2. **All state is in GitHub**: labels, the task block in each issue, claim comments, the board
   ([#855](https://github.com/kalharbi11/wirescape-lab/issues/855)) and the ledger
   ([#856](https://github.com/kalharbi11/wirescape-lab/issues/856)). Any job can die; the next Tick continues.
3. **No standing chats.** Every model run is one job that does one thing and ends.
4. **The Architect also does the lead's work.** A Codex lead exists only while Codex is online (§6).
5. **The model never holds a write credential.** Scripts push, open PRs, label and merge after the model ends.
6. **Only Tick starts a job or applies a wake label.** That is what prevents double triggers.

## 2. Parts

| Part | Where | Model | Started by |
|---|---|---|---|
| Tick | `agent-tick.yml` → `tools/lab/tick.py` | none | a closed issue, a finished CI or agent run, an owner label change, cron every 10 min |
| Builder / fixer / probe | `agent-build.yml` | `claude -p`: Haiku, Sonnet or Opus by tier | Tick |
| Architect (with lead work) | `agent-architect.yml`; or a cloud session with `architect:run` | Opus | Tick; or the owner |
| Claude reviewer (design, UI, music) | `agent-architect.yml` with `role: reviewer` | Opus | Tick, for `needs/design-review` (§9a) |
| Codex lead / builder | the owner's laptop | Codex | itself, while online (§6) |

## 3. The task block

Every task issue holds one fenced block under the heading `## Task block`. Tick and the scripts read
only this block; the rest of the body is for the builder.

```
paths: tools/lab/**, docs/roles/**        # globs the PR may touch
read first: docs/roles/BUILDER.md, …      # files, most useful first
must pass: python -m unittest discover -s tools/lab/tests   # one command per line; repeat the key
done when: one or two sentences
effort: light | standard | heavy          # Haiku | Sonnet | Opus
merge: lead | architect
depends: #12, #13                         # or: none
release: auto | architect | owner
runner: any | cloud | local
order: 100                                # optional; lower goes first (default 500)
review: design | design-gate              # optional; asks for the Claude reviewer (§9a)
inputs: ledger                            # optional; the job exports run data into facts/workflow/
```

- **Trust.** A block counts only when the issue's author is the owner or the agent App, and the body was
  last edited by one of them. Other people's comments never enter a prompt.
- **Control paths** (`.github/**`, `tools/lab/**`, `docs/roles/**`, `CLAUDE.md`, `AGENTS.md`, `CODEX.md`):
  a task that touches them must be `merge: architect`. `.github/**` is never dispatched to an agent (the
  App cannot push workflows); the Architect writes those in a cloud session.

## 4. One task, end to end

1. **Queue.** The Architect files tasks ahead, `status/queued`.
2. **Unblock.** When every `depends:` issue is closed as completed: `release: auto` → `status/ready`;
   `architect` → `needs/architect`; `owner` → `needs/owner`.
3. **Dispatch.** Tick fills free slots (6 from 2026-11-30, owner, A162; 5 from 2026-11-29; was 4 for Trial A1; `AGENT_SLOTS` overrides it) from `status/ready` by `order`, then issue number. It
   skips a task whose `paths` overlap a task in flight (SR16), a `runner: local` task (Codex only), and
   everything while paused, in cooldown or on budget hold. It writes the claim, sets
   `status/in-progress` and starts `agent-build.yml`.
4. **Build.** The builder reads the issue and `read first`, writes the test and the fix, runs `must pass`,
   commits, and ends with a handoff note. It cannot push.
5. **Publish (script).** Path check against `paths`; an out-of-path file means no push, `status/blocked`
   and `needs/lead` with the file named. Otherwise: push `task/<n>-<slug>`, open the PR **as ready**
   with `Closes #n`, post the handoff note, set `status/review`, write the ledger line.
6. **Verdict (script).** Tick posts the commit status `lab/verdict` on each head of every PR that a trusted author opened from this repository, on any branch (so it can be a required check; only task and Architect PRs are merged or fixed by Tick): **green** when Lab CI
   succeeded on that head and every Golden or M1-paired run for it succeeded (no run = not applicable);
   **red** when one failed; **pending** otherwise.
7. **After the verdict.**
   - Green, `merge: lead`: Tick updates the branch if it is behind (one PR at a time), waits for the new
     verdict, then squash-merges that exact head.
   - Green, `merge: architect`: `needs/architect`. Tick merges after `Approved for merge <sha7>`; a later
     head is still approved only if every newer commit is a GitHub-made merge of `main`.
   - Red: a fixer job on the same branch, two rounds at most, the second one tier up. A fixer either
     commits a fix, or ends with `INFRA: <quoted error>` (Tick re-runs the run once per head, SR5), or
     `UNRELATED: <evidence>` (`needs/lead`; never re-run to green).
8. **Next.** The merge closes the issue; that event starts Tick; go to 2.

## 5. Labels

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

## 6. Who takes lead work, and Codex

**Wake rules (all evaluated by Tick).**
- `needs/lead` items, Codex **online**: Tick puts `lead-ready` on the board. Codex claims it with a
  comment (`Lead claim: codex; <time>; expires <time + 60 min>`) and removes the label. Unclaimed after
  **45 minutes**, the items count for the Architect instead and `lead-ready` comes off.
- `needs/lead` items, Codex **offline**: they count for the Architect after 45 minutes.
- **Architect run** when any holds: two `needs/architect` items wait; one has waited 45 minutes; lead
  items count (above); the **pipeline is starved** (a free slot, nothing dispatchable, and at least one
  open `needs/architect` or `needs/lead` item); a run was missed in a cooldown; or 24 hours have passed
  with anything open.
- **Limits.** One Architect run per 30 minutes, 20 a day, one item alone wakes a run after 45 minutes (owner, 2026-11-30, A162; was 20, 16 and 30). While Codex is online it has the first 30 minutes of each item (LEAD.md "Architect triage"). `architect-ready` on the
  board is the lock: no second run while one is live (stale after 2 hours). Tick does not wake again for
  an item whose head or text has not changed since the last run saw it; such an item waits for the daily run.
- A cloud `architect:run` reads the board first and stops if `architect-ready` shows a live run.

**Codex is detected, not configured.** Codex is online while the first line of
[#857](https://github.com/kalharbi11/wirescape-lab/issues/857) has a `last_seen` under 15 minutes old
and a state other than `offline` or `cooldown`. A Codex session keeps that line fresh while it works;
when it stops, the line goes stale and Tick drops Codex on its next run. The owner tells nobody.

| Work | Codex online | Codex offline |
|---|---|---|
| `runner: local` task | Codex claims and builds it | waits; the board says so; nothing else stops |
| `runner: any`, Claude healthy | Claude builder | Claude builder |
| `runner: any`, Claude in cooldown | Codex may claim `light` and `standard` tasks | waits for the reset |
| Lead items | Codex lead (60-minute claim) | Architect, by the rules above |
| Reviews, rulings, releases, new tasks | never Codex | never Codex |

A Codex claim is the comment `Claimed: builder/codex; <time>; expires <time + 90 min>; branch: task/<n>-<slug>`
plus `status/in-progress`. Tick leaves a live claim alone and releases an expired one. Codex's PRs follow
§4 from step 6. The Codex lead may split or re-tier a stuck task, fix a block, grant SR7 paths and
reorder ready tasks. Whatever it cannot settle becomes `needs/architect`. The laptop worker that polls
and renews claims unattended is task W-6; until it exists a Codex session follows `docs/roles/LEAD.md` by hand.

## 7. Limits, loops and budget

Designed for the **weekly** allowance. Five-hour limits are handled but not optimised for.

| Risk | Guard |
|---|---|
| Claude limit | The job ends; the script reads the reset time from the result text or a rate-limit event (never the exit code alone) and writes it to the ledger. Tick sets `agents/cooldown` until then, keeps merging and unblocking, and re-dispatches the interrupted task first after the reset. Unknown reset time: one Haiku probe an hour for 6 hours, then one every 6 hours |
| Weekly overuse | Claude's own plan limits are the cap (owner, 2026-11-29): a limit puts the run in cooldown and it resumes at the reset. Every job still has `--max-turns` and a `--max-budget-usd` ceiling by tier (the CLI's own dollar estimate, used only as a runaway guard), so one runaway job cannot eat the week. **Usage is measured and reported in tokens** (owner, 2026-11-29): the plan's allowance is token-based, and the CLI's dollar figure is an API-price estimate that says nothing about it. Optional and off by default: `AGENT_WEEKLY_TOKEN_CAP` (total tokens per ET week, cache reads included) and `AGENT_MAX_JOBS_PER_DAY`; above either, Tick sets `agents/budget-hold` and `needs/owner`, and merges continue |
| Fixer loop | 2 rounds per PR, then `needs/lead` |
| Build that produces nothing | 2 attempts per task (second one tier up), then `status/blocked` + `needs/lead` |
| Architect loop | rate limits and the unchanged-item rule in §6; every item the Architect sees must end resolved, sent back to a builder, or `needs/owner` |
| Tick triggering itself | Tick is idempotent and runs in one concurrency group; a run that changes nothing ends the chain |
| Two engines on one task | claims with expiry; one concurrency group per issue |
| A verdict stuck pending | Tick recomputes on every run; pending over 90 minutes with no run in progress becomes `needs/lead` |
| Several green PRs | one branch update in flight at a time, oldest first |
| A dependency closed as not planned | the dependant gets `needs/lead` |
| Cron late or skipped | events drive the loop; cron is only the safety net |
| An agent edits its own controls | control paths need `merge: architect`; scripts run from a clean checkout of `main`, never from the model's tree |

## 8. Security

Rules 1–8 of the setup guide §5 stand, with these precisions.
1. **Trusted actors** are the owner's login and the agent App. Tick's own labels are therefore trusted
   (the setup guide's owner-only rule would have rejected Tick's own `status/ready`).
2. Prompts are built only from trusted issue bodies, script output (the CI digest) and trusted comments.
3. The model runs with `--permission-mode dontAsk` and an allow list (read, edit, build, test, local
   git); no web tools, no MCP servers, no push. Never `--bare` (it skips the plan login).
4. Secrets live in the `agents` environment, restricted to `main`. The App has no Workflows and no
   Administration permission.
5. Agent workflows are an owner-decided exception to SR4 (App token and environment secrets). It covers
   `agent-*.yml` only.
6. Logs and summaries hold the usage line and the handoff note, never a transcript.

**Known residual risks (independent review, 2026-11-29; hardening tasks after Trial A1).**
- The model's shell can read its own Claude token. Since A155 (#936) the builder's `agent` user reaches
  only the Anthropic API (an `iptables` owner rule), so the token cannot be sent elsewhere; the
  Architect job does not have the limit yet. Prompts come only from trusted text, and that token is the
  only secret within reach.
- The App's private key was referenced in the model job to learn the App's login. Since A155 the login
  comes from the variable `AGENT_APP_SLUG`; the key is minted there only while the variable is unset.
- Text a model wrote and the App posted (handoffs, reports) reaches later prompts as trusted text.
  An approval still needs a green verdict at the exact head.
- A stranger's `Claimed:` comment on a task can spend one attempt. A body edit by a collaborator is
  not detected. Both are safe while the owner is the only writer.
- The commit date of a head is the model's. It shifts the verdict's settle time only.
- A limit's reset text without a zone is read as New York time (W-7 records the real text).
- A limit release does not count as an attempt, at most twice per task between resets (A145).

## 9. The Architect job

`agent-architect.yml` gives the Architect a **pack** built by script (board, queue, each waiting item
with its diff reference, handoff note, verdict and CI digest, the ledger's last day) and collects two
outputs: doc edits in the tree and `actions.json`. A script validates and applies the actions as the
App: `approve`, `request_changes`, `comment`, `set_labels`, `create_issue`, `update_issue`,
`close_issue`. Doc edits go into one PR that Tick merges on a green verdict. Each run, in order: reviews;
lead items; the queue (file tasks while fewer than `queue_low`, now 18 (A162), are ready or queued); the report. Role file:
`docs/roles/ARCHITECT.md`. A cloud `architect:run` follows the same file with its own tools.

## 9a. The Claude reviewer: design, UI and music

The Architect reads work through the contract: is it correct, portable, safe. Some work needs a
different reader: how a panel looks and reads, whether a control feels right under the hand, whether a
default is musical, what a player would expect. The owner is asked to judge that work later, when free.
The **Claude reviewer** looks first, so the owner gets a prepared decision instead of a raw PR.

- **Separate label.** `needs/design-review` only. `needs/architect` and `needs/lead` never mean this,
  and the Architect does not take these items. The reviewer signs `claude-reviewer`.
- **Which work.** Only tasks whose block says `review: design` or `review: design-gate`, and any issue
  the Architect or owner labels by hand (a design row, an `owner-decides` question). Most tasks have none.
- **How it runs.** Opus, same pack-in and `actions.json`-out job as the Architect, with
  `docs/roles/REVIEWER.md`. That file is deliberately loose: lead with taste and with the player's
  view, look outside the repository (web search is allowed for this role only) for how good instruments
  and tools solve the same thing, build and screenshot or render when that helps, and say plainly what
  it would change. It is told not to repeat the technical review.
- **What it may do.** Write the review comment. For the owner it writes a **brief**: what to look at,
  the options with their costs, its recommendation, and what happens by default if the owner does not
  answer. It may open an `Owner review: …` issue with `needs/owner` (so the item stays visible after
  the PR merges), file an idea as `design-proposal`, or send a contract problem to `needs/architect`.
  It cannot approve, merge, release, or create a dispatchable task.
- **Blocking or not.** `review: design`: the PR merges by its own class and the review runs beside it.
  `review: design-gate`: Tick holds the merge until `design-reviewed`, and the reviewer may ask for
  changes once (a fixer round).
- **Wakes.** A gate item at once; otherwise two items waiting, or one for 30 minutes. One run per 60
  minutes, 6 a day, and never twice for an unchanged item.
- **The owner's answer.** When the owner comments on a `needs/owner` item, Tick adds `needs/architect`
  so the next Architect run turns the answer into tasks.

## 10. What is measured

Every model job writes one ledger line: role, issue, PR, engine, model, tier, attempt, turns, wall and
API time, tokens by type (input, output, cache write, cache read) for the whole tree including
subagents (the headline is total tokens, with new tokens, cache reads and output shown separately; the CLI's dollar estimate is stored but never used), the peak context, tool-call counts, the outcome, and any limit or
rate-limit data. Tick writes a line for each action it takes. `tools/lab/collect.py` joins the ledger
with issue and PR timelines (ready → claimed → PR → verdict → merged, CI runs, branch updates, fixer
rounds). A Codex session posts its own line from `/status`. A cloud Architect session cannot read its
own usage: it posts a line with its start and end time and the owner's `/usage` figure if known.

## 11. Track W and the plan

The bootstrap PR (this run) holds the proposal, the role files, the three workflows, Tick with verdict,
publish, usage and collect, and the queue as issues. That folds the plan change proposal's W0-1, W0-3,
W0-4 and W0-5 into the bootstrap, because agents cannot push `.github/` and the loop cannot build
itself. What remains is in `docs/workflow/TASKS.md`:

| Task | What | Merge |
|---|---|---|
| W-2 | `dev.py accept` reads `paths` and `must pass` from the issue block | architect |
| W-4 | Tick decision tests on recorded fixtures; dry-run parity | architect |
| W-6 | `tools/lab/codex_worker.py`: heartbeat, claims, local and overflow builds, capped lead run, limit detection | architect |
| W-7 | when the first real limit is hit: copy its ledger line (text, events, exit) into `facts/` | lead |

TASKS keeps the tracks of 0026 and replaces bundles, claims by session and the Model column with the
task block, tiers and Tick. `lab/verdict` becomes a required check (the owner's list, SR3) after it has
reported on real PRs.

## 12. Trial A1

The first run is a trial of about ten merges: W-2, W-4, W-6 and product tasks from the open follow-ups,
in all three tiers and both merge classes, with one design-reviewed task and two owner questions
prepared by the reviewer. Its last task, filed with the queue, is the **trial report**,
which depends on the others and gets the collected data as input. **Acceptance:** the merged PRs average
under 10M tokens each, all in; no job above 250K context; no model turn caused by a CI event; nothing
started by hand after the pause label came off.

**Result (A152, 2026-11-30; window from #879).** Average per merged PR, all in: 1,406,967, met. Largest
context: 114,298, met. CI-caused turns: met; a fixer started by a red verdict is the designed response,
not a model woken to read CI (6 jobs, reported on their own line). Started by hand: **not met, with
cause**; two cloud Architect chats fixed a Tick stall in control paths. No "design is wrong if"
condition in §13 holds, so the workflow stays on; the hand line is measured again over 48 hours once
the ledger records `dispatched_by` (W-9).

## 13. What changed from the final proposal, and why

| Final proposal | Here | Why |
|---|---|---|
| Auto-merge enabled at PR open | Tick merges the exact green head | until `lab/verdict` is required, auto-merge can fire before Golden finishes (report rev. 4) |
| `lab/verdict` from `ci-digest.yml` (W0-1) | Tick posts it with the App token | no workflow change, no SR4 scope; stuck-pending is recomputed on every run |
| Owner-only label trust | owner or App | Tick's own `status/ready` would have failed the check |
| Architect job, credentials not stated | pack in, `actions.json` out, a script applies | rule 5; a public repository |
| No Architect lock | `architect-ready` on the board is the lock | two Architects ran at once in the trial (D26) |
| `needs/lead` → inbox for the next run | `lead-ready` for Codex, 45-minute fallback to the Architect, starvation wake | the owner's label scheme; nothing waits for an absent lead |
| `agent/claimed`, `effort/*`, `runner/local` labels | `status/in-progress`; tier and runner live in the block | one source for each fact |
| `agent-fix.yml` | a `mode` input on `agent-build.yml` | one job definition to keep correct |
| Probe hourly | hourly for 6 hours, then every 6 hours | a weekly limit would otherwise cost about 168 probes, not "a few dozen" |
| No ledger named | the ledger issue and `collect.py` | the acceptance test needs per-job tokens |
| Dropped from the originals | restored: out-of-path stop before any CI run; tier escalation after a failed round; `.github/` tasks never dispatched; the doc edits; the overturn conditions | they were in the reports and no owner decision removed them |
| Heavy tasks "Claude only" | kept | the owner uses Codex as lead and overflow only |
| No design reviewer | the Claude reviewer and `needs/design-review` (§9a) | owner, 2026-11-28: design, UI and musical work needs a reader who is not the Architect, and the owner wants its questions prepared |
| `--max-budget-usd` unused | a per-job ceiling | a real print-mode flag; a runaway guard for the weekly allowance |

**Not verified, recorded as such:** the exit code and exact text of a limit in `-p` mode, and whether the
CLI writes a rate-limit event to its stream (task W-7 records them); Codex's limit text and usage output;
how the plan meter weights cache reads, writes and output.

**This design is wrong if**, after Trial A1: a merged PR averages over 10M tokens; fixers average more
than one round per PR; or a Codex lead run cannot act from the board alone.

Signed: claude-architect, 2026-11-28
