<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Workflow analysis: production window 2026-12-05, 01:05–10:43 ET

Outside-consultant read of the evidence report (`wirescape_production_cycle_evidence_2026-12-05_v2.md`) against Workflow v3 at `origin/main` = `6dd8dd4c`. Five scouts read the report and the repo; I checked the lines the main conclusions rest on. Dollars are the report's API-equivalent figures for hosted jobs only. Figures marked "derived" are my arithmetic. Savings estimates overlap and should not be summed.

## 1. The short version

The nine mixing modules were built in 27 minutes for $5.30. Getting them onto `main` took a further 4 to 8 hours each, and the window cost $38.62 in total (report §2, §6.2, §6.3).

The builders were not the problem. Three things were:

1. Nine PRs were released together into a gate chain that no PR had yet passed, so every unknown was hit nine times at once.
2. The blocking gate needed an Architect ruling and a docs PR per module, for a number that follows a formula.
3. While the PRs were blocked on things only the Architect or CI could clear, the workflow kept starting model jobs that could not clear them, and escalated those jobs to Opus.

| Where the $38.62 went | $ | Share | Note |
|---|---|---|---|
| Lead | 12.57 | 32.6% | 20 of 28 runs on Opus; no code or docs edits in any run (§8.2) |
| Hosted Architect | 10.66 | 27.6% | 4 cadence full reviews = $4.91; 5 jobs on adjacent work only = $4.50 (§9.1) |
| Builders | 7.18 | 18.6% | half of all written output; the nine modules = $5.30 |
| Fixers | 4.50 | 11.7% | 16 of 23 pushed nothing (§7.1) |
| Independent review | 3.36 | 8.7% | 3 jobs = 67% of it, all next to Architect runs (§10.1) |
| Workflow + design review | 0.34 | 0.9% | |

Coordination and review took 69.8% of the cost and produced 38.3% of the output (§3.2). The five manual cloud Architect sessions have no usage data, so the real coordination share is higher.

## 2. What went wrong, and why

### C1. Fan-out before one task had passed the whole pipeline
Eight tasks were dispatched in one Tick pass at 02:26:47 (§6.1). Three unknowns then surfaced on all of them together:

| Unknown | First seen | Effect |
|---|---|---|
| Hosted builders had no network, so `must pass` could not run | 02:47 | 8 PRs handed off as partial; a non-`done` handoff holds the PR with `needs/lead` (§13.4, AUTOMATION.md:161) |
| `main` went red when two individually green PRs (#1483, #1484) were both on it | 02:19:38, diagnosed 03:52:38 | every open PR red for 1h 53m (§13.1) |
| The M1 paired benchmark compares a new module with a stub, so every module "regressed" by 174% to 1858%; only 3 declaration slots existed for 9 modules | 04:01:54; cap lifted 07:50:30 | each module needed a declared ceiling before merge (§13.2) |

One module sent through first would have found all three at the cost of one PR.

### C2. A formula was routed through the most expensive, most serial role
All six measured ceilings equal ceil-to-50 of 1.3 × the measurement (§13.2). Even so, each batch needed a Lead measurement report, an Architect ruling, a docs PR, a landing, a branch update, CI and an approval. There were four rulings, four landings and four merge clusters, each cluster 28 to 94 minutes after its landing (§5.2). Approval to merge took 1 to 4 minutes, so approval was never the slow stage.

The first batch waited 1h 47m 35s because five Architect docs PRs were open at once and conflicted in `RULINGS.md`, a single file every ruling appends to (§13.3).

### C3. Retries escalate on repetition, with no check that the job can fix the cause
- Fixers: a red PR gets a fixer, and a second failure gets the next model tier (§7.3). The only guard is "red on `main` too" (AUTOMATION.md:46). After `main` was fixed at 04:13 the PRs were red on the missing declaration, which sits outside every task's paths. Result: 11 `no_commit` runs, and limiter, gate and envelope follower each failed twice with the second run on a costlier model. About $1.90 of fixer spend names a cause outside the task (derived from §7.4); non-push runs total $2.09.
- Lead: `opus_after: 2` in `tools/lab/config.json` moves the Lead to Opus on repetition. From 04:01:54 it ran Opus in 20 of 21 runs (§8.1), mostly on items blocked by someone else.

### C4. Tick creates the state changes that wake the Lead
Checked at source:
- The Lead wakes on any item whose key (number, head or body hash, labels) is new, with no daily count (AUTOMATION.md:94).
- Tick calls `update_branch` once per `main` commit on a red PR that is behind (AUTOMATION.md:45). That makes a new head.
- The stuck list adds `needs/lead` once per item and head (AUTOMATION.md:330-335).

So each of the 31 commits to `main` could give every red PR a new head, and each new head is a new Lead state. There were 62 branch updates on the nine PRs (§6.3). The report shows the symptom: runs where the heads changed and the hold reason did not (§8.4), three consecutive runs restating the same cause for $1.64, and 14 runs ($5.45) before the Lead's first approval (§8.1). I have not replayed the dispatches, so the link from mechanism to each run is inferred.

Nineteen of the 31 commits were docs and workflow changes (§5.1), several from the Architect working on adjacent items during the clog. Those commits fed this loop.

### C5. The Lead had no authority over anything that blocked it
The blocks were a red `main`, the missing declarations, Architect-only docs and the design review. The Lead cannot land docs, declare a ceiling or approve a docs PR (§8.1, 04:14:21). Its applied work was 69 comments, 24 label changes and 8 approvals. A Lead run during a shared block is therefore a status report at Opus price. Lead and Architect also loaded the same state twice: 8 of 11 Lead/Architect pairs are within 8m 20s (§12).

### C6. Opus runs on a clock
The Architect full review ran four times on its 180-minute cadence regardless of queue state: $4.91, 46% of Architect cost (§9.1). The trigger is "development is active", which a clogged queue always satisfies.

## 3. Conclusions about the design

| # | Conclusion | Basis |
|---|---|---|
| 1 | v3's own rule, "scripts find work, models judge it", is broken wherever a model is woken to observe a wait. A hold is data and Tick should compute it. | C3, C4 |
| 2 | The Lead did not do what 0034 created it for. The goal was a Sonnet Lead that spares Opus Architect runs. It ran Opus 71% of the time and cost more than the hosted Architect ($12.57 against $10.66), and the Architect still ran 12 hosted and 5 cloud sessions. | §3.3, 0034:31-32 |
| 3 | The Lead's overturn test (resolve at least half its items without the Architect, at lower cost per item, 0034:558) has no measurement behind it. On this window it looks failed. | S5 scout; unverified |
| 4 | Lead cost is mostly reading, not judging. Lead Opus runs wrote 871k cache tokens against 122k output tokens. Each run rebuilds its pack from cold, so run count drives the cost. | §3.3 |
| 5 | Builders are the cheapest and most productive part. Haiku builders cost $0.51 per merged module including fixers against $1.21 for Sonnet, and all merged (n = 3 against 6, queue position confounded). | §6.4 |
| 6 | "Usage is observed, not restricted" leaves nothing to stop a loop. The Haiku workflow reviewer suggested `critical` at 03:53:46 and dispatch behaviour did not change. | §13.1, §10.2 |
| 7 | The design-review gate is undefined in practice: one run with zero actions, four Lead statements that it is still due, and three module merges with no recorded Lead approval. | §10.1, §5.2 |

## 4. Options

Work: S = a config value or a written convention; M = one small Tick PR; L = several PRs or an owner setting.

### Quick wins

| # | Change | Work | Saves or fixes | Risk |
|---|---|---|---|---|
| Q1 | Canary rule: when a plan files sibling tasks, release one and make the rest `depends:` on its merge | S (Architect filing convention) | Each shared problem costs one PR, not nine. Addresses most of C1, C3 and C4 | Adds one build-to-merge cycle before the fan-out |
| Q2 | Lead stays on Sonnet: turn off `opus_after`, or allow Opus only when an approval is pending | S (owner: model settings) | About $5 to $6 of this window (derived from the Sonnet/Opus fixer cost ratio of about 2.2) | Weaker judgement on hard approvals |
| Q3 | Full review only when no Architect run happened in the last 3 hours, or 1 to 2 a day | S (`full_review` config) | $2.50 to $4.90 | Slower drift detection; the workflow reviewer still watches for $0.19 |
| Q4 | A fixer that returns `no_commit` or `unrelated` ends the fix rounds for that head; no tier step-up | M | $1.40 to $2.10 | A failure a stronger model could fix waits for a person or the Lead |
| Q5 | Lead wake ignores a head that changed only through Tick's own `update_branch`; add an hourly cap | M | Removes the C4 loop; perhaps a third to half of Lead runs | A real change hidden behind a branch update; a verdict change should still wake |
| Q6 | `update_branch` only when the PR is otherwise ready to merge, and never for a docs-only commit | M | 62 updates fall to roughly one per PR; fewer CI reruns and new heads | The combined state is tested later; the final update before merge still tests it |
| Q7 | Put the build dependencies in the hosted runner image so `must pass` runs | M (workflow file) | No partial handoffs; removes the 02:47 to 03:18 Lead runs | Low |
| Q8 | One file per ruling, with the index generated; one open Architect docs PR at a time | S to M | Removes the 1h 47m docs conflict; fewer independent reviews | Low |

### Mechanism changes

| # | Change | Work | Saves or fixes | Risk |
|---|---|---|---|---|
| M1 | New-module benchmark rule: for a stub baseline, a script computes the ceiling by the formula and the declaration ships in the module PR with an expiry; the Architect audits the batch afterwards | M to L (a new rule, so Architect and possibly owner) | Takes the Architect off the critical path: four ruling-to-merge cycles and most Lead waiting runs | Sits close to "never loosen to pass"; keep it to stub baselines with a forced real baseline at expiry. Alternative: skip the paired benchmark for a new module and record its absolute cost in `facts/` |
| M2 | Shared-cause breaker: when 3 or more open PRs are red on the same check, Tick stops fixers and Lead wakes for them and opens one item. The thresholds already exist in the `health` config, observe-only | M | Most of the 03:50 to 05:54 fixer window ($4.17 spent in it) and the Lead restatements | A wrong grouping holds unrelated PRs; needs a manual release |
| M3 | `blocked-by: #N` written by Tick; no model job starts on that PR until #N closes | M | The general form of Q4, Q5 and M2 | More state for Tick to keep correct |
| M4 | Merge queue: test the combined state, then merge | L (branch protection, owner) | Prevents a red `main` from two green PRs; replaces per-commit branch updates | Changes the merge path; availability on this repo plan unverified |
| M5 | Freeze non-urgent docs and workflow merges while several product PRs wait | S to M | Each such commit cost up to nine branch updates | Fixes needed to clear the clog must be exempt |

### Role options for the Lead

| Option | What changes | Work | Effect | Risk |
|---|---|---|---|---|
| A | Keep the roles; apply Q1 to Q8 | Lowest | Lead falls to perhaps $3 to $5 a window | The Lead's lack of authority (C5) remains |
| B | Lead becomes a Sonnet-only triage step with a fixed output: approve, request changes, blocked by #N, or send to the Architect | M | Removes restatement and the Opus cost | Hard items take one more hop |
| C | Merge Lead and Architect into one coordinator run; a Sonnet subagent prepares the digest and Opus decides | M to L | One pack load in place of two; removes the 6 to 50 minute Lead-to-Architect handoff (§12) | Opus does routine work, against 0034's stated goal; one serial seat |
| D | Remove the hosted Lead: Tick rules (M2, M3, Q4) hold blocked work, and the 8 approvals go to the Architect batch | M | Saves most of the $12.57 | The Architect queue grows; approval was never the slow stage, so latency risk is small |
| E | Give the Lead the authority it lacked: land formula declarations and order branch updates | S (rule change) | Its runs become actions | Authority creep on a hand-judged list |

### Smaller items
- Builders: try Haiku first for templated module tasks once a scaffold exists; alternate models on the next fan-out to get a fair comparison.
- Design review: either enforce it in the merge check or drop it for modules with no UI.
- Ledger: add one field per dispatch for the wake reason. It makes C4 and the 0034:558 test measurable.
- Lead pace: 10 of 27 dispatch gaps were under the configured 10 minutes (§8.3). Check whether the gap is enforced.

## 5. What I would do first

1. Today, config and conventions only: Q2, Q3, Q1, Q8.
2. This week, four small Tick PRs: Q7, Q4, Q5, Q6.
3. Then M1 and M2, which remove the two causes of this particular clog.
4. Run one more module cycle with the wake-reason field, then choose between B and D for the Lead on the 0034:558 test.

Rough effect on a window like this one: $10 to $14 less (26 to 36%), and merge within one to two hours of the build once the gates are known. This is an estimate, not a measurement.

## Unverified

- The link between Tick branch updates and individual Lead runs (no dispatch replay; report §15 G3).
- Per-record causes for 8 of the 20 fixer records in the 03:50 to 05:54 window.
- The Sonnet/Opus price ratio behind Q2 (derived from fixer rows, not from a price list).
- Cloud Architect session usage and the subscription-meter effect (§3.5, §9.2).
- How the three modules without a recorded Lead approval were merged (§5.2).
- The Haiku against Sonnet builder comparison (n = 3 against 6, confounded).
- Whether the Lead pilot's own measurements exist in `facts/`.
- Merge queue availability for this repo.
- CI latency per head and runner slot use (not in the report).
