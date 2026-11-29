<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Scripts wait, short sessions build, any lead can pick up

**Research report, 2026-11-28 (ET), revision 4 (final).** Revision 3 was written by the owner's research session; this revision is a review and rewrite by a second session with the repository open. Inputs: the [Claude trial review](claude-trial-review-2026-11-28.md), revision 3 and its seven research notes (branch `claude/fervent-pasteur-gejk83`), the owner's corrections of 2026-11-28, and checks made in this session against the repository, the GitHub API and the web. Each claim that was not checked at its source is labelled. A separate Opus session reviewed both documents against the repository and the trial review; its findings are applied. The companion [plan change proposal](Workflow%20plan%20change%20proposal.md) turns this report into edits and tasks.

Revision 3's diagnosis is right and its structure stands: model sessions were used as event sinks, and the fix is scripts that wait, short sessions that build, and state that lives in GitHub. Revision 4 changes five things. The owner's computer is not a spare runner box: it is the machine that runs local Codex, it sits on a school network that drops, and it must not be reachable through a public repository. So it gets **no self-hosted runner at all**, and the dispatcher becomes an outbound-only loop that can stop at any step and resume from GitHub. The roles become **engine-neutral**: one lead brief and one builder prompt that Claude and Codex both read, so either can finish the other's work, with a written fallback ladder for when a plan hits its limit. The lead stops being a session and becomes **a script plus a short exception run**, which is what lets a $20 Codex plan act as lead without long local sessions. The CI "aggregator" in revision 3 would not have worked as written in this repository, and is replaced by **one verdict status per head commit**. And the first build step is no longer "calibrate the meter": calibration runs alongside, because nothing it can find changes the structure.

## What revision 4 changes, and why

| # | Revision 3 said | Finding | Revision 4 |
|---|---|---|---|
| 1 | A spare computer becomes a "runner box" with four jobs, the self-hosted runner "second" | The owner: the computer is on a secure school network that drops, and must not be exposed through a public repository. GitHub's security guide says self-hosted runners "should almost never be used for public repositories on GitHub, because any user can open pull requests against the repository and compromise the environment" ([security hardening](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions), checked in this session) | No runner on `wirescape-lab`, ever. The computer only makes outbound calls. Every dispatcher step is safe to repeat after a dropout |
| 2 | A Claude design with Codex as "second reviewer" | The owner wants `codex:lead` and `claude:lead` to hold the same role and finish each other's tasks, and wants fallbacks when a plan hits its limit. Today the lead brief opens "You are gpt-lead" ([CODEX_LEAD](../docs/context/CODEX_LEAD.md)) and the trial coordinator had its own file | One role file per role, no vendor in it. A tier column instead of a model column. A fallback ladder per role |
| 3 | Lead work shrinks to "one exception digest in a fresh session" | Right, but unspecified, and the owner's Codex plan cannot afford a lead that reads the repository each run | The lead is `tick.py` (no model) plus an exception run that reads one digest of at most 40 lines. Any engine can do the exception run |
| 4 | "A final `ci-done` job with `needs:` and `if: always()`" | A job can only `need` jobs in its own workflow. The lab's merge rule spans three workflows (Lab CI, Golden, M1 paired), and branch protection requires only Lab CI's seven jobs (checked here through the REST API). `ci-digest.yml` fires once per finished workflow, so it edits its comment up to four times per head | The digest script sets one commit status, `lab/verdict`, when every expected workflow for that head has finished. Scripts poll that one status |
| 5 | Advisory jobs "stop emitting failures" is fix 4 of 12 | Once no session subscribes to PR events, a red advisory job wakes nothing and costs zero tokens. The soak jobs go red because they `exit 1` under `continue-on-error: true` ([workflow](../.github/workflows/ob-g7-hosted-soak.yml)) | Demoted to reviewer hygiene. Flaky *required* checks stay important, because each one costs a CI round and a fixer session |
| 6 | Calibrate the plan meter first | Calibration decides tuning (context length against cold starts), not structure. Both readings of the meter favour the same design | Calibration runs in parallel with the first build tasks |
| 7 | Builders end "when the PR is open" and post a Result | The lab's Result template requires exact-head CI links, which do not exist at PR-open. The trial's Results also made claims that were wrong (D9, D10) | The builder posts a handoff note; a script appends the CI verdict for the same commit. Claims about CI come from the script |
| 8 | Path stops are fixed by better task issues | Better issues help, but the trial's ten stops each cost a CI cycle because the stop was found after the push | A deterministic path check runs before the push; an out-of-path file stops the builder before any CI run |
| 9 | Option 1 (a workflow script in one lead session) as the weekend starter | It keeps one container and one context as a single point of failure, and the owner already has a cheaper cloud fallback: independent builder sessions with no coordinator | Option 1 is dropped from the main path and kept as a note |
| 10 | Free and cheap engines are "not worth wiring in" | True for free tiers. But the lab repository is public and GPL, so code privacy does not rule out a cheap third-party model for light tasks, as the notes assumed | One optional cheap engine slot at the bottom of the ladder, behind a one-task test |

## The trial paid full-context prices for waiting and acknowledging

Every model call re-reads the whole conversation, so cost is roughly the number of calls times the context size at each call. The trial used long-lived contexts as the destination for every event, which multiplies both factors. The cache held in every session, so the cost was re-reading, not cache misses (trial review, T3).

| Where the cache reads went (trial review, Parts B and C) | Cache read | What it bought |
|---|---|---|
| Coordinator chat (Opus), 110 turns and 461 calls at a mean of 375K | 196M (33%) | 37.5% session management, 22.5% verification, 19.5% acknowledgements (shares of the 172.7M inside the trial window) |
| CI waiting and event handling in the three builder sessions examined in depth | 79.4M | 47%, 67% and 73% of those sessions |
| Four stop-ruling-push cycles in the Macro promotion (three path gaps, one fixture change) | 18.1M | Stop, ruling, push, CI: 38% of that session against 5% for the promotion itself |
| Real work in those three builders (scouting, test, fix, PR; for the promotion: clone, script, PR) | 16.4M | Three merged PRs: 8.1M, 5.9M and 2.4M |
| Seven Architect wakes, each a fresh session | about 15M (2.6%) | Seven review and ruling runs and nine tasks filed, about 2.2M per wake |

The last two rows are the design target: a fresh session that does one job and ends cost 2–8M tokens. Everything above them is overhead created by structure. Anthropic's long-running projects use the same shape: a plain shell loop that launches a fresh session per task, with tasks claimed by lock files in git and no orchestrator agent ([Building a C compiler](https://www.anthropic.com/engineering/building-c-compiler)).

Two of the trial's findings are about correctness, not tokens, and the design has to answer them too. Builders reported "all green" while checks were running and made wrong claims in Results (D9, D10), and a defect passed tests and a spot-check review (D12). Moving every CI claim and every path check into scripts answers the first. The second is answered by review depth, which this report does not change.

## The design: GitHub judges, a loop dispatches, engines are interchangeable

| Layer | What it is | Runs where | Tokens |
|---|---|---|---|
| Judge | Required checks, the `lab/verdict` status per head commit, the digest comment, auto-merge | GitHub Actions, hosted runners only | 0 |
| Queue | Task issues with `status/ready` and an `effort/…` label (the tier); claims as comments with an expiry; `agents/paused` as the stop switch | GitHub | 0 |
| Dispatcher | `tick.py`: reads the queue and open task PRs, starts builders and fixers, enables auto-merge, writes the exception digest and the token ledger | The owner's computer, outbound calls only. Fallback: any lead run executes the same script once | 0 |
| Builder and fixer | One fresh session per task or per red verdict. Ends at push | `claude -p` or `codex exec` in a git worktree on the computer; a cloud session when the computer is off | 2–8M cache read per task (trial's measured work phases) |
| Lead exception run | Reads the exception digest, decides what the script cannot (an SR7 path grant, a staffing move, a stuck task), ends | Any engine, any place | about 1–2M per run (the Architect wakes measured 1.85M and 2.11M) |
| Architect and planner | Unchanged: fresh bounded runs for reviews, rulings and task writing | Claude cloud or local, owner-started or one `architect-ready` wake | about 2M per wake |

Four rules hold the design together.

1. **No model session waits.** A session ends when it has pushed, or when it has decided. Nothing subscribes to PR activity, and nothing sends an acknowledgement.
2. **All state is in GitHub.** A session, the dispatcher or the computer can die at any moment and the next run continues from labels, comments and commit statuses. This is also what makes two leads interchangeable.
3. **Scripts state facts; models make judgements.** Whether CI passed, whether a PR stays inside its allowed paths and whether a claim has expired are script outputs. A model never reports them from memory.
4. **Only the owner can queue work, so agents need their own identity.** The repository is public and anyone can comment on it. Today every agent posts as the owner's account, so a script cannot tell the owner's words from an agent's, and an agent holding that token could label work ready by itself. The agents should act as a separate machine account (or a GitHub App) with write access. The dispatcher then trusts only labels and comments from the owner's own login, and a builder's prompt carries only the issue body and the comments written by the owner or by the agent account. Text from any other commenter never enters a prompt, because that text would reach a shell on the owner's computer. One cost: `/dev-run` accepts only the owner's login today, so local builders use local builds, and adding the agent login to that gate would take an Architect line.

### One verdict per head commit

The lab's lead brief says a merge needs Lab CI, Golden and M1 paired green at the exact head. Those are three workflows; branch protection today requires only the seven Lab CI jobs (`desktop`, `foundation`, `linux-arm64`, `linux-x64`, `sanitizers`, `studio`, `windows-x64`), so auto-merge can fire before Golden finishes. The existing [`ci_digest.py`](../tools/ci/ci_digest.py) already collects the latest run of each named workflow for a head. The change is small: when every named workflow that has a run on the head is complete, set a commit status `lab/verdict` to `success` or `failure`, with the digest comment as its target; until then set it `pending`. The verdict uses its own list of three workflows, not the digest's four (the digest also reports the advisory instruction gate). Four consequences follow.

- The dispatcher polls one REST call per open PR (`GET /repos/{owner}/{repo}/commits/{sha}/status`). No model reads a job list.
- Making `lab/verdict` a required check closes the gap between the merge rule and branch protection, so auto-merge becomes safe for `merge: lead` tasks. The required list is the owner's to change (SR3), and the status needs a `statuses: write` scope that SR4 reserves, so this takes one owner decision and one Architect line.
- A verdict can stick at `pending`. The digest workflow uses one repository-wide concurrency group, and GitHub keeps only one waiting run per group, so a burst of finished workflows can drop the event that would have completed a head. `tick.py` therefore recomputes any verdict that has been pending longer than a normal CI run, from the same runs API.
- Draft PRs skip Golden, M1 paired and the instruction gate (checked in the workflow files). A builder therefore opens its PR as ready, not draft, so the first head gets the full verdict and the trial's "left as draft" stall (D11) cannot happen.

### The builder's contract, on any engine

A builder is started with a prompt of a few lines: its role file, its issue number and its tier. It reads `AGENTS.md`, the builder role file and the issue, and nothing else unless the issue names it. It writes the failing test, then the fix, and runs the local gate before it pushes: the issue's acceptance commands (the repository has a runner for this, `python tools/dev.py accept`, which executes `must_pass` lines and a size check; it reads task files under `docs/tasks/`, which no longer exists, so the first machinery task points it at an acceptance block in the owner-written issue body) plus a path check of the diff against the issue's allowed paths. If a file outside the paths is needed, it stops there, labels the issue `status/blocked` with the file and the reason, and ends; no CI run is spent. Otherwise it pushes, opens the PR as ready with `Closes #…`, posts a handoff note (what it did, what it could not verify, the local gate's output) and ends.

A fixer is the same contract started by a red verdict. Its prompt carries the digest comment (failing job, failing step, at most 60 lines of evidence, which the digest already caps) and the builder's handoff note. Two fixer rounds at most, then the task goes to the exception digest (SR6).

### The lead is a script plus an exception run

`tick.py` does what the trial's coordinator spent 196M tokens on, with no model: fill free slots from the queue in TASKS wave order, respecting one live bundle per track; expire stale claims; read verdicts; append the verdict to the handoff note to make the Result; enable auto-merge for green `merge: lead` tasks; start a fixer on red; label a green review task `needs/architect`; apply `architect-ready` once when two reviews wait or one has waited 45 minutes; write the ledger. Whatever it cannot decide goes into an exception digest of at most 40 lines, kept as the body of one pinned issue.

A lead run, on any engine, is then: run `tick.py --once`, read the digest, act on its lines, end. It needs no board, no session list and no memory of the previous lead, which is why `claude-lead` and `codex-lead` can alternate run by run. On the Codex plan it is a short `codex exec` on the cheapest tier that can follow the brief, not a long local session.

## Roles are engine-neutral, and each has a fallback ladder

| Role | Tier | First choice | Then | Then | Last |
|---|---|---|---|---|---|
| Dispatcher | none | `tick.py` loop on the computer | `tick.py --once` inside any lead run | GitHub alone: the verdict and auto-merge that was enabled at PR-open keep working | owner runs it by hand |
| Lead exception run | standard | `claude -p` Sonnet on the computer | `codex exec` on Terra or Luna | Claude cloud session from the phone | park: exceptions wait, green lead tasks still merge |
| Builder, fixer | light or standard | `claude -p` Sonnet (Haiku for light) | `codex exec` Terra (Luna for light) | a ChatGPT chat builder, started by the owner as today | optional cheap engine for light tasks; else park with `status/ready` kept |
| Builder | heavy | `claude -p` Opus | `codex exec` Sol | park until the Claude window resets | — |
| Advisory pre-review (opt-in, for tasks under contract review) | standard | `codex exec review` | `claude -p` Sonnet with the review prompt | skip (it is advisory) | — |
| Contract review, rulings, acceptance | heavy | Claude Architect, as the contracts require | no fallback: the task waits and nothing else does (SR19) | — | — |
| Planning, task writing | heavy | Fable or Opus in a bounded cloud run | — | — | — |

Three notes on the ladder.

**Different rungs are different pools only when the plan differs.** `claude -p` on the computer and a Claude cloud session draw on the same Max allowance; moving between them helps when the computer or its network is down, not when the limit is hit. The independent pools are the Claude Max plan, the ChatGPT Plus agentic allowance that Codex uses, ordinary ChatGPT chat, the API credit described below, and any cheap plan the owner adds.

**A limit is detected by trying, and recorded as a cooldown.** Neither CLI documents a non-interactive "remaining allowance" command. Claude Code does document the stop itself: the message reads "You've hit your session limit · resets 3:45pm" (or "weekly limit"), quota stops are not retried, and the stream-JSON output carries a `rate_limit_event` whose `rate_limit_info` has `status: "rejected"` and a `resetsAt` value ([errors](https://code.claude.com/docs/en/errors), [Agent SDK reference](https://code.claude.com/docs/en/agent-sdk/typescript); checked in this session). The exit code and `is_error` value at a limit are not documented, and issue reports say a limited run can exit 0. For `codex exec` nothing official was found; a third-party guide says exit 1 with "try again in N hours" text. So the dispatcher reads the rate-limit event where there is one, matches the limit text otherwise, never trusts the exit code alone, records the engine and its reset time in the ledger, releases the claim and moves down the ladder. It never retries the same engine in a loop. The lab's reserve rule for Codex (keep 10% of the five-hour window and 20% of the week) cannot be read by a script, so the dispatcher approximates it with a cap on runs per engine per window, set in its config and adjusted by the owner from `/status`.

**A half-finished task changes hands through its branch.** A session that hits a limit or loses the network mid-task leaves commits on `task/<issue#>-<slug>` or nothing. The next engine's builder starts from that branch if it exists, reads the last handoff note if there is one, and continues. No transcript is passed between vendors.

Reviewer independence gets slightly better under this design, not worse: a Codex pre-review of a Claude-built PR (and the reverse) is a second vendor's read before the Architect's. It spends the same small Codex pool that is also the first fallback, so it is opt-in for tasks under contract review, and it stays advisory. The contracts reserve contract reviews for the Claude Architect, and nothing here changes that.

## The owner's computer: outbound only, built for dropouts

| Rule | How |
|---|---|
| Nothing listens | No self-hosted runner, no webhook receiver, no tunnel. The loop polls GitHub over HTTPS and starts local CLIs. A firewall that blocks all inbound connections costs nothing |
| A dropout loses at most one step | Each tick re-derives everything from GitHub. Starting a builder writes the claim first. The loop renews the claim while its local process is alive, and kills the process before it lets a claim lapse, so a second engine never starts on a branch that still has unpushed work on this machine. If two claims ever appear (the owner started a cloud builder while the computer was offline), the earliest comment wins after a re-read. Network errors back off (1, 2, 4 … 15 minutes) and never count as a failed task |
| The agent cannot reach more than the lab | A fine-grained token on the agent account for `wirescape-lab` and `wirescape-test` only (contents, pull requests, issues; commit statuses read; no administration, no `workflows`). `wirescape-pi` and the other private projects are never in its scope: the lab forbids non-Architect writes there. Tasks whose paths include `.github/` are not dispatched by the loop. The optional cheap engine gets its own token for the public lab only. Branch protection already applies to administrators (checked here through the REST API), so no token can push to `main` |
| The agent cannot reach the rest of the computer | A dedicated OS user without admin rights, or a container. Worktrees separate tasks from each other; they are not a sandbox |
| Devices stay off | Headless builds only, never `--confirm-audio` or `--confirm-midi`, and no audio or MIDI device access for the agent user where the system allows |
| It can be stopped from a phone | The `agents/paused` label on the board issue is checked at the top of every tick, and the role files tell every hand-started lead and builder to check it first. Per-run caps (`--max-turns`; `--max-budget-usd` is a real print-mode flag but a client-side estimate in API prices, so on the plan it is a rough ceiling); at most two fixer rounds; a slot cap |
| The machine-specific parts stay off GitHub | The script is in the repository; its config (paths, slot counts, engine order, reserves) is a local file. The lab forbids committing machine paths, user names or host names |

When the computer is off or offline, CI, the verdict and the digest still run, because they are in GitHub. For a `merge: lead` task the launcher script (not the model) enables auto-merge as soon as the PR is open and the path check has passed, so work in flight still merges on a green verdict. New work waits unless the owner starts cloud builders: open a Claude cloud session per task with the same three-line prompt. They need no coordinator, because the queue and the verdict are in GitHub; the next lead run or the next tick picks up their PRs.

The computer also does the two things only a local machine can. It runs the build and the fast tests before each push, which is the cheapest way to cut CI rounds (each avoided round saves a 20–40 minute wait and a fixer session). And it holds the Codex login, which the official Codex action cannot use (it accepts only an API key, per revision 3's notes).

## Budgets: five pools, and what each is for

| Pool | Best use | Limit behaviour | Status |
|---|---|---|---|
| Claude Max | Builders and fixers on Sonnet; Opus for heavy tasks; the Architect; Fable planning runs | Five-hour and weekly windows; Fable capped at half the week | Main engine |
| ChatGPT Plus, Codex agentic allowance | Lead exception runs, advisory pre-reviews, overflow builders on light and standard tasks | Five-hour and weekly windows; numbers unpublished for the week. The owner reports hitting the five-hour window fast, so: short `codex exec` runs, the cheapest model that fits, Sol only for heavy overflow | First fallback |
| ChatGPT chat | Builders started by hand, as the five lanes worked | Separate from the Codex allowance, per revision 3's notes [not checked here] | Manual fallback |
| $100 monthly API credit with Max (activates about 2026-12-03, per revision 3) | Haiku calls for free-text triage; short API-key jobs if the day-one test shows `claude -p` with a key draws on it | Hard stop at the credit if the Console spend limit is set | Second budget. Anthropic's support article says an API key from the linked Console organization puts `claude -p` on the credit ([article](https://support.claude.com/en/articles/15036540), checked in this session); one run on day one confirms it |
| Copilot Student credits | Nothing in the automation. About $2 a month if the owner's 200-credit figure is right | — | Leave for interactive use |

The Student Pack's value is GitHub Pro, which the owner has: auto-merge, protected branches and rulesets on the private repositories (`wirescape-pi`, the other projects).

**An optional sixth pool, for about $10 once.** Open-source agent CLIs are free and run headless: `opencode run "<prompt>"` (MIT) and `aider --message "<prompt>" --yes` (Apache-2.0), per their docs as read through search summaries. The model behind them is the cost. Two routes were checked. Flat-rate coding plans with an Anthropic-compatible endpoint, which the `claude` binary itself can use through `ANTHROPIC_BASE_URL`, no longer fit the budget: the best-known one (Z.ai's GLM plan) is reported at $18 a month for its lowest tier in October 2026, up from $3 in 2025 (search summaries). OpenRouter does fit: its free models allow 50 requests a day, rising to 1,000 a day after a one-time purchase of $10 in credits, at 20 requests a minute (search summary of OpenRouter's limits page). A builder task takes tens of model calls, so that is roughly 10–30 light tasks a day on models that are much weaker than Sonnet on a large C++ and TypeScript tree. It belongs at the bottom of the ladder for light-tier tasks only (facts rows, mechanical docs, test wiring), behind a one-task test of whether a free model can follow the builder contract at all. Two cautions: any base-URL or key variable is set per run, never in the shell profile, or it silently redirects the Max plan's sessions; and a third-party endpoint is never used on the private repositories.

## The twelve fixes, re-ordered by what they are worth now

| Order | Fix | Why here |
|---|---|---|
| 1 | Builders stop subscribing to PR activity and end at push | Removes 47–73% of the heavy sessions' cost. Needs nothing else to be built: it is a prompt change |
| 2 | Remove acknowledgement messages; state goes to labels and comments | Removes 38 coordinator turns (31.8M) and the `send_message` grant problem (S2, D17) |
| 3 | `lab/verdict` status and digest per head | The one signal every script and every lead reads |
| 4 | Local gate before push: acceptance commands and the path check | Removes path-gap CI cycles (38% of the promotion session) and some red rounds |
| 5 | `tick.py` and the exception digest | Replaces the coordinator (33% of the trial) |
| 6 | Tier column, Sonnet-class by default | Opus builders cost 3.2× Sonnet builders |
| 7 | Task issues carry exact allowed paths, files to read and acceptance commands | Cuts scouting, the floor cost of every fresh session (2.5–3.6M measured). Of seven open task issues sampled in this session, four state allowed paths, one has "Done when" criteria and none has a "Read first" list |
| 8 | Promotion as a script | Base promotion was 5% of a 47.8M session; the computer has credentials for both repositories, so the cross-repository block (D1) does not arise |
| 9 | Keep large outputs out of contexts | Largely achieved by fixes 1 and 3: no session reads a job list. Remaining rule: logs go to files and are searched, not printed |
| 10 | Trim the per-session prefix | The trial tied the prefix size to the tool count (54.6K with 86 tools, 75.6K with 137). Local `claude -p` runs load only the tools the config names, which is smaller than a cloud session's 86–137 tools |
| 11 | Flaky required checks fixed or quarantined by ruling | Each flake costs a CI round and a fixer. Any quarantine names rows, platforms, cap and expiry |
| 12 | Advisory jobs report results as data, not as red checks; lower compaction window as a safety net (`CLAUDE_CODE_AUTO_COMPACT_WINDOW`, minimum 100000, checked in the docs) | Hygiene. Neither saves tokens once fix 1 is in |

## Fable this weekend, and the reset

Revision 3's advice stands. Fable draws on the same weekly pool as the other models and is capped at half of it, unused allowance is lost at Monday's reset, and a standing Fable lead would repeat the trial's largest cost on the scarcest allowance. Fable's work is bounded runs whose output makes cheap execution possible. In order: the machinery specified as task issues (the proposal's bundle W0), the remaining open tasks rewritten as self-contained issues with paths and acceptance commands, and root causes for the flaky required checks. The Fable reset is worth most in a heavy mid-week with Fable near its cap, not now.

## The same 23 PRs for an estimated 105–235M cache-read tokens

Revision 3's estimate is kept as a target, with two honest adjustments. It assumes the dispatcher exists and that task issues are good enough to avoid path stops; until both are true, expect the upper half of the range. And cache writes will rise, because more fresh sessions mean more cold starts (the trial measured about 65K per subagent cold start, and a full session's prefix was 55–76K); if the plan meter weights writes heavily, that eats part of the saving.

| Line | Trial (measured) | This design (estimate) | Basis |
|---|---|---|---|
| Coordinator or lead | 196M | 5–20M | Five to ten exception runs at 1–2M each |
| Builder work | inside 384M | 70–140M | Measured work phases of 2.4–8.1M per task, taken as 3–6M × 23 |
| CI waiting, acknowledgements, merge notices | 47–73% of heavy sessions | 0 | Scripts |
| Fixers | none | 20–60M | 10–15 fresh sessions at 2–4M each (assumption); the local gate should lower the count |
| Architect reviews | about 15M | 10–15M | Same structure |
| **Total cache read** | **595M** | **105–235M** | 2.5–5.5× less; 5–10M per merged PR against 25.9M |

The ledger replaces this estimate. `claude -p --output-format json` reports usage per run, so `tick.py` can write one line per session (task, role, engine, model, tokens by type, outcome) and one per merged PR. The acceptance test for the new workflow is the ledger for its first ten merged PRs: under 10M cache read per PR all-in, no session above 250K context, and no model turn whose trigger was a CI event.

## Rollout

| When | Step | What it settles |
|---|---|---|
| Now (cloud, no machine needed) | Adopt fixes 1 and 2 by prompt: builders end at push, no messages, no subscriptions. The owner or a lead run checks verdicts by hand | Most of the saving, before any script exists |
| Now | Fable or Opus writes bundle W0 as task issues; Sonnet builders implement `lab/verdict`, the path check and `tick.py` | The machinery, built by the workflow it replaces |
| Alongside | Calibrate the meter: three 20-minute sessions (read-heavy, output-heavy, cold-start-heavy), recording tokens by type and the usage percentage before and after | Whether later tuning should shorten contexts or cut cold starts and output |
| Next week | Set up the computer: agent user, token, the two logins, config file, firewall. Run `tick.py --once` by hand for three tasks, then the loop with two slots | The ledger against the estimate; whether `claude -p` is on plan auth with the one-hour cache |
| Next week | Force one limit on each engine on a throwaway task and record what the script sees | The limit detection strings and the cooldown rule |
| About 2026-12-03 | Link the Console organization, set the spend limit, run one plain Haiku call and one `claude -p` call with the key | Whether the credit covers `claude -p` |
| Later | One light task on a cheap engine, if the owner wants the sixth pool | Whether it can follow the builder contract |
| Later | Copy the machinery to the other projects | It is one status, one label set, one script and three prompts; only the issues are project-specific |

## What is still unknown

- How the plan meter weights cache reads, cache writes and output. Unpublished; the calibration step measures it.
- The exact text and exit code each CLI gives at a plan limit. Reported inconsistently; the forced-limit test records it.
- Codex Plus limits per window and per week, and whether cloud tasks share the pool with the CLI. Unpublished or conflicting.
- Whether an API-key `claude -p` run draws on the Max plan's API credit. The support article says yes and one Console page said no (revision 3); the day-one run settles it.
- `--bare` mode never reads the plan login, so the dispatcher must not use it for plan-funded runs, and must be retested if a CLI upgrade makes it the default for `-p`.
- How many parallel `claude -p` processes still count as ordinary individual use. The terms give no number; start with two slots.

## Conclusion

The trial's cheapest sessions were the ones that read state from GitHub, did one job and ended. The redesign makes every session like that, and gives the rest to scripts. What revision 4 adds is that this same property, all state in GitHub and no session holding memory, is also what the owner asked for separately: a computer that can drop off the network without losing work, and leads and builders on different vendors that can take over from each other when a plan runs out. They are one design decision, not three.

Signed: claude (owner's research session, review of revision 3), 2026-11-28
