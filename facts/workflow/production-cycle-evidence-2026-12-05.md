<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Wirescape Lab — production-cycle evidence report (v2, tightened)

**Date:** 2026-12-05 (America/New_York, EST, UTC−05:00)  
**Reporting window:** 01:05:00–10:42:59 EST (06:05:00–15:42:59 UTC)  
**Production marker:** 01:05:42 proposal commit → 10:42:00 final MIX DSP commit (9 h 36 m 18 s)  
**Type:** retrospective data audit. Tables carry the data; comments under each table state observed patterns. No recommendations, policy proposals, repo edits or causal attributions.  
**Derived from:** `wirescape_production_cycle_evidence_2026-12-05.md` (v1). Every aggregate was recomputed from the 102 ledger rows in Appendix A and cross-checked against v1 (§1).  
**Status:** posted 2026-12-05 from branch `claude/ecstatic-hypatia-13aqm6` (`054fd26`). Headline figures re-checked against ledger #856, `main` and the PR records by the Architect review in proposal 0040; no numeric difference found. One addition to §13.3: the conflict was on #1501, which went dirty after #1502 merged.

## 0. Reading guide

**Scope.** Primary cohort: proposal 0038's mixing-module cycle (MIX-0 scaffold + nine DSP modules). The window also contains other product work (P7b chaos_lite, S1d Linux plan-order facts), workflow/tooling repairs, and Architect/Lead/review activity that is not attributed to MIX unless a task ID or report says so. Workflow fixes before 01:05 are out of scope. The MIX-DEMO launch (10:10:01) is in scope; its completion and the later Lead run are not.

**Sources.** [Ledger #856](https://github.com/kalharbi11/wirescape-lab/issues/856), [board and signed run reports #855](https://github.com/kalharbi11/wirescape-lab/issues/855), [health #1381](https://github.com/kalharbi11/wirescape-lab/issues/1381), [main commit history](https://github.com/kalharbi11/wirescape-lab/commits/main/), linked task/PR records, and source files pinned at final MIX commit `e448293f314758d5623f147b24d11b8f10903a77`.

**Conventions**
- Times are EST. Ledger `t` is the record/publication time of a job, not its launch; a job launched before the boundary can appear. Tick `dispatch` operations are counted separately from job records.
- `duration_ms` is model/session time, not runner occupancy or CI time. Model minutes across roles overlap and cannot be subtracted from elapsed time.
- Tokens are raw ledger fields (`input` = fresh input, `cache_write`, `output`, `cache_read`). Cost is ledger `cost_usd` (API-equivalent accounting, not a subscription charge). Costs are summed from the six-decimal row values.
- Outcome (`ok`, `no_commit`, …) is a reported status, not a productivity judgment. Action counts are applied operations, not unique targets.
- **Derived** marks a value computed in this report from v1 rows (not stated in v1). **Coded** marks analyst classification carried over from v1 (scope tags, Lead primary-activity). Mixed-purpose runs are not split into token shares.
- No cloud-session token data exists; the five manual Architect records have null usage and no cost is imputed.

**Section map (v1 → v2)**

| v1 | v2 | Change |
| --- | --- | --- |
| §1 Scope/conventions | §0 | condensed |
| §2 Census, §2.1–2.4 | §2, §3 | merged role/model tables; added shares, cost per model-minute, coordination vs production split |
| §3 Phases, §3.1 commits | §4, §5 | added hourly table; commits grouped with merge/declaration timing |
| §4 Builders | §6 | build run and post-PR tables separated; model comparison and direct-cost-by-task added |
| §5 Fixers | §7 | added reason×outcome, model×outcome, per-task sequences, time concentration |
| §6 Lead, §9.2–9.3 | §8 | run list, dispatch timing (dispatch→report, report→next dispatch) and pack comparisons in one section |
| §7 Architect | §9 | added inter-run gaps, scope-tag totals |
| §8 Reviews/Tick | §10, §11 | added Architect adjacency and cadence gaps |
| §9.4 overlap | §12 | unchanged data |
| §10 Obstacles | §13 | prose converted to timeline/fact tables |
| — | §14 | new: pattern register (cross-table, factual) |
| §11 Limitations | §15 | unchanged data |
| §9.1 pinned source | Appendix C | moved |

## 1. Verification log

Recomputation from Appendix A (102 rows) against v1's tables, cell by cell, by script. The source report was the only input; no repository or GitHub access was used, so links were not re-fetched.

| Check | v1 value | Recomputed | Result |
| --- | --- | --- | --- |
| Hosted jobs / tokens (input, cache write, output, cache read) | 102 / 5,706 / 4,185,032 / 1,085,771 / 66,653,974 | 102 / 5,706 / 4,185,032 / 1,085,771 / 66,653,974 | match |
| API-equivalent total | $38.6168 (App. B: $38.616775) | $38.616779 (sum of six-decimal rows) | match; $0.000004 rounding difference |
| Role totals, shares and means (7 roles; two tables) | §2.1 | recomputed | match (all cells) |
| Role × model (12 rows), per-job means, model totals (3 rows) | §2.2 (three tables) | recomputed | match (all cells) |
| Reason and outcome tables | §2.3 | recomputed | match |
| Phase table (5 phases × 10 columns) | §3 | recomputed with v1 boundaries | match |
| Builder per-task rows (10) and direct cohorts (6 rows) | §4.2 (two tables) | recomputed | match (all cells); model min for nine DSP builders 68.19 vs v1 §4 prose 68.18 |
| Fixer scope table (7 rows) and Architect run-class table (2 rows) | §5, §7.2 | recomputed | match (all cells) |
| Mean/median/range of PR-record→merge for nine DSPs | 343.3 / 355.7 / 238.2–467.8 min | 343.3 / 355.7 / 238.2–467.8 | match |
| Branch updates on nine DSP PRs | 62 of 64 | 2+5+5+5+9+7+8+11+10 = 62 | match |
| Fixer outcomes (23), MIX vs other split (16 / 7), pushes (7 / 4) | §5 | recomputed | match |
| Lead primary-activity totals (5/6/7/4/6 jobs) | §6.2 | recomputed from coded rows | match |
| Lead dispatch gaps (27): min, median, <10 min, <20 min | 5m28s / 12.95 / 10 / 19 | 5m28s / 12.95 / 10 / 19 | match |
| Commit classes (31) | D10 MIX10 P2 S1 W8 | D10 MIX10 P2 S1 W8 | match |
| Narrative rows vs ledger: Lead 28, Architect 12, fixers 23, reviews 20 (output, cost, model, reason/outcome, run ID) | — | joined by time/run ID | 0 mismatches |
| Tick operations total | not stated (parts listed) | 715 operations across 148 records (derived) | n/a |
| Phase 5 end label 10:43:00 vs window end 10:42:59 | — | no hosted record falls between | no effect |

**Not verifiable from v1 alone** (taken as reported): Tick operation counts and per-PR branch-update counts; applied-action counts (comments, labels, approvals); rate-limit meter readings; benchmark percentages; which six of the 31 main commits were not Tick merges (v1 does not list them).

**Wording changes from v1** (to keep text to what is evidenced): v1's “consistent with the source flaw” for short Lead gaps is restated as the code path plus the observed gaps, without attributing cause (§8.3); v1's phrase “distinguishes late delivery gating from further implementation changes” is dropped (the observation it rests on — no fixer record after 07:14:42 — is kept, §7).

## 2. Census

| Metric | Value | Note |
| --- | --- | --- |
| Ledger records in window | 255 | 148 Tick · 102 hosted model jobs · 5 manual cloud Architect |
| Tick `dispatch` operations | 102 | 20 build · 23 fix · 28 Lead · 11 Architect · 9 independent review · 1 design review · 10 workflow review. Launch/finish balance: one earlier full-review completes in window; one demo builder launch (10:10:01) completes after it |
| Hosted jobs by role | B 19 · F 23 · L 28 · A 12 · R 9 · V 1 · W 10 | Models: Haiku 23 · Sonnet 39 · Opus 40 |
| Hosted tokens (in + cache write + cache read) | 70,844,712 | + output 1,085,771 = 71,930,483 |
| Hosted API-equivalent cost | $38.62 | model time 184.05 min (overlapping, not serial) |
| Main commits in window | 31 | 25 Tick merges + 6 not represented as Tick merge · MIX 10 · docs/rulings 10 · workflow/tooling 8 · other product 2 · guide 1 |
| Builder PR-opened records | 19 of 19 | 20 build dispatches; demo (#1469) not complete in window |
| Subagent invocations / `limit.hit=true` | 0 / 0 | among hosted records; cloud usage not measured |
| Duplicate hosted event IDs | 0 | — |

**Observations**
- Records per ledger kind: Tick 58%, hosted 40%, manual 2% of 255.
- Tick wrote 715 recorded operations in 148 records (4.83 per record); `set_status` is 48.3% of them.
- Dispatch operations (102) equal hosted job records (102) at aggregate level only; they pair by role, not one-to-one by time (see §8.3 for Lead, where FIFO pairing holds).


## 3. Spend and output by role and model

### 3.1 Hosted totals by role

| Role | Jobs | Fresh input | Cache write | Output | Cache read | API eq. | Model min |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Builder | 19 | 3,730 | 1,183,303 | 545,226 | 24,196,524 | $7.1767 | 82.55 |
| Fixer | 23 | 550 | 553,162 | 124,462 | 9,588,445 | $4.5001 | 32.81 |
| Lead | 28 | 590 | 1,070,278 | 140,296 | 11,665,735 | $12.5739 | 24.43 |
| Hosted Architect | 12 | 458 | 682,571 | 136,948 | 12,307,847 | $10.6629 | 26.13 |
| Independent review | 9 | 286 | 462,984 | 74,316 | 7,682,781 | $3.3639 | 13.03 |
| Design reviewer | 1 | 8 | 13,561 | 1,143 | 86,206 | $0.1486 | 0.21 |
| Workflow reviewer | 10 | 84 | 219,173 | 63,380 | 1,126,436 | $0.1906 | 4.89 |
| **Total** | 102 | 5,706 | 4,185,032 | 1,085,771 | 66,653,974 | $38.6168 | 184.05 |

| Role | Jobs % | Output % | Cache-write % | Cost % | Model-time % | Mean output | Mean cache write | Mean API eq. | $ per model-min | Output per model-min | Cache read : write |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Lead | 27.5% | 12.9% | 25.6% | 32.6% | 13.3% | 5,011 | 38,224 | $0.4491 | $0.515 | 5,743 | 10.9 |
| Hosted Architect | 11.8% | 12.6% | 16.3% | 27.6% | 14.2% | 11,412 | 56,881 | $0.8886 | $0.408 | 5,242 | 18.0 |
| Builder | 18.6% | 50.2% | 28.3% | 18.6% | 44.9% | 28,696 | 62,279 | $0.3777 | $0.087 | 6,605 | 20.4 |
| Fixer | 22.5% | 11.5% | 13.2% | 11.7% | 17.8% | 5,411 | 24,051 | $0.1957 | $0.137 | 3,793 | 17.3 |
| Independent review | 8.8% | 6.8% | 11.1% | 8.7% | 7.1% | 8,257 | 51,443 | $0.3738 | $0.258 | 5,705 | 16.6 |
| Workflow reviewer | 9.8% | 5.8% | 5.2% | 0.5% | 2.7% | 6,338 | 21,917 | $0.0191 | $0.039 | 12,957 | 5.1 |
| Design reviewer | 1.0% | 0.1% | 0.3% | 0.4% | 0.1% | 1,143 | 13,561 | $0.1486 | $0.691 | 5,317 | 6.4 |

**Observations**
- Lead + hosted Architect: 39.2% of jobs, 60.2% of API-eq. cost, 25.5% of output.
- Builder + fixer: 41.2% of jobs, 30.2% of cost, 61.7% of output, 62.7% of model time.
- Builders produced 50.2% of output tokens at 18.6% of cost; hosted Architect produced 12.6% of output at 27.6% of cost.
- Cost per model-minute ranges from $0.039 (workflow reviewer) and $0.087 (builder) to $0.515 (Lead) and $0.691 (design reviewer, n=1).
- Lead has the highest job count (28), a mean output of 5,011 tokens (Architect 11,412, builder 28,696), and the highest role cost ($12.57).
- Workflow reviewer: 9.8% of jobs, 0.49% of cost.
- Cache read : cache write ratio is 5.1 (workflow reviewer) to 20.4 (builder); Lead is 10.9.


### 3.2 Coordination/review roles vs production roles

| Group | Roles | Jobs | Output | Cache write | Cache read | API eq. | Model min |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Production | Builder, Fixer | 42 | 669,688 | 1,736,465 | 33,784,969 | $11.6768 | 115.36 |
| Coordination / review | Lead, hosted Architect, independent review, design review, workflow review | 60 | 416,083 | 2,448,567 | 32,869,005 | $26.9400 | 68.69 |

**Observations**
- Coordination/review: 58.8% of jobs and 69.8% of cost, but 38.3% of output and 58.5% of cache-write tokens.
- Cache-write tokens per job: production 41,344, coordination 40,809.
- “Production” here means roles that write product/test code; it does not classify individual runs by usefulness.


### 3.3 Role × model

| Role / model | Jobs | Fresh input | Cache write | Output | Cache read | API eq. | Model min | Mean output | Mean cache write | Mean API eq. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Builder / Haiku 5.5 | 9 | 3,304 | 551,697 | 308,365 | 11,811,017 | $1.0423 | 34.74 | 34,263 | 61,300 | $0.1158 |
| Builder / Sonnet 5.5 | 10 | 426 | 631,606 | 236,861 | 12,385,507 | $6.1344 | 47.81 | 23,686 | 63,161 | $0.6134 |
| Fixer / Haiku 5.5 | 5 | 164 | 156,374 | 52,050 | 3,114,916 | $0.0885 | 9.68 | 10,410 | 31,275 | $0.0177 |
| Fixer / Sonnet 5.5 | 11 | 188 | 210,800 | 38,332 | 2,802,571 | $1.5072 | 10.04 | 3,485 | 19,164 | $0.1370 |
| Fixer / Opus 5.5 | 7 | 198 | 185,988 | 34,080 | 3,670,958 | $2.9045 | 13.09 | 4,869 | 26,570 | $0.4149 |
| Lead / Sonnet 5.5 | 8 | 100 | 198,963 | 18,678 | 1,469,622 | $1.1298 | 2.77 | 2,335 | 24,870 | $0.1412 |
| Lead / Opus 5.5 | 20 | 490 | 871,315 | 121,618 | 10,196,113 | $11.4441 | 21.65 | 6,081 | 43,566 | $0.5722 |
| Hosted Architect / Opus 5.5 | 12 | 458 | 682,571 | 136,948 | 12,307,847 | $10.6629 | 26.13 | 11,412 | 56,881 | $0.8886 |
| Independent review / Sonnet 5.5 | 9 | 286 | 462,984 | 74,316 | 7,682,781 | $3.3639 | 13.03 | 8,257 | 51,443 | $0.3738 |
| Design reviewer / Opus 5.5 | 1 | 8 | 13,561 | 1,143 | 86,206 | $0.1486 | 0.21 | 1,143 | 13,561 | $0.1486 |
| Workflow reviewer / Haiku 5.5 | 9 | 78 | 200,665 | 60,497 | 1,058,986 | $0.0810 | 4.55 | 6,722 | 22,296 | $0.0090 |
| Workflow reviewer / Sonnet 5.5 | 1 | 6 | 18,508 | 2,883 | 67,450 | $0.1096 | 0.34 | 2,883 | 18,508 | $0.1096 |
| **All roles / Haiku 5.5** | 23 | 3,546 | 908,736 | 420,912 | 15,984,919 | $1.2117 | 48.96 | 18,301 | 39,510 | $0.0527 |
| **All roles / Sonnet 5.5** | 39 | 1,006 | 1,522,861 | 371,070 | 24,407,931 | $12.2450 | 74.00 | 9,515 | 39,048 | $0.3140 |
| **All roles / Opus 5.5** | 40 | 1,154 | 1,753,435 | 293,789 | 26,261,124 | $25.1601 | 61.09 | 7,345 | 43,836 | $0.6290 |

**Observations**
- Opus: 40 jobs (39.2%), 65.2% of cost. Haiku: 23 jobs (22.5%), 3.1% of cost and 38.8% of output tokens.
- Opus by role: Architect 12/12 jobs; Lead 20/28 jobs = 91.0% of Lead cost; Fixer 7/23 jobs = 64.5% of fixer cost; design reviewer 1/1.
- Builder Haiku (n=9) mean output 34,263 vs Sonnet (n=10) 23,686; mean API eq. $0.1158 vs $0.6134. Task mix differs by model (§6.4).
- Lead Sonnet (n=8) mean cache write 24,870 vs Lead Opus (n=20) 43,566; the model switch coincides with larger packs (§8.1).
- Workflow reviewer ran on Haiku in 9 of 10 jobs; the one Sonnet job cost $0.1096 vs mean Haiku $0.0090.


### 3.4 Ledger reasons and outcomes

| Role | Ledger reason | Jobs | Cache write | Output | API eq. |
| --- | --- | --- | --- | --- | --- |
| Builder | build | 19 | 1,183,303 | 545,226 | $7.1767 |
| Fixer | red | 18 | 433,773 | 91,725 | $3.7120 |
| Fixer | review | 5 | 119,389 | 32,737 | $0.7881 |
| Lead | dispatch | 1 | 29,902 | 1,411 | $0.1485 |
| Lead | item | 27 | 1,040,376 | 138,885 | $12.4254 |
| Hosted Architect | batch | 7 | 372,962 | 63,707 | $5.2777 |
| Hosted Architect | full-review | 4 | 276,701 | 67,292 | $4.9147 |
| Hosted Architect | waited | 1 | 32,908 | 5,949 | $0.4706 |
| Independent review | dispatch | 1 | 21,176 | 2,336 | $0.1243 |
| Independent review | waited | 8 | 441,808 | 71,980 | $3.2396 |
| Design reviewer | waited | 1 | 13,561 | 1,143 | $0.1486 |
| Workflow reviewer | cadence | 6 | 128,827 | 36,818 | $0.0508 |
| Workflow reviewer | report | 4 | 90,346 | 26,562 | $0.1398 |

| Role | Outcome | Jobs | Output | API eq. |
| --- | --- | --- | --- | --- |
| Builder | pr_opened | 19 | 545,226 | $7.1767 |
| Fixer | error | 1 | 1,641 | $0.0819 |
| Fixer | fix_pushed | 7 | 64,174 | $2.4111 |
| Fixer | infra | 1 | 1,255 | $0.0728 |
| Fixer | no_commit | 11 | 43,242 | $1.4111 |
| Fixer | out_of_path | 1 | 7,221 | $0.0121 |
| Fixer | unrelated | 2 | 6,929 | $0.5110 |
| Lead | ok | 28 | 140,296 | $12.5739 |
| Hosted Architect | ok | 12 | 136,948 | $10.6629 |
| Independent review | ok | 9 | 74,316 | $3.3639 |
| Design reviewer | ok | 1 | 1,143 | $0.1486 |
| Workflow reviewer | ok | 10 | 63,380 | $0.1906 |

**Observations**
- Builder: 19/19 `pr_opened`. Lead, Architect, reviewers: 100% `ok`; for coordinators `ok` records successful job execution only.
- Fixer: 7 `fix_pushed` of 23 (30%); non-push outcomes 16 (46.4% of fixer cost): no_commit 11, unrelated 2, infra 1, error 1, out_of_path 1.
- Lead reasons: `item` 27, `dispatch` 1. Architect: `batch` 7, `full-review` 4, `waited` 1. Independent review: `waited` 8, `dispatch` 1. Workflow review: `cadence` 6, `report` 4.


### 3.5 Subscription meter (account level, not attributable)

| EST | Source job | 7-day utilization | 5-hour utilization |
| --- | --- | --- | --- |
| 01:07:53 | first hosted record in window | 0.63 | 0.05 |
| 05:50:06 | Lead run | — | 0.39 |
| 05:53:00 | next observation | — | 0.00 (consistent with window reset) |
| 10:09:08 | last observation (Architect) | 0.67 | 0.13 |

**Observations**
- 7-day utilization displayed +4 percentage points over the window (rounding, shared-account and cloud usage not separable). No rate-limit hit among the 102 jobs. No end-of-window sample at 10:42.


## 4. Time distribution

### 4.1 By clock hour (EST, by ledger record time)

| Hour | Hosted jobs | B | F | L | A | R+V | W | Output | API eq. | Main commits (class) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 01:00 | 16 | 7 | 1 | 3 | 2 | 2 | 1 | 120,382 | $4.44 | 8 (D3, S1, W4) |
| 02:00 | 13 | 9 | 0 | 1 | 1 | 1 | 1 | 489,674 | $6.35 | 2 (D1, MIX1) |
| 03:00 | 11 | 0 | 4 | 3 | 2 | 1 | 1 | 66,857 | $3.37 | 1 (P1) |
| 04:00 | 22 | 1 | 12 | 5 | 2 | 1 | 1 | 155,682 | $7.47 | 2 (W2) |
| 05:00 | 12 | 1 | 5 | 2 | 1 | 1 | 2 | 82,628 | $5.53 | 3 (D2, W1) |
| 06:00 | 3 | 0 | 0 | 1 | 0 | 2 | 0 | 9,862 | $0.97 | 1 (MIX1) |
| 07:00 | 13 | 1 | 1 | 6 | 2 | 2 | 1 | 94,948 | $6.12 | 7 (D2, MIX3, P1, W1) |
| 08:00 | 6 | 0 | 0 | 5 | 0 | 0 | 1 | 29,803 | $2.52 | 3 (MIX3) |
| 09:00 | 4 | 0 | 0 | 2 | 1 | 0 | 1 | 18,641 | $1.14 | 1 (D1) |
| 10:00 | 2 | 0 | 0 | 0 | 1 | 0 | 1 | 17,294 | $0.71 | 3 (D1, MIX2) |

**Observations**
- 01:00–05:59: 74 of 102 jobs (72.5%) and $27.15 (70.3%). 06:00–10:42: 28 jobs, $11.46. Cumulative cost passes 50% at 04:54:02 ($19.37).
- Hours 01–02 contain 56.2% of all output tokens (610,056), concentrated in the DSP fan-out (hour 02: 9 of 13 records are builders; hour-02 output 489,674).
- Hour 04 is the densest: 22 records, 12 of them fixers, $7.47. Hour 06 is the sparsest before 08:00 (3 records).
- After 08:00: 12 records (7 Lead, 3 workflow review, 2 Architect; 0 builder/fixer/independent review) and 5 of 10 MIX commits (08:37:04, 08:54:42, 08:55:40, 10:04:33, 10:42:00).
- Last builder record is 07:17:05 (M1-STUB); last fixer record is 07:14:42. Seven of the nine DSP merges (limiter 07:17:58 onward) follow both records; the final five (08:37:04–10:42:00) occur with no builder, fixer or independent-review record in the ledger.


### 4.2 By phase (v1 boundaries; verified)

| Phase (end exclusive) | Label (v1) | Jobs | B | F | L | A | R | V | W | Output | Cache write | API eq. | of which Lead | Output per $ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 01:05:00–02:19:40 | Queue creation / scaffold | 18 | 7 | 1 | 3 | 3 | 3 | 0 | 1 | 135,023 | 648,166 | $5.32 | $0.36 | 25,363 |
| 02:19:40–04:13:09 | DSP fan-out / shared CI failure | 32 | 10 | 10 | 6 | 3 | 1 | 0 | 2 | 619,854 | 1,575,757 | $11.38 | $1.70 | 54,449 |
| 04:13:09–06:32:59 | Shared pin fixed / M1 and docs conflicts | 26 | 1 | 11 | 6 | 2 | 3 | 0 | 3 | 169,065 | 1,021,053 | $11.27 | $4.09 | 14,999 |
| 06:32:59–07:50:32 | First DSP batch / M1-STUB fix | 12 | 1 | 1 | 5 | 1 | 2 | 1 | 1 | 84,908 | 439,079 | $4.97 | $2.78 | 17,098 |
| 07:50:32–10:43:00 | Remaining DSPs / demo launch | 14 | 0 | 0 | 8 | 3 | 0 | 0 | 3 | 76,921 | 500,977 | $5.67 | $3.65 | 13,563 |

**Observations**
- Output per recorded dollar: 25,363 (Ph1), 54,449 (Ph2), 14,999 (Ph3), 17,098 (Ph4), 13,563 (Ph5).
- Phase cost is not proportional to phase output: Ph3 ($11.27) ≈ Ph2 ($11.38) with 27% of Ph2's output; Ph5 ($5.67) exceeds Ph4 ($4.97) with 91% of its output.
- Phase boundaries are event-defined by v1 (MIX-0 merge, shared-pin merge, first DSP merge, M1-STUB merge), so phases differ in length: 1h14m40s, 1h53m29s, 2h19m50s, 1h17m33s, 2h52m28s.
- Lead jobs per phase: 3, 6, 6, 5, 8; builders: 7, 10, 1, 1, 0; fixers: 1, 10, 11, 1, 0.


## 5. Production output: main commits, merges, declarations

### 5.1 Main commits in window (31)

Classes (v1 coding of dominant change): **MIX** scaffold/DSP · **P** other product/facts · **D** docs/architecture/ruling · **W** workflow/test/benchmark code · **S** product support docs. No line counts are used.

| Class | Commits |
| --- | --- |
| MIX | 10 |
| P | 2 |
| D | 10 |
| W | 8 |
| S | 1 |
| **Total** | 31 |

| EST | PR | Commit | Class | Change |
| --- | --- | --- | --- | --- |
| 01:05:42 | [#1458](https://github.com/kalharbi11/wirescape-lab/pull/1458) | [`fad06b0`](https://github.com/kalharbi11/wirescape-lab/commit/fad06b0) | D | 0038 mixing proposal, nine tasks + scaffold |
| 01:07:15 | [#1431](https://github.com/kalharbi11/wirescape-lab/pull/1431) | [`95e50bd`](https://github.com/kalharbi11/wirescape-lab/commit/95e50bd) | W | Cloud wake issue labels only (protected workflow) |
| 01:09:26 | [#1475](https://github.com/kalharbi11/wirescape-lab/pull/1475) | [`2cdd8c5`](https://github.com/kalharbi11/wirescape-lab/commit/2cdd8c5) | D | Mixing task numbers, A254 merge note |
| 01:10:51 | [#1477](https://github.com/kalharbi11/wirescape-lab/pull/1477) | [`6ff06ec`](https://github.com/kalharbi11/wirescape-lab/commit/6ff06ec) | S | Module build guide matches catalogue |
| 01:12:38 | [#1480](https://github.com/kalharbi11/wirescape-lab/pull/1480) | [`a0ae672`](https://github.com/kalharbi11/wirescape-lab/commit/a0ae672) | D | A261 review precedence / test pin tasks |
| 01:24:19 | [#1482](https://github.com/kalharbi11/wirescape-lab/pull/1482) | [`5485e1b`](https://github.com/kalharbi11/wirescape-lab/commit/5485e1b) | W | PROMO-A97 promotion automation |
| 01:30:52 | [#1484](https://github.com/kalharbi11/wirescape-lab/pull/1484) | [`a2e28ff`](https://github.com/kalharbi11/wirescape-lab/commit/a2e28ff) | W | TEST-PIN explicit folder IDs |
| 01:42:27 | [#1476](https://github.com/kalharbi11/wirescape-lab/pull/1476) | [`fbfca28`](https://github.com/kalharbi11/wirescape-lab/commit/fbfca28) | W | TICK-EV own-event red-check filtering |
| 02:17:25 | [#1486](https://github.com/kalharbi11/wirescape-lab/pull/1486) | [`a0d6e55`](https://github.com/kalharbi11/wirescape-lab/commit/a0d6e55) | D | A262 renumber hosted record / queue note |
| 02:19:38 | [#1483](https://github.com/kalharbi11/wirescape-lab/pull/1483) | [`58ddc5c`](https://github.com/kalharbi11/wirescape-lab/commit/58ddc5c) | MIX | MIX-0 scaffold and register nine modules |
| 03:08:05 | [#1430](https://github.com/kalharbi11/wirescape-lab/pull/1430) | [`62801e0`](https://github.com/kalharbi11/wirescape-lab/commit/62801e0) | P | S1d Linux x64 plan-order facts |
| 04:13:07 | [#1500](https://github.com/kalharbi11/wirescape-lab/pull/1500) | [`d09ad4d`](https://github.com/kalharbi11/wirescape-lab/commit/d09ad4d) | W | MAIN-PIN shared foundation test correction |
| 04:57:23 | [#1481](https://github.com/kalharbi11/wirescape-lab/pull/1481) | [`72d4c8d`](https://github.com/kalharbi11/wirescape-lab/commit/72d4c8d) | W | LAB-BLOCKED task filing |
| 05:00:05 | [#1502](https://github.com/kalharbi11/wirescape-lab/pull/1502) | [`2ab4c2d`](https://github.com/kalharbi11/wirescape-lab/commit/2ab4c2d) | D | A266 fixture correction, P7b release |
| 05:53:55 | [#1485](https://github.com/kalharbi11/wirescape-lab/pull/1485) | [`b6f3851`](https://github.com/kalharbi11/wirescape-lab/commit/b6f3851) | W | REVIEW-PREC same-head change requests |
| 05:55:35 | [#1504](https://github.com/kalharbi11/wirescape-lab/pull/1504) | [`58257f1`](https://github.com/kalharbi11/wirescape-lab/commit/58257f1) | D | A267 re-land A263–265 incl. M1 declarations |
| 06:32:59 | [#1490](https://github.com/kalharbi11/wirescape-lab/pull/1490) | [`c8f856e`](https://github.com/kalharbi11/wirescape-lab/commit/c8f856e) | MIX | EQ |
| 07:14:28 | [#1488](https://github.com/kalharbi11/wirescape-lab/pull/1488) | [`0b27f9c`](https://github.com/kalharbi11/wirescape-lab/commit/0b27f9c) | MIX | Compressor |
| 07:17:58 | [#1489](https://github.com/kalharbi11/wirescape-lab/pull/1489) | [`80386f4`](https://github.com/kalharbi11/wirescape-lab/commit/80386f4) | MIX | Limiter |
| 07:29:15 | [#1494](https://github.com/kalharbi11/wirescape-lab/pull/1494) | [`94e8051`](https://github.com/kalharbi11/wirescape-lab/commit/94e8051) | MIX | Gate |
| 07:41:24 | [#1503](https://github.com/kalharbi11/wirescape-lab/pull/1503) | [`fecf332`](https://github.com/kalharbi11/wirescape-lab/commit/fecf332) | P | P7b chaos_lite promotion |
| 07:46:12 | [#1507](https://github.com/kalharbi11/wirescape-lab/pull/1507) | [`c0e42a9`](https://github.com/kalharbi11/wirescape-lab/commit/c0e42a9) | D | A268 M1-STUB policy |
| 07:50:30 | [#1508](https://github.com/kalharbi11/wirescape-lab/pull/1508) | [`d92cafe`](https://github.com/kalharbi11/wirescape-lab/commit/d92cafe) | W | M1-STUB code fix |
| 07:53:46 | [#1509](https://github.com/kalharbi11/wirescape-lab/pull/1509) | [`1efc824`](https://github.com/kalharbi11/wirescape-lab/commit/1efc824) | D | A269 batch 2 declarations |
| 08:37:04 | [#1492](https://github.com/kalharbi11/wirescape-lab/pull/1492) | [`eb2fc7c`](https://github.com/kalharbi11/wirescape-lab/commit/eb2fc7c) | MIX | Stereo tool |
| 08:54:42 | [#1491](https://github.com/kalharbi11/wirescape-lab/pull/1491) | [`03efa19`](https://github.com/kalharbi11/wirescape-lab/commit/03efa19) | MIX | Saturator |
| 08:55:40 | [#1493](https://github.com/kalharbi11/wirescape-lab/pull/1493) | [`36120f3`](https://github.com/kalharbi11/wirescape-lab/commit/36120f3) | MIX | Envelope follower |
| 09:36:16 | [#1510](https://github.com/kalharbi11/wirescape-lab/pull/1510) | [`e8f4d44`](https://github.com/kalharbi11/wirescape-lab/commit/e8f4d44) | D | A270 transient shaper declaration |
| 10:04:33 | [#1495](https://github.com/kalharbi11/wirescape-lab/pull/1495) | [`d5419c8`](https://github.com/kalharbi11/wirescape-lab/commit/d5419c8) | MIX | Transient shaper |
| 10:10:59 | [#1511](https://github.com/kalharbi11/wirescape-lab/pull/1511) | [`1f0f6b0`](https://github.com/kalharbi11/wirescape-lab/commit/1f0f6b0) | D | A271 mix filter declaration / demo dispatch |
| 10:42:00 | [#1496](https://github.com/kalharbi11/wirescape-lab/pull/1496) | [`e448293`](https://github.com/kalharbi11/wirescape-lab/commit/e448293) | MIX | Mix filter |

**Observations**
- 10 MIX commits = scaffold + nine DSPs; they are not “12 finished modules”: P7b (chaos_lite promotion) and S1d (Linux plan-order facts) are separate product items.
- Workflow/tooling code (W), docs/rulings (D) and guide (S) are 19 of 31 commits (61%); 7 of 8 W and 6 of 10 D commits land before the first DSP merge (06:32:59).
- Commits per hour: 01:00 → 8, 07:00 → 7, other hours 1–3 (§4.1). Largest gap between consecutive main commits: 1h 05m 02s.
- Six commits are not Tick `merge` operations in the retrieved window; v1 does not identify them.


### 5.2 DSP merge timing against declaration landings and Lead approvals

| Task | PR | Merge | Latest declaration-docs commit before merge | Merge − declaration | Lead approval (report time) | Approval → merge |
| --- | --- | --- | --- | --- | --- | --- |
| MIX-1 EQ | [#1490](https://github.com/kalharbi11/wirescape-lab/pull/1490) | 06:32:59 | #1504 @ 05:55:35 | 37m 24s | 06:30:32 | 2m 27s |
| MIX-2 compressor | [#1488](https://github.com/kalharbi11/wirescape-lab/pull/1488) | 07:14:28 | #1504 @ 05:55:35 | 1h 18m 53s | 07:13:37 | 0m 51s |
| MIX-3 limiter | [#1489](https://github.com/kalharbi11/wirescape-lab/pull/1489) | 07:17:58 | #1504 @ 05:55:35 | 1h 22m 23s | 07:13:37 | 4m 21s |
| MIX-4 gate | [#1494](https://github.com/kalharbi11/wirescape-lab/pull/1494) | 07:29:15 | #1504 @ 05:55:35 | 1h 33m 40s | 07:26:44 | 2m 31s |
| MIX-6 stereo tool | [#1492](https://github.com/kalharbi11/wirescape-lab/pull/1492) | 08:37:04 | #1509 @ 07:53:46 | 43m 18s | 08:35:31 | 1m 33s |
| MIX-5 saturator | [#1491](https://github.com/kalharbi11/wirescape-lab/pull/1491) | 08:54:42 | #1509 @ 07:53:46 | 1h 00m 56s | 08:53:49 | 0m 53s |
| MIX-7 envelope follower | [#1493](https://github.com/kalharbi11/wirescape-lab/pull/1493) | 08:55:40 | #1509 @ 07:53:46 | 1h 01m 54s | none recorded in §8.1 | — |
| MIX-9 transient shaper | [#1495](https://github.com/kalharbi11/wirescape-lab/pull/1495) | 10:04:33 | #1510 @ 09:36:16 | 28m 17s | none recorded in §8.1 | — |
| MIX-8 mix filter | [#1496](https://github.com/kalharbi11/wirescape-lab/pull/1496) | 10:42:00 | #1511 @ 10:10:59 | 31m 01s | none recorded in §8.1 | — |
| P7b chaos_lite | [#1503](https://github.com/kalharbi11/wirescape-lab/pull/1503) | 07:41:24 | n/a | — | 07:13:37 | 27m 47s |
| M1-STUB | [#1508](https://github.com/kalharbi11/wirescape-lab/pull/1508) | 07:50:30 | n/a | — | 07:49:39 | 0m 51s |

**Observations**
- Nine DSP merges fall in four clusters following declaration-docs landings (#1504 at 05:55:35; #1509 at 07:53:46; #1510 at 09:36:16; #1511 at 10:10:59). Merge occurs 28m 17s–1h 33m 40s after the latest landing; EQ needed no declaration (within +1% after its fast path) and still merged after #1504.
- Merge-to-merge intervals (sorted): 41m 29s, 3m 30s, 11m 17s, 1h 07m 49s, 17m 38s, 0m 58s, 1h 08m 53s, 37m 27s. Three merges follow the previous one by 0m 58s–11m 17s (compressor→limiter 3m30s, limiter→gate 11m17s, saturator→envelope 0m58s).
- Where a Lead approval is recorded, merge follows in 0m 51s–4m 21s (7 of 7 DSP/M1-STUB approvals); P7b follows after 27m 47s.
- No Lead approval is recorded in the window for envelope follower (merged 08:55:40), transient shaper (10:04:33) or mix filter (10:42:00); the last Lead run in the window is 09:43:17, before the transient and mix-filter merges. Their merge route (Tick merge by class, owner/Architect action, or other) is not documented in v1; per-PR verdict history is needed (§15). MIX-0's route is documented: cloud Architect record 02:21:03 (§9.2).
- Eight Lead approvals in six runs cover EQ, compressor, limiter, P7b, gate, M1-STUB, stereo tool, saturator (exact heads).


## 6. Builders

### 6.1 Tick build dispatches (20)

| EST | Tasks | Dispatches | Tick record |
| --- | --- | --- | --- |
| 01:06:07 | [#1456](https://github.com/kalharbi11/wirescape-lab/issues/1456) TICK-EV, [#1457](https://github.com/kalharbi11/wirescape-lab/issues/1457) GUIDE-FIX | 2 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433103772) |
| 01:08:53 | [#1459](https://github.com/kalharbi11/wirescape-lab/issues/1459) MIX-0 scaffold | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433137893) |
| 01:09:56 | [#1470](https://github.com/kalharbi11/wirescape-lab/issues/1470) PROMO-A97, [#1471](https://github.com/kalharbi11/wirescape-lab/issues/1471) LAB-BLOCKED | 2 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433150329) |
| 01:13:11 | [#1479](https://github.com/kalharbi11/wirescape-lab/issues/1479) TEST-PIN | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433190044) |
| 01:43:29 | [#1478](https://github.com/kalharbi11/wirescape-lab/issues/1478) REVIEW-PREC | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433585681) |
| 02:26:47 | [#1460](https://github.com/kalharbi11/wirescape-lab/issues/1460) MIX-1 EQ, [#1461](https://github.com/kalharbi11/wirescape-lab/issues/1461) MIX-2 compressor, [#1462](https://github.com/kalharbi11/wirescape-lab/issues/1462) MIX-3 limiter, [#1463](https://github.com/kalharbi11/wirescape-lab/issues/1463) MIX-4 gate, [#1464](https://github.com/kalharbi11/wirescape-lab/issues/1464) MIX-5 saturator, [#1465](https://github.com/kalharbi11/wirescape-lab/issues/1465) MIX-6 stereo tool, [#1466](https://github.com/kalharbi11/wirescape-lab/issues/1466) MIX-7 envelope follower, [#1467](https://github.com/kalharbi11/wirescape-lab/issues/1467) MIX-8 mix filter | 8 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434138553) |
| 02:34:20 | [#1468](https://github.com/kalharbi11/wirescape-lab/issues/1468) MIX-9 transient shaper | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434231470) |
| 03:55:29 | [#1498](https://github.com/kalharbi11/wirescape-lab/issues/1498) MAIN-PIN | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435259470) |
| 04:57:34 | [#1472](https://github.com/kalharbi11/wirescape-lab/issues/1472) P7b chaos_lite | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436080835) |
| 07:14:34 | [#1506](https://github.com/kalharbi11/wirescape-lab/issues/1506) M1-STUB | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437793085) |
| 10:10:01 | [#1469](https://github.com/kalharbi11/wirescape-lab/issues/1469) MIX-DEMO | 1 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7440182947) |

**Observations**
- Eight tasks (MIX-1…MIX-8) dispatched in one Tick pass at 02:26:47 = the configured eight build slots; MIX-9 followed at 02:34:20 (7m 33s later).
- Build dispatches before 02:26:47: 7 (adjacent/support tasks and MIX-0); after 02:34:20: 4 (MAIN-PIN, P7b, M1-STUB, MIX-DEMO). Slot utilization across the cycle cannot be derived from these records (Actions run timings not in v1).
- MIX-DEMO #1469 was dispatched 10:10:01 ahead of its dependency (A271) while retaining merge ordering; its record and PR #1512 are outside the window.


### 6.2 Build runs: nine DSPs + MIX-0

| Task / PR | Model | Launch | PR record | Launch → record | Model min | Input | Cache write | Output | Cache read | API eq. | Run |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| MIX-0 scaffold [#1459](https://github.com/kalharbi11/wirescape-lab/issues/1459) / [#1483](https://github.com/kalharbi11/wirescape-lab/pull/1483) | Sonnet | 01:08:53 | 01:16:00 | 7m 07s | 5.26 | 54 | 96,108 | 24,691 | 2,167,448 | $0.8482 | [47487401411](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487401411) |
| MIX-1 EQ [#1460](https://github.com/kalharbi11/wirescape-lab/issues/1460) / [#1490](https://github.com/kalharbi11/wirescape-lab/pull/1490) | Sonnet | 02:26:47 | 02:34:48 | 8m 01s | 6.35 | 56 | 70,802 | 35,787 | 1,691,052 | $0.8103 | [47494059754](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494059754) |
| MIX-2 compressor [#1461](https://github.com/kalharbi11/wirescape-lab/issues/1461) / [#1488](https://github.com/kalharbi11/wirescape-lab/pull/1488) | Sonnet | 02:26:47 | 02:33:03 | 6m 16s | 4.87 | 44 | 59,361 | 26,554 | 1,206,500 | $0.6237 | [47494063709](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494063709) |
| MIX-3 limiter [#1462](https://github.com/kalharbi11/wirescape-lab/issues/1462) / [#1489](https://github.com/kalharbi11/wirescape-lab/pull/1489) | Sonnet | 02:26:47 | 02:33:33 | 6m 46s | 5.43 | 50 | 80,325 | 31,671 | 1,725,368 | $0.8106 | [47494067806](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494067806) |
| MIX-4 gate [#1463](https://github.com/kalharbi11/wirescape-lab/issues/1463) / [#1494](https://github.com/kalharbi11/wirescape-lab/pull/1494) | Sonnet | 02:26:47 | 02:48:03 | 21m 16s | 9.74 | 40 | 68,256 | 31,536 | 1,183,126 | $0.7068 | [47494071740](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494071740) |
| MIX-5 saturator [#1464](https://github.com/kalharbi11/wirescape-lab/issues/1464) / [#1491](https://github.com/kalharbi11/wirescape-lab/pull/1491) | Sonnet | 02:26:47 | 02:41:09 | 14m 22s | 6.97 | 38 | 80,657 | 45,577 | 1,162,174 | $0.8947 | [47494075616](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494075616) |
| MIX-6 stereo tool [#1465](https://github.com/kalharbi11/wirescape-lab/issues/1465) / [#1492](https://github.com/kalharbi11/wirescape-lab/pull/1492) | Haiku | 02:26:47 | 02:41:23 | 14m 36s | 8.68 | 56 | 109,780 | 73,268 | 2,365,483 | $0.2180 | [47494079451](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494079451) |
| MIX-7 envelope follower [#1466](https://github.com/kalharbi11/wirescape-lab/issues/1466) / [#1493](https://github.com/kalharbi11/wirescape-lab/pull/1493) | Haiku | 02:26:47 | 02:41:41 | 14m 54s | 9.31 | 72 | 127,016 | 90,714 | 3,544,712 | $0.3396 | [47494083551](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494083551) |
| MIX-8 mix filter [#1467](https://github.com/kalharbi11/wirescape-lab/issues/1467) / [#1496](https://github.com/kalharbi11/wirescape-lab/pull/1496) | Haiku | 02:26:47 | 02:54:12 | 27m 25s | 12.51 | 3,080 | 167,052 | 111,802 | 4,343,259 | $0.4232 | [47494087700](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494087700) |
| MIX-9 transient shaper [#1468](https://github.com/kalharbi11/wirescape-lab/issues/1468) / [#1495](https://github.com/kalharbi11/wirescape-lab/pull/1495) | Sonnet | 02:34:20 | 02:51:10 | 16m 50s | 4.34 | 44 | 44,718 | 19,752 | 980,615 | $0.4745 | [47494714460](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494714460) |
| **Nine DSP builders** | 6 S · 3 H |  |  |  | 68.19 | 3,480 | 807,967 | 466,661 | 18,202,289 | $5.3015 |  |
| **MIX-0 + nine DSP** |  |  |  |  | 73.45 | 3,534 | 904,075 | 491,352 | 20,369,737 | $6.1497 |  |

**Observations**
- All nine DSP PR records are posted between 02:33:03 and 02:54:12 (27m 25s after the fan-out dispatch). Launch→record ranges 6m 16s–27m 25s; model minutes 4.34–12.51. Launch→record exceeds model time by 1m 20s–14m 55s per job (startup/publishing/queueing, not separable).
- Output per DSP builder spans 19,752 (transient shaper) to 111,802 (mix filter). The three Haiku builders are the three largest of the nine by output and by cache write.
- Fresh input is 38–72 tokens for eight of nine builders; MIX-8 (Haiku) shows 3,080 (43× the next-highest, 72); Haiku builders overall carry 3,304 of 3,730 builder fresh-input tokens (88.6%).
- Model minutes summed for the nine: 68.19; elapsed from fan-out dispatch to last PR record: 27m 25s.


### 6.3 After the PR is open: fixers, branch updates, latency

| Task / PR | Merge | Record → merge | Fixer jobs / pushes | Fixer API eq. | Builder + fixer API eq. | Tick branch updates | Main commits during PR life | Updates per hour |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| MIX-0 scaffold [#1483](https://github.com/kalharbi11/wirescape-lab/pull/1483) | 02:19:38 | 1h 03m 38s | 0 / 0 | $0.0000 | $0.8482 | 0 | 4 | 0 |
| MIX-1 EQ [#1490](https://github.com/kalharbi11/wirescape-lab/pull/1490) | 06:32:59 | 3h 58m 11s | 2 / 1 | $1.1558 | $1.9661 | 2 | 6 | 0.50 |
| MIX-2 compressor [#1488](https://github.com/kalharbi11/wirescape-lab/pull/1488) | 07:14:28 | 4h 41m 25s | 1 / 0 | $0.1187 | $0.7424 | 5 | 7 | 1.07 |
| MIX-3 limiter [#1489](https://github.com/kalharbi11/wirescape-lab/pull/1489) | 07:17:58 | 4h 44m 25s | 2 / 0 | $0.3627 | $1.1734 | 5 | 8 | 1.05 |
| MIX-4 gate [#1494](https://github.com/kalharbi11/wirescape-lab/pull/1494) | 07:29:15 | 4h 41m 12s | 2 / 0 | $0.2575 | $0.9643 | 5 | 9 | 1.07 |
| MIX-5 saturator [#1491](https://github.com/kalharbi11/wirescape-lab/pull/1491) | 08:54:42 | 6h 13m 33s | 1 / 0 | $0.4217 | $1.3164 | 9 | 15 | 1.45 |
| MIX-6 stereo tool [#1492](https://github.com/kalharbi11/wirescape-lab/pull/1492) | 08:37:04 | 5h 55m 41s | 2 / 0 | $0.1063 | $0.3243 | 7 | 14 | 1.18 |
| MIX-7 envelope follower [#1493](https://github.com/kalharbi11/wirescape-lab/pull/1493) | 08:55:40 | 6h 13m 59s | 2 / 0 | $0.0978 | $0.4374 | 8 | 16 | 1.28 |
| MIX-8 mix filter [#1496](https://github.com/kalharbi11/wirescape-lab/pull/1496) | 10:42:00 | 7h 47m 48s | 2 / 2 | $0.3443 | $0.7675 | 11 | 20 | 1.41 |
| MIX-9 transient shaper [#1495](https://github.com/kalharbi11/wirescape-lab/pull/1495) | 10:04:33 | 7h 13m 23s | 2 / 1 | $0.6126 | $1.0871 | 10 | 18 | 1.38 |
| **Nine DSPs** |  | mean 343.3 min | 16 / 4 | $3.4774 | $8.7789 | 62 |  |  |

**Observations**
- Record→merge for the nine DSPs: mean 343.3 min, median 355.7, range 238.2–467.8 (3h 58m–7h 48m); latency rises with merge order: EQ 3h58m, batch 1 ≈4h41m–4h44m, batch 2 ≈5h56m–6h14m, transient 7h13m, mix filter 7h48m.
- Tick branch updates per DSP: 2, 5, 5, 5, 9, 7, 8, 11, 10 (total 62). Pearson r between updates and record→merge minutes = 0.98 (n=9; both rise with merge order, so the correlation does not separate the two).
- Updates per hour of PR life: 0.50–1.45. Main commits during each PR's life: 6, 7, 8, 9, 15, 14, 16, 20, 18; updates ÷ main commits = 0.33, 0.71, 0.62, 0.56, 0.60, 0.50, 0.50, 0.55, 0.56.
- Six DSPs (compressor, limiter, gate, saturator, stereo tool, envelope follower) merged with no fixer push; they received 10 fixer jobs ($1.3648; outcomes: no_commit 8, unrelated 1, error 1). EQ, mix filter, transient shaper each had ≥1 push.
- Fixer share of direct (builder + fixer) cost across the nine DSPs: 39.6%.
- MIX-0 scaffold: 0 fixers, 0 updates, merged 1h 03m 38s after its record (merged 02:19:38; later identified as the transition point of the shared CI failure, §13.1).


### 6.4 Haiku vs Sonnet DSP builders (non-random allocation)

| Metric (per task, mean unless stated) | Haiku (MIX-6, 7, 8) | Sonnet (MIX-1, 2, 3, 4, 5, 9) |
| --- | --- | --- |
| Builder output tokens | 91,928 | 31,813 |
| Builder cache write | 134,616 | 67,353 |
| Builder model min | 10.17 | 6.28 |
| Builder API eq. | $0.3269 | $0.7201 |
| Launch → PR record (min) | 19.0 | 12.3 |
| Fixer jobs per PR | 2.00 | 1.67 |
| Fixer pushes per PR | 0.67 | 0.33 |
| Fixer API eq. per PR | $0.1828 | $0.4882 |
| Record → merge (min), mean | 399.2 | 315.4 |
| Record → merge (min), median | 374.0 | 282.9 |
| Tick branch updates per PR | 8.7 | 6.0 |

**Observations**
- Output ratio Haiku : Sonnet = 2.89×; cache-write ratio = 2.00×; builder cost ratio = 0.45× (Haiku lower).
- Haiku tasks (stereo tool, envelope follower, mix filter) merged 5th, 7th and 9th of nine; their latency is confounded with position in the declaration queue (§5.2, §13.2).
- n = 3 vs 6, tasks differ in test obligations, complexity and prompt size; this is not a controlled comparison.


### 6.5 Other builder tasks (non-DSP)

| Task / PR | Task | Scope (v1 coding) | Model | Model min | Cache write | Output | API eq. | Ledger |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [#1456](https://github.com/kalharbi11/wirescape-lab/issues/1456) / [#1476](https://github.com/kalharbi11/wirescape-lab/pull/1476) | TICK-EV | Adjacent automation repair; not shown to be required by MIX | Sonnet | 0.73 | 29,682 | 4,280 | $0.2132 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433131595) |
| [#1457](https://github.com/kalharbi11/wirescape-lab/issues/1457) / [#1477](https://github.com/kalharbi11/wirescape-lab/pull/1477) | GUIDE-FIX | Direct mixing development guidance / support docs | Haiku | 0.62 | 30,124 | 7,252 | $0.0136 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433133858) |
| [#1471](https://github.com/kalharbi11/wirescape-lab/issues/1471) / [#1481](https://github.com/kalharbi11/wirescape-lab/pull/1481) | LAB-BLOCKED | P7b filing problem; shared CI encountered later | Haiku | 0.63 | 24,396 | 5,335 | $0.0103 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433179881) |
| [#1470](https://github.com/kalharbi11/wirescape-lab/issues/1470) / [#1482](https://github.com/kalharbi11/wirescape-lab/pull/1482) | PROMO-A97 | Adjacent promotion automation | Haiku | 1.20 | 39,038 | 7,243 | $0.0147 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433185700) |
| [#1479](https://github.com/kalharbi11/wirescape-lab/issues/1479) / [#1484](https://github.com/kalharbi11/wirescape-lab/pull/1484) | TEST-PIN | P7 review corrective test; subsequently interacted with MIX-0 | Haiku | 0.57 | 19,300 | 5,708 | $0.0090 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433226308) |
| [#1478](https://github.com/kalharbi11/wirescape-lab/issues/1478) / [#1485](https://github.com/kalharbi11/wirescape-lab/pull/1485) | REVIEW-PREC | General review integrity fix; adjacent concurrent work | Sonnet | 1.45 | 48,575 | 11,052 | $0.3881 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433626591) |
| [#1498](https://github.com/kalharbi11/wirescape-lab/issues/1498) / [#1500](https://github.com/kalharbi11/wirescape-lab/pull/1500) | MAIN-PIN | Direct production-unblocking fix | Haiku | 0.82 | 12,688 | 2,087 | $0.0048 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435319469) |
| [#1472](https://github.com/kalharbi11/wirescape-lab/issues/1472) / [#1503](https://github.com/kalharbi11/wirescape-lab/pull/1503) | P7b chaos_lite | Other product delivery, not MIX | Sonnet | 2.67 | 53,122 | 5,961 | $0.3642 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436366062) |
| [#1506](https://github.com/kalharbi11/wirescape-lab/issues/1506) / [#1508](https://github.com/kalharbi11/wirescape-lab/pull/1508) | M1-STUB | Direct production-unblocking benchmark fix | Haiku | 0.39 | 22,303 | 4,956 | $0.0091 | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437825438) |

**Observations**
- Production-unblocking builders MAIN-PIN and M1-STUB: 2 runs, 7,043 output, 34,991 cache-write, $0.013883; model time 72.9 s total. These figures do not include the reports, rulings, CI and branch activity surrounding them (§13.1, §13.2).
- Nine non-DSP, non-scaffold builders: $1.0270 total; six on Haiku, three on Sonnet (TICK-EV, REVIEW-PREC, P7b) — plus MIX-0 on Sonnet.
- Several early builders (TEST-PIN, GUIDE-FIX, LAB-BLOCKED, PROMO-A97) completed in 0.57–1.20 model minutes each.


### 6.6 Direct (builder + fixer) cost by task group

| Group (v1 scope coding) | Builders | Fixers | Builder API eq. | Fixer API eq. | Total API eq. | Output |
| --- | --- | --- | --- | --- | --- | --- |
| MIX scaffold + nine DSPs | 10 | 16 | $6.1497 | $3.4774 | $9.6271 | 589,711 |
| MIX unblocking / support (MAIN-PIN, M1-STUB, GUIDE-FIX) | 3 | 0 | $0.0275 | $0.0000 | $0.0275 | 14,295 |
| Adjacent workflow/tooling (TICK-EV, PROMO-A97, LAB-BLOCKED, REVIEW-PREC, TEST-PIN) | 5 | 6 | $0.6353 | $0.8915 | $1.5268 | 57,554 |
| Other product (P7b) | 1 | 1 | $0.3642 | $0.1312 | $0.4954 | 8,128 |
| **All builders + fixers** | 19 | 23 | $7.1767 | $4.5001 | $11.6768 | 669,688 |

**Observations**
- MIX scaffold + DSPs: 82.4% of builder + fixer cost; adjacent workflow/tooling: 13.1%; other product: 4.2%; unblocking/support: 0.2%.
- Adjacent workflow/tooling: 6 of 23 fixer jobs ($0.8915) on 2 of its 5 tasks (LAB-BLOCKED 3, REVIEW-PREC 3); P7b: 1 fixer; nine DSPs: 16 fixers.


## 7. Fixers

### 7.1 Reason × outcome and model × outcome

| Reason | Jobs | fix_pushed | no_commit | unrelated | infra | error | out_of_path | API eq. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| red | 18 | 3 | 11 | 2 | 1 | 1 | 0 | $3.7120 |
| review | 5 | 4 | 0 | 0 | 0 | 0 | 1 | $0.7881 |
| **all** | 23 | 7 | 11 | 2 | 1 | 1 | 1 | $4.5001 |

| Model | Jobs | fix_pushed | no_commit | unrelated | infra | error | out_of_path | Output | API eq. | Model fixer API eq. ÷ pushes | Model min |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Haiku 5.5 | 5 | 2 | 2 | 0 | 0 | 0 | 1 | 52,050 | $0.0885 | $0.0442 | 9.68 |
| Sonnet 5.5 | 11 | 2 | 6 | 1 | 1 | 1 | 0 | 38,332 | $1.5072 | $0.7536 | 10.04 |
| Opus 5.5 | 7 | 3 | 3 | 1 | 0 | 0 | 0 | 34,080 | $2.9045 | $0.9682 | 13.09 |

| Outcome | Jobs | Output | Cache write | API eq. | Share of fixer cost | Model min |
| --- | --- | --- | --- | --- | --- | --- |
| fix_pushed | 7 | 64,174 | 230,582 | $2.4111 | 53.6% | 13.85 |
| no_commit | 11 | 43,242 | 230,667 | $1.4111 | 31.4% | 14.03 |
| unrelated | 2 | 6,929 | 40,331 | $0.5110 | 11.4% | 3.67 |
| infra | 1 | 1,255 | 12,718 | $0.0728 | 1.6% | 0.19 |
| error | 1 | 1,641 | 14,034 | $0.0819 | 1.8% | 0.24 |
| out_of_path | 1 | 7,221 | 24,830 | $0.0121 | 0.3% | 0.84 |

**Observations**
- All 11 `no_commit` fixers have reason `red`; 4 of 5 `review`-reason fixers pushed (the fifth was `out_of_path`). 3 of 18 `red` fixers pushed.
- `fix_pushed` jobs (7) are 53.6% of fixer cost and 51.6% of fixer output; push jobs average 9,168 output tokens vs 3,768 for non-push jobs.
- `no_commit` jobs: 11, $1.4111, 14.03 model minutes (42.8% of fixer model time).
- Model fixer cost ÷ pushes (all of the model's fixer jobs in the numerator): Haiku $0.0442, Sonnet $0.7536, Opus $0.9682 (n = 2, 2, 3 pushes; tiers handled different tasks and rounds, §7.3).


### 7.2 Time concentration

| Interval (EST) | Fixer jobs | Outcomes | Output | API eq. |
| --- | --- | --- | --- | --- |
| 01:05:00–03:50:28 | 2 | out_of_path 1, fix_pushed 1 | 9,998 | $0.0182 |
| 03:50:29–05:54:26 | 20 | no_commit 11, fix_pushed 5, unrelated 2, infra 1, error 1 | 100,358 | $4.1665 |
| 05:54:27–10:42:59 | 1 | fix_pushed 1 | 14,106 | $0.3154 |

**Observations**
- 20 of 23 fixer records (87%), 92.6% of fixer cost, fall in a 2h 03m 57s interval (03:50:29–05:54:26). All 11 `no_commit` records fall inside it (03:50:34–05:54:26).
- The first DSP-task fixer record is 1h 30m 51s after the MIX-0 merge and 56m 17s after the last DSP PR record; no fixer record exists between 03:18:53 and 03:50:29.
- The last fixer record is 07:14:42 (mix filter, review-driven push). No fixer record follows in the remaining 3h 28m of the window, during which seven of the nine DSP PRs merged.
- The interval coincides with the shared main CI failure (A264 03:52:38 → fix merge 04:13:07), the M1 stub baseline report (Lead 04:01:54, A265 04:08:00) and the docs-conflict period (§13.1–13.3). Per-record root causes are not established for all 20.


### 7.3 Per-task fixer sequences

| Task | Builder model | Fixer sequence (time, model H/S/O : outcome) | Jobs | Pushes | Fixer API eq. | PR merge |
| --- | --- | --- | --- | --- | --- | --- |
| MIX-1 EQ [#1460](https://github.com/kalharbi11/wirescape-lab/issues/1460) | S | 04:00 S:unrelated → 05:19 O:fix_pushed | 2 | 1 | $1.1558 | 06:32:59 |
| MIX-2 compressor [#1461](https://github.com/kalharbi11/wirescape-lab/issues/1461) | S | 03:56 S:no_commit | 1 | 0 | $0.1187 | 07:14:28 |
| MIX-3 limiter [#1462](https://github.com/kalharbi11/wirescape-lab/issues/1462) | S | 04:03 S:no_commit → 05:17 O:no_commit | 2 | 0 | $0.3627 | 07:17:58 |
| MIX-4 gate [#1463](https://github.com/kalharbi11/wirescape-lab/issues/1463) | S | 04:04 S:no_commit → 05:53 O:no_commit | 2 | 0 | $0.2575 | 07:29:15 |
| MIX-5 saturator [#1464](https://github.com/kalharbi11/wirescape-lab/issues/1464) | S | 04:34 O:unrelated | 1 | 0 | $0.4217 | 08:54:42 |
| MIX-6 stereo tool [#1465](https://github.com/kalharbi11/wirescape-lab/issues/1465) | H | 04:09 H:no_commit → 04:56 S:error | 2 | 0 | $0.1063 | 08:37:04 |
| MIX-7 envelope follower [#1466](https://github.com/kalharbi11/wirescape-lab/issues/1466) | H | 04:06 H:no_commit → 05:54 S:no_commit | 2 | 0 | $0.0978 | 08:55:40 |
| MIX-8 mix filter [#1467](https://github.com/kalharbi11/wirescape-lab/issues/1467) | H | 04:12 H:fix_pushed → 07:14 S:fix_pushed | 2 | 2 | $0.3443 | 10:42:00 |
| MIX-9 transient shaper [#1468](https://github.com/kalharbi11/wirescape-lab/issues/1468) | S | 03:50 S:infra → 04:54 O:fix_pushed | 2 | 1 | $0.6126 | 10:04:33 |
| LAB-BLOCKED [#1471](https://github.com/kalharbi11/wirescape-lab/issues/1471) | H | 01:25 H:out_of_path → 03:18 H:fix_pushed → 03:50 S:no_commit | 3 | 1 | $0.1286 | 04:57:23 |
| P7b chaos_lite [#1472](https://github.com/kalharbi11/wirescape-lab/issues/1472) | S | 05:45 S:no_commit | 1 | 0 | $0.1312 | 07:41:24 |
| REVIEW-PREC [#1478](https://github.com/kalharbi11/wirescape-lab/issues/1478) | S | 04:13 S:fix_pushed → 04:52 O:no_commit → 04:59 O:fix_pushed | 3 | 2 | $0.7629 | 05:53:55 |

**Observations**
- The first fixer on each task uses the builder's model tier in 11 of 12 tasks (exception: saturator #1464, Sonnet builder → Opus fixer, `unrelated`). Within a task the fixer tier never decreases across rounds (verified): Haiku→Haiku→Sonnet (LAB-BLOCKED), Sonnet→Opus (EQ, limiter, gate, transient, REVIEW-PREC), Haiku→Sonnet (stereo, envelope, mix filter).
- Four DSPs (4: limiter, gate, stereo tool, envelope follower) have two fixer records and no push. Limiter, gate and envelope follower are `no_commit` twice (04:03/05:17, 04:04/05:53, 04:06/05:54); in all three the second round ran one tier higher (Sonnet→Opus, Sonnet→Opus, Haiku→Sonnet) on a later head. Stereo tool: `no_commit` (04:09) then `error` (04:56, PR not recorded).
- Mix filter is the only task with two consecutive pushes (04:12:13 Haiku, 07:14:42 Sonnet); the second followed a Lead `request_changes` at 07:08:40.
- Compressor (`no_commit`), saturator (`unrelated`) and P7b (`no_commit`) received one fixer record each, none pushed.


### 7.4 All fixer records

| EST | Task / PR | Model | Reason / outcome | Output | API eq. | Observed report/record detail (v1) | Ledger |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 01:25:29 | LAB-BLOCKED #1471 / #1481 | Haiku | review / out_of_path | 7,221 | $0.0121 | Wrong/out-of-path LAB-BLOCKED fixture paths; Lead corrects earlier grant at 01:28; A262/A263 revises NOTE.md approach. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433339891) |
| 03:18:53 | LAB-BLOCKED #1471 / #1481 | Haiku | review / fix_pushed | 2,777 | $0.0061 | LAB-BLOCKED revised fixture/pack work pushed. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434788271) |
| 03:50:29 | MIX-9 transient shaper #1468 / #1495 | Sonnet | red / infra | 1,255 | $0.0728 | Transient shaper infrastructure outcome; Lead 03:52 mentions Windows golden PortAudio configure error (not proven same failure). | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435188551) |
| 03:50:34 | LAB-BLOCKED #1471 / #1481 | Sonnet | red / no_commit | 2,356 | $0.1104 | LAB-BLOCKED no change, locally merged main then reset. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435189620) |
| 03:56:31 | MIX-2 compressor #1461 / #1488 | Sonnet | red / no_commit | 1,720 | $0.1187 | Compressor no files changed; shared foundation/M1 issue in later report. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435271722) |
| 04:00:33 | MIX-1 EQ #1460 / #1490 | Sonnet | red / unrelated | 1,703 | $0.0893 | EQ unrelated outcome; shared main failure present. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435319768) |
| 04:03:07 | MIX-3 limiter #1462 / #1489 | Sonnet | red / no_commit | 2,947 | $0.1418 | Limiter no files changed, traced failures. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435352690) |
| 04:04:52 | MIX-4 gate #1463 / #1494 | Sonnet | red / no_commit | 1,615 | $0.0925 | Gate no files changed; M1 declaration issue in Lead report. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435377131) |
| 04:06:28 | MIX-7 envelope follower #1466 / #1493 | Haiku | red / no_commit | 10,599 | $0.0170 | Envelope follower diagnosis only; folder-order foundation failure. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435399102) |
| 04:09:43 | MIX-6 stereo tool #1465 / #1492 | Haiku | red / no_commit | 13,222 | $0.0244 | Stereo tool no files changed; tests that could run pass; restricted gh reported by workflow reviewer. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435439579) |
| 04:12:13 | MIX-8 mix filter #1467 / #1496 | Haiku | red / fix_pushed | 18,231 | $0.0289 | Mix filter pushed changes; full verification not established from ledger alone. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435470387) |
| 04:13:31 | REVIEW-PREC #1478 / #1485 | Sonnet | review / fix_pushed | 6,951 | $0.2723 | REVIEW-PREC code pushed; later fixture issue remains. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435486136) |
| 04:34:18 | MIX-5 saturator #1464 / #1491 | Opus | red / unrelated | 5,226 | $0.4217 | Saturator unrelated outcome; shared rule/CI failure. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435745187) |
| 04:52:43 | REVIEW-PREC #1478 / #1485 | Opus | red / no_commit | 2,949 | $0.3085 | REVIEW-PREC same cause as previous handoff; required out-of-path fixture correction (A266). | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436013106) |
| 04:54:02 | MIX-9 transient shaper #1468 / #1495 | Opus | red / fix_pushed | 5,937 | $0.5397 | Transient shaper MSVC changes pushed; later Lead 05:50 confirms Lab CI/Golden green. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436031626) |
| 04:56:23 | MIX-6 stereo tool #1465 / not recorded | Sonnet | red / error | 1,641 | $0.0819 | Stereo tool task 1465 error, PR omitted in ledger; no evidence of push. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436064652) |
| 04:59:56 | REVIEW-PREC #1478 / #1485 | Opus | review / fix_pushed | 1,682 | $0.1821 | REVIEW-PREC fixture correction pushed after A266 scope grant. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436116046) |
| 05:17:22 | MIX-3 limiter #1462 / #1489 | Opus | red / no_commit | 2,241 | $0.2209 | Limiter no commit; foundation now green, M1 remaining; same task as 04:03. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436338244) |
| 05:19:50 | MIX-1 EQ #1460 / #1490 | Opus | red / fix_pushed | 14,490 | $1.0665 | EQ settled fast path pushed; Lead 05:50 examined, 06:30 approved with M1 within +1%. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436368729) |
| 05:45:50 | P7b chaos_lite #1472 / #1503 | Sonnet | red / no_commit | 2,167 | $0.1312 | P7b no commit; stock-card declaration in unmerged Architect docs. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436684720) |
| 05:53:00 | MIX-4 gate #1463 / #1494 | Opus | red / no_commit | 1,555 | $0.1650 | Gate no commit; declaration list still empty at head 20cfc30e. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436771435) |
| 05:54:26 | MIX-7 envelope follower #1466 / #1493 | Sonnet | red / no_commit | 1,871 | $0.0808 | Envelope follower diagnosis only; prior pin fixed, remaining issue not resolved by job. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436789038) |
| 07:14:42 | MIX-8 mix filter #1467 / #1496 | Sonnet | review / fix_pushed | 14,106 | $0.3154 | Mix filter pushed review-driven correction after Lead request_changes at 07:08; merged later. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437795000) |
Run links for every row are in Appendix A (match on time).

## 8. Lead

28 hosted Lead jobs (27 `item`, 1 explicit `dispatch`), all `ok`; 20 Opus, 8 Sonnet. No docs edits or product code patches in any Lead run. Primary activity is analyst coding (v1) by main recorded action:
**Approval** — exact-head approval is the main work · **Routing/diagnosis** — escalation or common-cause investigation sent to an authority · **Waiting** — checked held work/CI/declaration pending · **Technical supervision/recovery** — path grant, technical review, numbered change request, attempt reset · **Repository coordination** — branch sync, label/hold changes.

### 8.1 Every Lead run

| Report EST | Model | Primary activity (coded) | Cache write | Output | Model min | API eq. | Documented activity (v1) | Report |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 01:19:16 | Sonnet | Technical supervision / recovery | 18,942 | 2,819 | 0.39 | $0.1228 | #1481/#1471: path grant for three fixtures; request changes; remove hold. Earlier path grant later found wrong. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7433263221) |
| 01:24:50 | Sonnet | Waiting | 20,577 | 1,882 | 0.29 | $0.1110 | #1483 scaffold partial handoff; native build/ctest pending in Lab CI; kept hold, comment. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7433331534) |
| 01:28:55 | Sonnet | Technical supervision / recovery | 22,938 | 2,217 | 0.30 | $0.1238 | Corrected own earlier nonexistent README paths on #1471, reset attempts; #1483 unchanged. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7433381404) |
| 02:47:53 | Sonnet | Waiting | 27,104 | 2,241 | 0.34 | $0.1511 | #1488–1490 partial because network prevented must_pass locally; three hold comments; CI not ready. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7434403460) |
| 03:04:05 | Sonnet | Routing / diagnosis | 24,428 | 3,369 | 0.49 | $0.1602 | #1491 saturator specification conflict sent to Architect with measurements; five other partial handoffs wait; six comments/one label op. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7434599066) |
| 03:18:40 | Sonnet | Waiting | 29,902 | 1,411 | 0.22 | $0.1485 | Explicit dispatch: eight MIX PRs held under W2p, CI pending/queued, no actions. Changed heads did not change hold reason. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7434784900) |
| 03:52:12 | Sonnet | Routing / diagnosis | 36,109 | 3,172 | 0.48 | $0.2050 | #1497 docs red routed to Architect; #1495 Windows golden PortAudio configure failure noted; seven other holds unchanged. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435209833) |
| 04:01:54 | Opus | Routing / diagnosis | 44,138 | 8,888 | 1.79 | $0.6613 | Common foundation main-red and M1 stub baseline; compressor +~398%; #1488 and #1487 escalated, nine-task dependency identified. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435337071) |
| 04:08:10 | Opus | Routing / diagnosis | 32,077 | 3,666 | 0.76 | $0.3778 | #1499 docs PR (design record) routed to Architect; common main failure and earlier M1 handoff already stand. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435420054) |
| 04:14:21 | Opus | Repository coordination | 46,995 | 6,953 | 1.36 | $0.6031 | #1501 hold removed; docs cannot be Lead-approved; reported common cause and gate condition, no product code change. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435496349) |
| 04:48:17 | Opus | Repository coordination | 37,468 | 6,342 | 1.20 | $0.5014 | MAIN-PIN landed; requested main updates #1501/#1496; detailed holds for nine modules; 11 comments and one label op. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435947080) |
| 04:59:07 | Opus | Waiting | 44,036 | 5,630 | 1.19 | $0.5450 | Only one new comment on #1495 MSVC head waiting on CI; prior decisions unchanged; noted 8th Lead run in 2h. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436102769) |
| 05:35:37 | Opus | Routing / diagnosis | 57,223 | 8,882 | 1.55 | $0.7605 | Common blocker #1501 conflicts with #1502 in RULINGS.md; sent to Architect; Lab CI green on limiter/EQ, M1 only red. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436561156) |
| 05:50:06 | Opus | Technical supervision / recovery | 72,076 | 9,816 | 1.90 | $0.9746 | Read EQ bit-exact fast path, no High/Medium; transient shaper MSVC correction green; P7b card missing in unmerged docs. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436736283) |
| 06:30:32 | Opus | Approval | 54,775 | 6,383 | 1.10 | $0.7019 | Approved EQ exact head 0a0d696; requested limiter/gate main updates; compressor waiting; design review requirement remains. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7437232565) |
| 07:08:40 | Opus | Technical supervision / recovery | 70,094 | 12,957 | 2.03 | $1.0128 | Mix filter review change request not acted on after main-only update; sent three-item request_changes. No approvals; other CI pending. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7437714625) |
| 07:13:37 | Opus | Approval | 42,821 | 5,861 | 1.04 | $0.5900 | Approved compressor, limiter, P7b exact heads; retained design requirements where applicable. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7437780303) |
| 07:26:44 | Opus | Approval | 27,500 | 4,203 | 0.70 | $0.3785 | Approved gate exact head with green M1; other holds unchanged. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7437952672) |
| 07:44:08 | Opus | Routing / diagnosis | 46,387 | 8,575 | 1.45 | $0.6903 | Batch 1 merged; sent saturator +1857.80%, stereo +255.23%, envelope ~349% to Architect; transient missing number. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438176731) |
| 07:49:39 | Sonnet | Approval | 18,963 | 1,567 | 0.27 | $0.1074 | Read and approved #1508 M1-STUB green at 78dc130; no High/Medium/Low reported. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438247417) |
| 07:59:18 | Opus | Repository coordination | 43,149 | 3,757 | 0.61 | $0.4785 | Four Merge main comments after A269 declarations; no additional fixer needed per report. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438371933) |
| 08:11:19 | Opus | Waiting | 30,638 | 3,620 | 0.63 | $0.3926 | Four items wait on branch update or CI; no actions; previous comments stand. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438535822) |
| 08:28:48 | Opus | Technical supervision / recovery | 48,523 | 6,000 | 1.01 | $0.6282 | Envelope follower branch update blocked by exhausted fix rounds; reset #1466, new Merge main; test merge clean. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438773182) |
| 08:35:31 | Opus | Approval | 49,386 | 5,314 | 0.90 | $0.6261 | Approved stereo tool on green exact head; saturator and transient wait. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438865109) |
| 08:43:33 | Opus | Routing / diagnosis | 40,136 | 3,902 | 0.63 | $0.4670 | Transient shaper measured +269.83% arm64, recommended 400% stub ceiling to Architect; saturator unchanged. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438980396) |
| 08:53:49 | Opus | Approval | 30,224 | 3,928 | 0.64 | $0.3939 | Approved saturator at green exact head 6cf235d; design review still due. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7439122177) |
| 09:37:14 | Opus | Waiting | 27,264 | 3,080 | 0.51 | $0.3216 | Transient head only merges main; Lab CI/Golden green; A270 docs not landed, M1 wait; one comment. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7439719934) |
| 09:43:17 | Opus | Repository coordination | 26,405 | 3,861 | 0.65 | $0.3387 | Transient head includes A270, removed W2p hold, Tick still waits exact green and design review. | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7439806296) |
Run links for every row are in Appendix A (match on time).

**Observations**
- Model switch: Sonnet for the first seven runs (to 03:52:12), Opus from 04:01:54 (first common-cause investigation) for 20 of the remaining 21 runs; the single later Sonnet run (07:49:39) is an M1-STUB approval. v1: `lead_pack_model` takes the maximum requirement across all current items, not only the new key; per-run escalation reasons are not in the records.
- Cache-write (pack size proxy) per run: Sonnet 18,942–36,109; Opus 26,405–72,076, peaking at 72,076 (05:50:06) and falling to 26,405 by 09:43:17.
- Model minutes per run: 0.22–2.03; total 24.43. Output per run 1,411–12,957.
- Lead runs by hour 01–10: 3, 1, 3, 5, 2, 1, 6, 5, 2, 0. No Lead record in hour 10; last Lead run in window 09:43:17.
- 14 Lead runs ($5.4462; 43.3% of Lead cost; 14.1% of hosted cost) are recorded before the first approval run (06:30:32). Of these, 2 are on LAB-BLOCKED (adjacent); 7 fall between the common-cause report (04:01:54) and the EQ evidence report (05:50:06) while declarations were not yet on main.


### 8.2 Activity totals and applied actions

| Primary activity (coded) | Jobs | Models | Cache write | Output | API eq. | Share of Lead cost | Model min |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Approval | 6 | 5 O / 1 S | 223,669 | 27,256 | $2.7979 | 22.3% | 4.64 |
| Routing / diagnosis | 7 | 5 O / 2 S | 280,498 | 40,454 | $3.3222 | 26.4% | 7.16 |
| Technical supervision / recovery | 5 | 3 O / 2 S | 232,573 | 33,809 | $2.8623 | 22.8% | 5.63 |
| Repository coordination | 4 | 4 O / 0 S | 154,017 | 20,913 | $1.9217 | 15.3% | 3.82 |
| Waiting | 6 | 3 O / 3 S | 179,521 | 17,864 | $1.6698 | 13.3% | 3.17 |

Applied Lead actions (v1, summed from ledger `actions`): **8 approvals** (6 runs), 69 comments, 24 `set_labels`, 2 `update_issue`, 2 `request_changes`, 2 `reset_attempts`, 2 `report_attention`, 0 `create_issue`, 0 docs edits.

**Observations**
- Approval-coded runs: 6 of 28 jobs (21%), 22.3% of Lead cost. Waiting-coded: 6 jobs, 13.3%. Routing/diagnosis: 7 jobs, 26.4%, the largest share.
- Two Lead runs have zero applied operations: 03:18:40 (Sonnet, explicit dispatch, $0.148494) and 08:11:19 (Opus, $0.392568); together $0.541062. Other Waiting-coded runs posted comments (e.g. 09:37:14 reported a new head and pending docs).
- By operation type: comments 69 and label changes 24 dominate; approvals 8, `request_changes` 2, `reset_attempts` 2, `update_issue` 2, `report_attention` 2; no issue creation and no docs edits.
- Technical-supervision runs on LAB-BLOCKED (01:19:16, 01:28:55) concerned adjacent workflow, not MIX; v1 states that Lead granted wrong paths at 01:19 and corrected them at 01:28.


### 8.3 Dispatch timing (Tick dispatch vs report)

Tick `dispatch` timestamps for role Lead (28) paired in order with Lead report timestamps (**derived**: FIFO pairing, valid because no dispatch precedes the previous report — 0 of 27 overlaps).

| Dispatch EST | Reason | Gap from preceding dispatch | < 10 min | Report EST | Dispatch → report | Report → next dispatch | Tick record |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 01:13:11 | item | — | — | 01:19:16 | 6m 05s | 1m 51s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433190044) |
| 01:21:07 | item | 7m 56s | YES | 01:24:50 | 3m 43s | 1m 45s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433286693) |
| 01:26:35 | item | 5m 28s | YES | 01:28:55 | 2m 20s | 1h 05m 25s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433352781) |
| 02:34:20 | item | 1h 07m 45s |  | 02:47:53 | 13m 33s | 10m 49s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434231470) |
| 02:58:42 | item | 24m 22s |  | 03:04:05 | 5m 23s | 4m 45s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434531781) |
| 03:08:50 | dispatch | 10m 08s |  | 03:18:40 | 9m 50s | 19m 24s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434658977) |
| 03:38:04 | item | 29m 14s |  | 03:52:12 | 14m 08s | 3m 17s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435032398) |
| 03:55:29 | item | 17m 25s |  | 04:01:54 | 6m 25s | 3m 05s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435259470) |
| 04:04:59 | item | 9m 30s | YES | 04:08:10 | 3m 11s | 2m 53s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435378986) |
| 04:11:03 | item | 6m 04s | YES | 04:14:21 | 3m 18s | 21m 19s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435456127) |
| 04:35:40 | item | 24m 37s |  | 04:48:17 | 12m 37s | 4m 44s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435763377) |
| 04:53:01 | item | 17m 21s |  | 04:59:07 | 6m 06s | 2m 53s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436017077) |
| 05:02:00 | item | 8m 59s | YES | 05:35:37 | 33m 37s | 6m 05s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436145358) |
| 05:41:42 | item | 39m 42s |  | 05:50:06 | 8m 24s | 5m 32s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436635030) |
| 05:55:38 | item | 13m 56s |  | 06:30:32 | 34m 54s | 26m 38s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436804471) |
| 06:57:10 | item | 1h 01m 32s |  | 07:08:40 | 11m 30s | 1m 27s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437565880) |
| 07:10:07 | item | 12m 57s |  | 07:13:37 | 3m 30s | 2m 38s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437733228) |
| 07:16:15 | item | 6m 08s | YES | 07:26:44 | 10m 29s | 2m 35s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437815295) |
| 07:29:19 | item | 13m 04s |  | 07:44:08 | 14m 49s | 2m 09s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437985244) |
| 07:46:17 | item | 16m 58s |  | 07:49:39 | 3m 22s | 4m 10s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438204055) |
| 07:53:49 | item | 7m 32s | YES | 07:59:18 | 5m 29s | 5m 47s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438300283) |
| 08:05:05 | item | 11m 16s |  | 08:11:19 | 6m 14s | 13m 56s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438454289) |
| 08:25:15 | item | 20m 10s |  | 08:28:48 | 3m 33s | 3m 07s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438720912) |
| 08:31:55 | item | 6m 40s | YES | 08:35:31 | 3m 36s | 4m 46s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438815987) |
| 08:40:17 | item | 8m 22s | YES | 08:43:33 | 3m 16s | 7m 54s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438931629) |
| 08:51:27 | item | 11m 10s |  | 08:53:49 | 2m 22s | 40m 47s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439091267) |
| 09:34:36 | item | 43m 09s |  | 09:37:14 | 2m 38s | 3m 32s | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439683815) |
| 09:40:46 | item | 6m 10s | YES | 09:43:17 | 2m 31s | — | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439769342) |

| Metric | Value |
| --- | --- |
| Consecutive dispatch gaps (n) | 27 |
| Minimum / median / mean | 5m 28s / 12.95 min / 18.8 min |
| Gaps under 10 / 20 / 30 min | 10 (37.0%) / 19 (70.4%) / 23 (85.2%) |
| Under-10-min gaps with explicit `dispatch` on either end | 0 (the `dispatch` at 03:08:50 has gap 10m 08s) |
| Dispatches before the prior report | 0 of 27 |
| Report → next dispatch: min / median / max | 1m 27s / 4m 44s / 1h 05m 25s |
| Report → next dispatch under 5 min | 16 of 27 |
| Dispatch → report: min / median / max | 2m 20s / 5m 47s / 34m 54s |
| Sum of dispatch → report | 3h 56m 53s = 41.0% of the 9h 38m window |
| Sum of Lead model time (ledger) | 24.43 min = 10.3% of summed dispatch→report |

**Observations**
- Configured Lead settings (pinned source, Appendix C): min gap 10 min, lock 90 min; completion code clears `dispatched_at`, the field the ordinary min-gap check reads (`tick.py:814–823`, `2140–2177`). Observed: 10 of 27 gaps are shorter than 10 min, all between ordinary `item` dispatches. No state replay was run, so the path that produced each interval is not established.
- The Lead role ran serially: no dispatch preceded the previous report; the next dispatch followed the previous report by a median of 4m 44s (16 of 27 under 5 min).
- Dispatch → report intervals sum to 41.0% of the window, of which ledger model time is about 10.3%: most of the elapsed time per Lead run is outside model execution (startup, repo checkout, publishing, queueing; not separable).
- Long dispatch→report intervals (33m 37s at 05:02→05:35, 34m 54s at 05:55→06:30) fall in the period between the shared-failure fix and the first approval.
- The ten sub-10-min gaps fall at 01:21–01:26 (2), 04:04–05:02 (3: 9m30s, 6m04s, 8m59s), 07:16–08:40 (4: 6m08s, 7m32s, 6m40s, 8m22s) and 09:40 (1: 6m10s).


### 8.4 Consecutive-report comparisons (what changed between runs)

| Reports | Unchanged between them | New in the later run | Output tokens (runs in order) | API eq. (sum of listed runs) |
| --- | --- | --- | --- | --- |
| 02:47:53 → 03:04:05 → 03:18:40 | Three MIX PRs (#1488–#1490) held on CI; later run keeps same holds | 03:04: five more holds + saturator spec question (#1491); 03:18: changed heads on #1488, #1489, #1495 but hold reason unchanged; 0 applied ops | 2,241 / 3,369 / 1,411 | $0.4598 |
| 04:01:54 → 04:08:10 → 04:14:21 | Same shared causes (main red + M1 stub baseline) for the held modules | New Architect docs PRs routed (#1499, #1501); common cause and gate condition restated | 8,888 / 3,666 / 6,953 | $1.6422 |
| 04:48:17 → 04:59:07 | Most holds and decisions unchanged | New head on #1495 (MSVC fix) only; run notes it is the 8th Lead run in 2 h | 6,342 / 5,630 | $1.0465 |
| 05:35:37 → 05:50:06 | Same dependency on declarations; head changes were mostly Tick merges of #1502 | 05:50: EQ fast path read (no High/Medium), transient shaper Windows fix green | 8,882 / 9,816 | $1.7351 |
| 07:59:18 → 08:11:19 → 08:28:48 | Same gate dependency (4 PRs waiting for branch update/CI) | 08:11: 0 applied ops; 08:28: #1493 exhausted attempt budget blocking branch sync → reset + new `Merge main` | 3,757 / 3,620 / 6,000 | $1.4993 |
| 09:37:14 → 09:43:17 | Transient shaper waiting on A270 docs + branch sync | 09:43: head now contains #1510; W2p hold removed | 3,080 / 3,861 | $0.6603 |

**Observations**
- Each comparison records at least one new fact in a later run (new head, new PR, reset, label change); two later runs (03:18:40, 08:11:19) have zero applied operations.
- v1 states the ledger's seen-keys change with PR head SHAs; 62 of 64 branch-update operations target the nine DSPs (§11). A replay linking each Tick dispatch to its fresh-key delta is needed to attribute Lead wakes to main merges vs code, labels, stale verdicts or escalation (§15).


## 9. Hosted and cloud Architect

### 9.1 Every hosted Architect job (12, all Opus)

| EST | Reason | Activity (v1) | Scope (v1 coding) | Cache write | Output | Model min | API eq. | Gap from previous Architect record | Nearest Lead report (offset) | Report |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 01:07:53 | full-review | Full review / planning + tooling | Adjacent/other product | 99,327 | 25,541 | 5.02 | $1.8808 | — | 01:19:16 (11m 23s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7433124967) |
| 01:41:19 | batch | Approvals | Adjacent/other product | 29,816 | 3,347 | 0.70 | $0.3512 | 33m 26s | 01:28:55 (-12m 24s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7433556166) |
| 02:18:45 | batch | Technical ruling / path correction | Adjacent | 44,551 | 11,226 | 2.16 | $0.7279 | 37m 26s | 02:47:53 (29m 08s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7434039513) |
| 03:06:33 | batch | Routing correction | Adjacent | 45,219 | 9,284 | 1.76 | $0.6837 | 47m 48s | 03:04:05 (-2m 28s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7434629435) |
| 03:52:38 | batch | Architectural decision + shared failure | Direct MIX + other | 62,411 | 11,755 | 2.58 | $0.8941 | 46m 05s | 03:52:12 (-0m 26s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435217449) |
| 04:08:00 | full-review | Benchmark policy + conflict consolidation | Direct MIX + adjacent | 71,005 | 15,006 | 2.89 | $1.1184 | 15m 22s | 04:08:10 (0m 10s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435418117) |
| 04:55:00 | batch | Approval / correction / release | Adjacent/other product + shared CI | 58,874 | 10,534 | 2.36 | $0.8603 | 47m 00s | 04:59:07 (4m 07s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436045276) |
| 05:52:31 | batch | Conflict repair / approval | Direct MIX + adjacent | 67,171 | 10,135 | 2.00 | $0.9386 | 57m 31s | 05:50:06 (-2m 25s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436765423) |
| 07:12:34 | full-review | Full review / benchmark rule design | Direct MIX | 64,568 | 16,140 | 2.75 | $1.2092 | 1h 20m 03s | 07:13:37 (1m 03s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7437765723) |
| 07:50:58 | batch | Formula application / handoff | Direct MIX | 64,920 | 7,426 | 1.20 | $0.8219 | 38m 24s | 07:49:39 (-1m 19s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7438264273) |
| 09:33:50 | waited | Formula application / handoff | Direct MIX | 32,908 | 5,949 | 0.98 | $0.4706 | 1h 42m 52s | 09:37:14 (3m 24s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7439673239) |
| 10:09:08 | full-review | Full review / policy revision / release | Direct MIX | 41,801 | 10,605 | 1.73 | $0.7063 | 35m 18s | 09:43:17 (-25m 51s) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7440170261) |

| Scope tag (v1) | Jobs | Output | API eq. |
| --- | --- | --- | --- |
| Adjacent / other product only (01:07, 01:41, 02:18, 03:06, 04:55) | 5 | 59,932 | $4.5039 |
| Mixed direct MIX + adjacent/other (03:52, 04:08, 05:52) | 3 | 36,896 | $2.9510 |
| Direct MIX only (07:12, 07:50, 09:33, 10:09) | 4 | 40,120 | $3.2079 |

| Run class | Jobs | Cache write | Output | Cache read | API eq. | Model min | Mean output | Mean API eq. |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Full-review | 4 | 276,701 | 67,292 | 6,771,664 | $4.9147 | 12.39 | 16,823 | $1.2287 |
| Batch / waited | 8 | 405,870 | 69,656 | 5,536,183 | $5.7483 | 13.74 | 8,707 | $0.7185 |

**Observations**
- Full-review records at 01:07:53, 04:08:00, 07:12:34, 10:09:08: successive intervals 3h 00m 07s, 3h 04m 34s, 2h 56m 34s. Config (Appendix C): full review every 180 min, max 8/day. Full-review runs are 46.1% of Architect cost; mean cost $1.2287 vs $0.7185.
- Architect record intervals: min 15m 22s (batch 03:52:38 → full-review 04:08:00), median 46m 05s, max 1h 42m 52s (07:50:58 → 09:33:50).
- 8 of 12 Architect records are within 5 min of the nearest Lead report; the three largest offsets are 29m08s, 25m51s, 12m24s (§12).
- By v1 scope tag, 5 Architect jobs are adjacent/other-product only ($4.5039), 3 mixed, 4 MIX only ($3.2079). The first four Architect jobs (to 03:06:33) precede the first fixer record on a DSP.
- Naming: hosted A260 was renumbered A262 (#1486); cloud MIX proposal also used A260. Identifiers A262–A271 are rulings, not distinct product plans.


Hosted applied operations (v1): 6 `create_issue`, 20 `set_labels`, 18 `comment`, 1 `set_flag`, 4 `approve`, 3 `request_changes`, 4 `dispatch`, 2 `update_issue`, 4 `close_issue`. Approvals: S1d #1430 and TICK-EV #1476 (01:41), LAB-BLOCKED (04:55), REVIEW-PREC (05:52).

### 9.2 Manual cloud Architect records (5; no usage data)

| EST | Duration | Documented work (v1) | Ledger |
| --- | --- | --- | --- |
| 01:09:28 | Not recorded | Resolved #1431 conflict and merged per owner; #1458 proposal merged; 13 tasks filed (#1456, #1457, #1459–1469); #1475 record. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433144656) |
| 01:19:30 | 20 min | Cross-repo wirescape-test #108, presets copied byte-identical, merged 550c4f1; P7b ask. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433266432) |
| 02:21:03 | Not recorded | Approved/merged MIX-0 #1483; nine ready tasks released; #1486 renumbered hosted A260 and updated #1473. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434067112) |
| 03:08:59 | 15 min | Scheduled cloud: merged S1d #1430, closed #1439/#1435, routed P7b #1472. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434660759) |
| 07:07:08 | 15 min | No cloud asks open; handled owner inbox role-file approval wording #1505 (owner merges), not production DSP. | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437695419) |

**Observations**
- Three of five records have a duration (20 + 15 + 15 = 50 min; two missing); no token or cost data exists; whether a session was dedicated to this cycle is not established.
- By documented work: 2 records are direct MIX (plan/scaffold release at 01:09:28 and MIX-0 approval/merge at 02:21:03); 1 is a cross-repo P7b prerequisite (01:19:30); 1 is other product/facts (03:08:59); 1 is an adjacent role-file approval-wording item (07:07:08).


## 10. Reviews and monitoring

### 10.1 Independent code review and design review

| EST | Role | Reason | Model | Cache write | Output | Model min | API eq. | Nearest Architect record (offset) | Run |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 01:24:09 | Independent review | waited | Sonnet | 23,309 | 2,729 | 0.36 | $0.1370 | 01:07:53 (16m 16s) | [47488330652](https://github.com/kalharbi11/wirescape-lab/actions/runs/47488330652) |
| 01:49:12 | Independent review | waited | Sonnet | 32,783 | 3,684 | 0.50 | $0.1935 | 01:41:19 (7m 53s) | [47490686628](https://github.com/kalharbi11/wirescape-lab/actions/runs/47490686628) |
| 02:13:46 | Independent review | waited | Sonnet | 24,400 | 3,415 | 0.60 | $0.1591 | 02:18:45 (-4m 59s) | [47492729738](https://github.com/kalharbi11/wirescape-lab/actions/runs/47492729738) |
| 03:53:06 | Independent review | waited | Sonnet | 114,097 | 24,235 | 4.44 | $0.9600 | 03:52:38 (0m 28s) | [47500111415](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500111415) |
| 04:54:28 | Independent review | waited | Sonnet | 80,798 | 13,329 | 2.56 | $0.5869 | 04:55:00 (-0m 32s) | [47505048704](https://github.com/kalharbi11/wirescape-lab/actions/runs/47505048704) |
| 05:49:34 | Independent review | waited | Sonnet | 88,939 | 15,623 | 2.96 | $0.7078 | 05:52:31 (-2m 57s) | [47508777078](https://github.com/kalharbi11/wirescape-lab/actions/runs/47508777078) |
| 06:24:05 | Independent review | dispatch | Sonnet | 21,176 | 2,336 | 0.33 | $0.1243 | 05:52:31 (31m 34s) | [47511691305](https://github.com/kalharbi11/wirescape-lab/actions/runs/47511691305) |
| 06:37:30 | Design reviewer | waited | Opus | 13,561 | 1,143 | 0.21 | $0.1486 | 07:12:34 (-35m 04s) | [47514704661](https://github.com/kalharbi11/wirescape-lab/actions/runs/47514704661) |
| 07:11:57 | Independent review | waited | Sonnet | 35,834 | 4,136 | 0.55 | $0.2175 | 07:12:34 (-0m 37s) | [47517742028](https://github.com/kalharbi11/wirescape-lab/actions/runs/47517742028) |
| 07:47:44 | Independent review | waited | Sonnet | 41,648 | 4,829 | 0.73 | $0.2779 | 07:50:58 (-3m 14s) | [47520999535](https://github.com/kalharbi11/wirescape-lab/actions/runs/47520999535) |

**Observations**
- Independent review: 9 jobs, $3.3639, mean $0.3738. Three jobs above $0.50 (03:53:06, 04:54:28, 05:49:34) cost $2.2548 = 67.0% of independent-review cost.
- 6 of 9 independent reviews are within 5 min of an Architect record (7 of 9 within 8 min); the three costliest are within 3 min. v1 records that A267 (05:52:31) requested an independent review of REVIEW-PREC.
- Independent reviews applied 47 `review` actions, 1 `prep`, 2 `report_attention` in total (v1); actions per review job are not in the ledger rows, and 47 actions ≠ 47 PRs.
- Design reviewer: 1 job at 06:37:30 (Opus, 1,143 output, $0.1486), 4m 31s after the EQ merge (06:32:59); zero applied actions. Signed Lead reports at 06:30:32, 07:13:37, 08:53:49 and 09:43:17 mention design review as remaining or required for the PRs they cover. The target PR of the 06:37:30 job is not in the record; per-PR review-marker history is needed to establish gate compliance (§15). No inference is drawn from the count.


### 10.2 Workflow reviewer (cadence and report runs)

| EST | Reason | Model | Cache write | Output | API eq. | Gap from previous workflow-review record | Run |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 01:53:53 | cadence | Haiku | 19,470 | 5,381 | $0.0073 | — | [47491075436](https://github.com/kalharbi11/wirescape-lab/actions/runs/47491075436) |
| 02:46:56 | report | Haiku | 19,971 | 6,131 | $0.0077 | 53m 03s | [47494717933](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494717933) |
| 03:53:42 | cadence | Haiku | 19,909 | 5,523 | $0.0081 | 1h 06m 46s | [47500112761](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500112761) |
| 04:34:06 | report | Haiku | 26,921 | 10,544 | $0.0126 | 40m 24s | [47503322801](https://github.com/kalharbi11/wirescape-lab/actions/runs/47503322801) |
| 05:00:12 | report | Sonnet | 18,508 | 2,883 | $0.1096 | 26m 06s | [47506883498](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506883498) |
| 05:50:48 | report | Haiku | 24,946 | 7,004 | $0.0099 | 50m 36s | [47510679594](https://github.com/kalharbi11/wirescape-lab/actions/runs/47510679594) |
| 07:09:25 | cadence | Haiku | 23,825 | 6,435 | $0.0094 | 1h 18m 37s | [47517066759](https://github.com/kalharbi11/wirescape-lab/actions/runs/47517066759) |
| 08:09:02 | cadence | Haiku | 22,121 | 7,039 | $0.0094 | 59m 37s | [47522789469](https://github.com/kalharbi11/wirescape-lab/actions/runs/47522789469) |
| 09:05:41 | cadence | Haiku | 20,529 | 5,751 | $0.0080 | 56m 39s | [47528313989](https://github.com/kalharbi11/wirescape-lab/actions/runs/47528313989) |
| 10:07:13 | cadence | Haiku | 22,973 | 6,689 | $0.0086 | 1h 01m 32s | [47534081712](https://github.com/kalharbi11/wirescape-lab/actions/runs/47534081712) |

**Observations**
- 10 jobs, $0.1906 total; 9 Haiku, 1 Sonnet (05:00:12, `report`). 4 `report` runs fall between 02:46:56 and 05:50:48; the last four runs (07:09, 08:09, 09:05, 10:07) are all `cadence` at intervals 59m37s, 56m39s, 1h01m32s.
- Cadence-to-cadence intervals: 1h 59m 49s, 3h 15m 43s, 59m 37s, 56m 39s, 1h 01m 32s. Config (Appendix C): cadence 120 min stable / 60 min degraded / 30 min critical; min gap 20 min. Health records: critical suggested 03:53:46; the 10:07 assessment held `health/degraded` for unknown venue settings.
- Workflow reviewer applied 10 comments, 13 `ack_attention`, 2 `set_labels` (v1).


## 11. Tick operations

| Operation | Count | Share | Note |
| --- | --- | --- | --- |
| set_status | 345 | 48.3% | status transitions |
| dispatch | 102 | 14.3% | 20 build · 23 fix · 28 Lead · 11 Architect · 9 independent review · 1 design review · 10 workflow review |
| add_labels | 68 | 9.5% |  |
| update_branch | 64 | 9.0% | 62 on the nine DSP PRs; 1 LAB-BLOCKED #1481; 1 P7b #1503 |
| comment | 49 | 6.9% |  |
| swap_status | 40 | 5.6% |  |
| merge | 25 | 3.5% |  |
| remove_label | 11 | 1.5% |  |
| note | 6 | 0.8% |  |
| issue_body | 3 | 0.4% |  |
| rerun_failed | 2 | 0.3% |  |
| **Total** | 715 | 100% | 148 records |

**Observations**
- 715 operations in 148 Tick records (4.83/record). `merge` 25 operations (31 main commits in window; 6 not Tick merges).
- `update_branch`: 64 operations, 62 on DSP PRs (96.9%), 2–11 per DSP PR; 0 on MIX-0. `rerun_failed`: 2 operations.
- Branch update does not by itself imply an avoidable rebuild; the gate may require it (v1).


## 12. Lead / Architect timing proximity

Related report timestamps only; not an assumption that work could be combined (independence and authority constraints apply).

| Lead event | Related Architect event | Shared work / constraint | Interval (v1) |
| --- | --- | --- | --- |
| 03:04:05 spec escalation | 03:52:38 A264 | Saturator spec amendment; measurement needed first | 48m33s |
| 03:52:12 docs routing | 03:52:38 A264 | Same time period; routing #1497 and shared pin/spec work; may have different inputs | 26s |
| 04:01:54 common M1 diagnosis | 04:08:00 A265 | Shared M1 stub baseline; Architect creates ceilings | 6m06s |
| 04:08:10 docs routing | 04:08:00 A265 | Lead routes #1499; Architect already consolidating docs #1487/#1497/#1499 | 10s after Architect report |
| 05:35:37 docs conflict | 05:52:31 A267 | #1501 re-land A263–A265 and new non-overlap rule | 16m54s |
| 07:13:37 three approvals | 07:12:34 A268 full review | Same period; approval must use exact green verdict, independent review and authority | 1m03s after Architect report |
| 07:44:08 measurements | 07:50:58 A269 | Batch 2 ceilings formula; measured data supplied first | 6m50s |
| 07:49:39 M1-STUB approval | 07:50:58 A269 | Adjacent control code merge vs declaration; independence constraints | 1m19s |
| 07:59:18 branch update requests | 07:50:58 A269 | A269 docs landed at 07:53:46; branch heads needed update | 8m20s after report |
| 08:43:33 transient measurement | 09:33:50 A270 | 269.83% → 400% declaration | 50m17s |
| 09:37:14 wait for A270 docs | 09:33:50 A270 | Docs merge then exact head update, still pending at Lead check | 3m24s |

**Observations**
- 8 of 11 pairs are within 8m 20s; 3 pairs are 16m 54s, 48m 33s and 50m 17s apart. The Architect record is the later event in 7 pairs, the Lead report in 4.
- Pairs involving measurement data (04:01:54→A265, 07:44:08→A269) show Lead supplying measurements 6m–7m before the Architect ruling; the Lead report at 08:43:33 precedes A270 by 50m 17s.
- No cost counterfactual is computed; baseline per-run costs are in §8.1 and §9.1.


## 13. Incident evidence

Timelines overlap (the shared failure and the M1 wait affected the same PRs); wall-clock lengths and costs must not be summed. No percentage of the cycle is assigned to an incident.

### 13.1 Shared `main` CI failure (foundation catalogue pin)

| EST | Event | Source |
| --- | --- | --- |
| 01:30:52 | TEST-PIN #1484 merged — restores explicit folder-ID tuple | [#1484](https://github.com/kalharbi11/wirescape-lab/pull/1484) |
| 02:19:38 | MIX-0 #1483 merged — adds nine folder IDs. Each of #1483 and #1484 had passed on its own base; combined state fails `test_ui_catalogue.FolderPresentationTests.test_folder_entries_follow_stock_sorted_by_id_without_spdx` (line 319) | [A264 report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435217449) |
| 03:50:29 | First fixer record on a DSP task (#1495, `infra`); Lead 03:52 notes a Windows golden PortAudio configure error (not shown to be the same failure) | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435188551) |
| 03:52:38 | A264 reproduces on `62801e0`: 350 tests, 1 failure; files MAIN-PIN #1498 stating every open PR's Lab CI is red until the fix | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435217449) |
| 03:53:46 | Health `critical` suggested | [#1381](https://github.com/kalharbi11/wirescape-lab/issues/1381#issuecomment-7435739660) |
| 03:55:29 | MAIN-PIN dispatched | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435259470) |
| 04:00:32 | MAIN-PIN builder record (49.461 s model time; 2,087 output; 12,688 cache write; $0.004794) | [ledger](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435319469) |
| 04:13:07 | MAIN-PIN #1500 merged | [#1500](https://github.com/kalharbi11/wirescape-lab/pull/1500) |
| 04:48:17 | Lead: MAIN-PIN landed; requested main updates on #1501 / #1496; holds listed for nine modules | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435947080) |
| 05:35:37 | Lead: Lab CI green on limiter and EQ; only M1 red | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436561156) |

**Observations**
- Intervals: MIX-0 merge → A264 report 1h 33m 00s; A264 report → fix merge 20m 29s; MAIN-PIN dispatch → merge 17m 38s; MIX-0 merge → fix merge 1h 53m 29s.
- The first failing check time is not in the records; the 02:19:38 merge is the transition A264 indicates.
- Phase 2 (02:19:40–04:13:09) contains 32 hosted records, 10 of them fixers; they are not attributed to the failure (outcomes mixed: pushes, `no_commit`, `unrelated`, `infra`).
- The workflow reviewer noted its pack lacked a direct green-`main` run; PR-level green is a different signal from main-level green (v1, health report).
- A264's account: two PRs each passed on its own base; the failure appeared when both were on `main`.


### 13.2 M1 paired benchmark: stub baseline and slot cap

| Module | Reported measurement (increase vs stub baseline, as quoted) | Declared ceiling | Ceiling ÷ measurement | ceil₅₀(1.3 × measurement) | Equal? | Source / note (v1) |
| --- | --- | --- | --- | --- | --- | --- |
| EQ | Within +1% after fast path | None needed | — | — | — | Lead 06:30; #1490 code fix |
| Compressor | ~+398% | 550% | 1.38× | 550 | yes | A265 and Lead 04:01; measured approximate |
| Limiter | +174% (Lead approval) | 250% | 1.44× | 250 | yes | A265, Lead 07:13 |
| Gate | Not individually extracted | 300% | — | — | — | A265 |
| Saturator | +1857.80% arm64 | 2450% | 1.32× | 2450 | yes | Lead 07:44, A269 |
| Stereo tool | +255.23% arm64 | 350% | 1.37× | 350 | yes | Lead 07:44, A269 |
| Envelope follower | ~+349%; newer run pending at handoff | 500% | 1.43× | 500 | yes | Lead 07:44, A269 |
| Transient shaper | +269.83% arm64 | 400% | 1.48× | 400 | yes | Run 47523207094, Lead 08:43, A270 |
| Mix filter | No quoted measured max at A271 | 600% provisional | — | — | — | A271 overturn threshold +461%; not measured |

Declaration chain (EST):

| Item | Measurement reported | Architect ruling | Declaration docs on main | Module merge(s) |
| --- | --- | --- | --- | --- |
| Batch 1: compressor, limiter, gate | 04:01:54 Lead: compressor ~+398%, common cause | 04:08:00 A265: 1.3× measured max, rounded to 50; cap of 3 declarations; expiry 7 days | 05:55:35 (#1504; #1501 conflicted) | 07:14:28, 07:17:58, 07:29:15 |
| EQ (no declaration) | 05:19:50 fast-path push; 05:50:06 Lead reads it; M1 within +1% | — | — | 06:32:59 |
| Rule change for stub bases | A268 cites `no_commit` on task IDs 1461–1466 as evidence of a shared rule issue | 07:12:34 A268: lifts 3-slot rotation for `basis: stub` (max 9 entries, expiry ≤14 d); files M1-STUB #1506 | 07:50:30 (#1508 code) | — |
| Batch 2: saturator, stereo tool, envelope follower | 07:44:08 Lead measurements | 07:50:58 A269: ceilings 2450/350/500 | 07:53:46 (#1509) | 08:37:04, 08:54:42, 08:55:40 |
| Transient shaper | 08:43:33 Lead: +269.83% arm64 | 09:33:50 A270: ceiling 400 | 09:36:16 (#1510) | 10:04:33 |
| Mix filter | none (no quoted measurement) | 10:09:08 A271: 600 provisional; overturn threshold +461%; reverses A270 wait | 10:10:59 (#1511) | 10:42:00 |

**Observations**
- For the six modules with a quoted measurement, the declared ceiling equals ceil₅₀(1.3 × measurement) in every row (computed here); mix filter's 600 ÷ 1.3 = 461.5 matches the stated +461% overturn threshold; gate (300) has no quoted measurement in v1.
- Measurement report → Architect ruling: batch 1 6m 06s; batch 2 6m 50s; transient shaper 50m 17s. Ruling → declaration docs on main: batch 1 1h 47m 35s; batch 2 2m 48s; transient 2m 26s; mix filter 1m 51s. The batch-1 interval overlaps the docs-conflict period (§13.3).
- Declaration landing → first dependent merge: 37m 24s (EQ, which needed none), 1h 18m 53s (compressor), 43m 18s (stereo tool), 28m 17s (transient), 31m 01s (mix filter).
- Benchmark numbers are reported values, not independently re-run Callgrind artifacts; no platform-wide max-percent verification is claimed (v1).
- A later branch-sync problem consumed a Lead reset on #1493 after the rule change (08:28:48): exhausted fixer attempts blocked `update_branch`.
- Direct code repair: M1-STUB builder (Haiku, 23.406 s model time, 4,956 output, $0.009089); Lead approval 07:49:39; merged 07:50:30.


### 13.3 Overlapping Architect docs PRs (RULINGS.md)

| EST | Event | Source |
| --- | --- | --- |
| 04:08:00 | A265 consolidates #1487 / #1497 / #1499 into #1501 (closed/superseded) | [A265](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7435418117) |
| 05:00:05 | #1502 (A266) merged; appends at the same RULINGS.md location | [#1502](https://github.com/kalharbi11/wirescape-lab/pull/1502) |
| 05:35:37 | Lead runs `git merge-tree`: one conflict (RULINGS.md), four files clean; nine MIX PRs and P7b waiting on #1501's declarations | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436561156) |
| 05:50:06 | M1 declaration list still empty on main (Lead report) | [report](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436736283) |
| 05:52:31 | A267 re-lands five files, closes #1501, adds rule against appending to RULINGS.md while an earlier Architect docs PR touching it is open | [A267](https://github.com/kalharbi11/wirescape-lab/issues/855#issuecomment-7436765423) |
| 05:55:35 | #1504 merged (A263–A265 incl. M1/P7b declarations) | [#1504](https://github.com/kalharbi11/wirescape-lab/pull/1504) |

**Observations**
- A265 report → #1504 on main: 1h 47m 35s; #1502 on main → #1504 on main: 55m 30s.
- Participants named as overlapping/conflicting: #1487, #1497, #1499, #1501, #1502; resolution: #1504. #1486 (renumbering) is chronologically related but not established as a conflict participant.
- A262–A265 reports each created append edits to the same file; not every Architect run in the interval was conflict repair (v1).


### 13.4 Hosted-venue limitations

**Facts recorded**
- Lead 02:47:53 and 03:04:05: hosted builder lacked network access, so must_pass commands could not run and handoffs were `partial` (three PRs #1488–#1490 at 02:47; five more at 03:04, plus a saturator spec question on #1491). 03:18:40 (explicit dispatch): eight MIX PRs held under W2p with CI pending/queued; no actions.
- Workflow-health records: nlohmann_json download needed network (fixer/must-pass); `gh` denied in the fixer; digest error lines limited to Windows for certain jobs. A later assessment (outside the window) and the 10:07 assessment still lacked venue-settings evidence.
- Exact partial-handoff count across all 19 builder jobs requires PR handoff parsing (§15).


### 13.5 Specification and implementation items

| Module | Item | v1 characterization |
| --- | --- | --- |
| Saturator | Builder flagged −60 dBFS full-scale aliasing row as infeasible at 2×; Lead routed with measurements (03:04:05); A264 amended to −60 dBFS at 0.01 input peak, −20 dBFS at full scale | specification decision (not only a workflow gate) |
| EQ | Fixer pushed settled bit-exact fast path (05:19:50); Lead 05:50 no High/Medium; M1 within +1%; merged 06:32:59 | code correction / optimization |
| Transient shaper | MSVC fixes pushed (04:54:02): no `M_PI`, no narrowing in `ws2_config` init; Lab CI/golden green at 05:50 | M1 declaration still needed |
| Mix filter | Review-raised issue (entry band at bypass limits); Lead 07:08:40 three-item `request_changes`; fixer 07:14:42 pushed; merge describes skipping biquads when fully bypassed + test that bypass clears state | — |
| P7b chaos_lite | Cloud copied missing presets (test repo #108); hosted release first used `queued` instead of `ready`, corrected by A266; card declaration held by docs conflict; `no_commit` fixer 05:45:50; Lead approved 07:13:37; merged 07:41:24 | separate product work |

### 13.6 Adjacent workflow repairs

| Task | Record |
| --- | --- |
| LAB-BLOCKED #1471 / #1481 | Corrected `create_issue status/blocked` refusal that blocked filing P7b. Lead 01:19 granted wrong paths → fixer `out_of_path` 01:25 → Lead 01:28 corrected → A262 proposed extra test file → A263 revised NOTE.md wording. Merged 04:57:23. Fixer records: 3 ($0.1286). |
| REVIEW-PREC #1478 / #1485 | Fix for silent same-head changes-requested override (from P7). A262 found comment ID dropped by snapshot; A263 kept scope; A266 reversed fixture-byte-identical premise; A267 approved. Tick re-added `needs/architect` while a change request stood and Lead excluded dual-label items; A265 performed the path grant. Merged 05:53:55. Fixer records: 3 ($0.7629). |
| TEST-PIN #1479 / #1484 | P7 review corrective test; later interacted with MIX-0 (§13.1). Merged 01:30:52. |
| TICK-EV #1456 / #1476 | Own-event red-check filtering. Merged 01:42:27. Approved by Architect 01:41. |
| PROMO-A97 #1470 / #1482 | Promotion automation. Merged 01:24:19. |
| #1505 | Role-file approval wording; owner merge; not merged in window (07:07:08 manual record). |

**Observations**
- Adjacent items shared the same CI failure and docs conflicts and drew on the same Lead/Architect runs (v1); they cannot be separated from MIX in Lead/Architect token totals.
- Dual-label (`needs/architect` + `needs/lead`) skipped by both packs (A263/A265 reports); pinned source: Lead scan excludes `needs/architect`, Architect pack excludes ordinary `needs/lead` if Lead is live (Appendix C).


### 13.7 Queue exhaustion and cycle boundary

**Facts recorded**
- Owner question #1473 records plan 0028 as built as far as the lab could; parked items (S-6a/M12 etc.) need owner decision or cross-repo input. `queue_exhausted` was set and repeatedly reported; no new tasks were filed in 28 Lead jobs. The separately authorized mixing set was released regardless.
- Post-window board (not used for in-window utilization): 0 ready/queued; demo #1512 failing; owner #1473; LFO blocked.
- 10:42:00 is a valid cycle boundary for MIX; it is not the end of all production work.


## 14. Pattern register

Cross-table patterns, stated as measurements. Each cites the table where it is computed. These are descriptive; none asserts a cause or a remedy.

| # | Pattern | Measurement | Where |
| --- | --- | --- | --- |
| P1 | Spend concentration by role | Lead + Architect = 39.2% of jobs, 60.2% of cost; builder + fixer = 41.2% of jobs, 30.2% of cost, 61.7% of output | §3.1–3.2 |
| P2 | Opus carries most cost | Opus 39.2% of jobs, 65.2% of cost; Lead Opus 20/28 runs = 91.0% of Lead cost | §3.3 |
| P3 | Front-loaded activity | 74 of 102 jobs and 70.3% of cost before 06:00; 50% of cost by 04:54:02; hours 01–02 hold 56% of output | §4.1 |
| P4 | Build finished early, delivery late | all nine DSP PR records by 02:54:12 (27m 25s after fan-out); first DSP merge 06:32:59; last 10:42:00; record→merge 3h58m–7h48m | §6.2–6.3 |
| P5 | Late window: coordination without production | after 08:00: 12 jobs (7 Lead, 2 Architect, 3 workflow review), 0 builder/fixer/independent review; 5 of 10 MIX commits | §4.1 |
| P6 | Merges track declaration-docs landings | each DSP merge 28m 17s–1h 33m 40s after the latest landing; 4 landings → 4 merge clusters; Lead approval → merge ≤ 4m 21s where recorded | §5.2 |
| P7 | Three DSP merges without a recorded Lead approval | envelope follower (08:55:40), transient shaper (10:04:33), mix filter (10:42:00): merge route not documented in v1; last Lead run 09:43:17 | §5.2 |
| P8 | Branch-update volume scales with PR lifetime | 62 updates on nine DSPs (0.50–1.45/h), r = 0.98 with latency (n=9); updates ≈ 0.55 per main commit during PR lifetime | §6.3 |
| P9 | Fixer activity is concentrated | 20 of 23 fixer records in 2h 03m 57s; all 11 `no_commit` inside; none after 07:14:42 | §7.2 |
| P10 | Fixers without push on merged DSPs | six DSPs merged with no fixer push after 10 fixer jobs (8 `no_commit`, 1 `unrelated`, 1 `error`) | §6.3, §7.3 |
| P11 | Repeated no_commit on same task | limiter, gate, envelope follower each had two consecutive `no_commit`; stereo tool `no_commit` then `error` | §7.3 |
| P12 | Fixer model ladder | first fixer tier = builder tier in 11 of 12 tasks; tier never decreases within a task | §7.3 |
| P13 | Lead runs are serial; many gaps are below the configured minimum | 0 of 27 dispatches overlap the prior run; median report→next dispatch 4m 44s; 10 of 27 dispatch gaps < 10 min; Lead run time (dispatch→report) = 41.0% of the window | §8.3 |
| P14 | Most of Lead elapsed time is not model time | ledger model time = 10.3% of dispatch→report (derived) | §8.3 |
| P15 | Lead approvals are a small share of Lead runs | 6 of 28 runs (22.3% of Lead cost) are approval-coded; 14 runs ($5.45) precede the first approval | §8.1–8.2 |
| P16 | Lead pack size varies with model and phase | cache write per run: Sonnet ≤36,109, Opus 26,405–72,076, peak 05:50:06 | §8.1 |
| P17 | Architect full review on ~3 h cadence | 4 full-review records at 2h56m–3h05m intervals; mean cost 1.7× a batch run | §9.1 |
| P18 | Architect records cluster with Lead reports | 8 of 12 Architect records within 5 min of the nearest Lead report | §9.1, §12 |
| P19 | Independent review adjacent to Architect runs | 6 of 9 reviews within 5 min of an Architect record; the 3 costliest (≥$0.58) are within 3 min | §10.1 |
| P20 | Declaration ceilings follow a stated formula | 6 of 6 measured modules: ceiling = ceil₅₀(1.3 × measurement); post-ruling landing 1m 51s–2m 48s except batch 1 (1h 47m 35s) | §13.2 |
| P21 | Longest ruling → landing interval coincides with the docs-PR overlap | batch-1 ruling→landing 1h 47m 35s (others ≤ 2m 48s); five overlapping docs PRs; M1 declaration list empty on main until 05:55:35 | §13.3 |
| P22 | Shared failure appeared when two PRs, each green on its own base, were both on main (A264) | MIX-0 (#1483) + TEST-PIN (#1484); fix merged 1h 53m 29s after MIX-0 | §13.1 |
| P23 | Adjacent work in coordination records | 5 of 12 Architect jobs adjacent-only; 2 of 28 Lead runs on LAB-BLOCKED; adjacent builders+fixers = 13.1% (see §6.6) | §6.6, §8.2, §9.1 |
| P24 | Design-review ledger entries vs “design review due” statements | 1 design-reviewer job (06:37:30) vs repeated Lead statements; no per-PR history | §10.1 |
| P25 | Hosted-venue limits recur in records | Lead 02:47/03:04 cite partial handoffs on 8 PRs (3 + 5) because must_pass could not run (no network); 03:18:40: eight PRs held with CI pending; health records cite network/`gh` denial | §13.4 |
| P26 | Non-product commits dominate main | docs + workflow + guide = 19 of 31 commits vs MIX 10 | §5.1 |
| P27 | Workflow reviewer is low cost, regular cadence | 10 runs = 0.49% of cost; later cadence intervals 56m–1h02m | §10.2 |

## 15. Data gaps (needed for causal or counterfactual analysis)

| Missing / unverified data | Needed evidence | What it would permit |
| --- | --- | --- |
| Exact job launch-to-finish and runner slot occupancy | GitHub Actions run/job timestamps, queued/in-progress times, board historical states, concurrency limits | Actual slot-minutes, queued minutes, idle capacity with ready work |
| Exact CI gate latency and reruns | Check-suite/check-run history per PR SHA, `lab/verdict` timeline, check artifacts; distinguish main, PR merge commit and branch SHA | Attribute wait to CI vs approvals vs declared-change docs; detect redundant reruns |
| Per-dispatch actionability and model escalation | Pre-dispatch snapshot, fresh keys, recovery keys, comments and model_select decision from historical code revision | Deterministic replay of 10m/20m cooldown and routing; identify avoidable starts without hindsight |
| Unique design review/independent reviewer coverage | Exact-head approvals, design-reviewed events, changed module diffs, acceptance gate state | Review integrity and which merge approvals were legally combinable |
| Cloud session utilization | Start/end, token categories / provider meter and pool if available | Total cross-role spend; not possible from current five manual records |
| Incremental Opus work | Controlled replay with identical starting pack and added tasks, compare output/cache write/read and quality | Measure actual cost of absorption versus launching a separate Lead |
| Builder-model comparison | Matched tasks / randomized allocation or normalized task complexity and test coverage | Distinguish model choice from module differences |
| Hosted sandbox settings / CI digest | Network and gh read permissions, historical errors, dependency caching | Confirm unresolved incident 3 and classify infrastructure-driven jobs |
| Exact work classification on mixed runs | Action-level timing/token attribution or segmented execution | Allocate shared Architect and Lead usage to MIX, adjacent workflow and other products |

Outputs here are descriptive subsets by observed task ID, role, reason or documented activity. The six Waiting-coded Lead runs and the 12 MIX non-push fixers are cohorts for review, not a measure of avoidable runs. No savings, staffing or redesign estimate is made.

## Appendix A — Hosted job ledger (102 rows)

Rows transcribed from #856 JSON and joined to Actions runs. `ms` = model/session duration. H/S/O = Haiku/Sonnet/Opus 5.5. Role: A Architect, B builder, F fixer, L Lead, R independent review, V design reviewer, W workflow reviewer. The five manual cloud records are in §9.2. The “Task” column is added in v2 from the task map in §6.

| Time | Role | Model | Reason | Task | PR | Outcome | ms | Input | Cache write | Output | Cache read | API $ | Run | Ledger |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 01:07:53 | A | O | full-review | — | — | ok | 300901 | 78 | 99,327 | 25,541 | 2,875,482 | 1.880844 | [47486693148](https://github.com/kalharbi11/wirescape-lab/actions/runs/47486693148) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433125130) |
| 01:08:23 | B | S | build | 1456 TICK-EV | 1476 | pr_opened | 44024 | 30 | 29,682 | 4,280 | 516,039 | 0.213192 | [47487162234](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487162234) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433131595) |
| 01:08:33 | B | H | build | 1457 GUIDE-FIX | 1477 | pr_opened | 37285 | 22 | 30,124 | 7,252 | 393,389 | 0.013587 | [47487167757](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487167757) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433133858) |
| 01:12:20 | B | H | build | 1471 LAB-BLOCKED | 1481 | pr_opened | 37917 | 18 | 24,396 | 5,335 | 272,776 | 0.010276 | [47487490751](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487490751) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433179881) |
| 01:12:49 | B | H | build | 1470 PROMO-A97 | 1482 | pr_opened | 72027 | 16 | 39,038 | 7,243 | 329,766 | 0.014728 | [47487486912](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487486912) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433185700) |
| 01:16:00 | B | S | build | 1459 MIX-0 scaffold | 1483 | pr_opened | 315717 | 54 | 96,108 | 24,691 | 2,167,448 | 0.848195 | [47487401411](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487401411) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433224049) |
| 01:16:12 | B | H | build | 1479 TEST-PIN | 1484 | pr_opened | 34220 | 16 | 19,300 | 5,708 | 225,590 | 0.008972 | [47487773718](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487773718) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433226308) |
| 01:19:16 | L | S | item | — | — | ok | 23438 | 14 | 18,942 | 2,819 | 188,051 | 0.122791 | [47487775344](https://github.com/kalharbi11/wirescape-lab/actions/runs/47487775344) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433263411) |
| 01:24:09 | R | S | waited | — | — | ok | 21611 | 12 | 23,309 | 2,729 | 164,184 | 0.136968 | [47488330652](https://github.com/kalharbi11/wirescape-lab/actions/runs/47488330652) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433323909) |
| 01:24:50 | L | S | item | — | — | ok | 17107 | 8 | 20,577 | 1,882 | 98,401 | 0.110984 | [47488469315](https://github.com/kalharbi11/wirescape-lab/actions/runs/47488469315) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433331853) |
| 01:25:29 | F | H | review | 1471 LAB-BLOCKED | 1481 | out_of_path | 50193 | 22 | 24,830 | 7,221 | 352,675 | 0.012105 | [47488467554](https://github.com/kalharbi11/wirescape-lab/actions/runs/47488467554) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433339891) |
| 01:28:55 | L | S | item | — | — | ok | 17922 | 8 | 22,938 | 2,217 | 99,105 | 0.123849 | [47488945340](https://github.com/kalharbi11/wirescape-lab/actions/runs/47488945340) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433381561) |
| 01:41:19 | A | O | batch | — | — | ok | 41875 | 14 | 29,816 | 3,347 | 228,383 | 0.351201 | [47490038423](https://github.com/kalharbi11/wirescape-lab/actions/runs/47490038423) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433556431) |
| 01:46:49 | B | S | build | 1478 REVIEW-PREC | 1485 | pr_opened | 87161 | 36 | 48,575 | 11,052 | 832,466 | 0.388139 | [47490404422](https://github.com/kalharbi11/wirescape-lab/actions/runs/47490404422) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433626591) |
| 01:49:12 | R | S | waited | — | — | ok | 29809 | 16 | 32,783 | 3,684 | 254,607 | 0.193465 | [47490686628](https://github.com/kalharbi11/wirescape-lab/actions/runs/47490686628) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433656245) |
| 01:53:53 | W | H | cadence | — | — | ok | 23347 | 6 | 19,470 | 5,381 | 68,427 | 0.007269 | [47491075436](https://github.com/kalharbi11/wirescape-lab/actions/runs/47491075436) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433714406) |
| 02:13:46 | R | S | waited | — | — | ok | 36268 | 18 | 24,400 | 3,415 | 272,696 | 0.159056 | [47492729738](https://github.com/kalharbi11/wirescape-lab/actions/runs/47492729738) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7433979417) |
| 02:18:45 | A | O | batch | — | — | ok | 129800 | 34 | 44,551 | 11,226 | 734,425 | 0.727949 | [47493042597](https://github.com/kalharbi11/wirescape-lab/actions/runs/47493042597) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434039657) |
| 02:33:03 | B | S | build | 1461 MIX-2 compressor | 1488 | pr_opened | 292001 | 44 | 59,361 | 26,554 | 1,206,500 | 0.623722 | [47494063709](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494063709) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434216251) |
| 02:33:33 | B | S | build | 1462 MIX-3 limiter | 1489 | pr_opened | 325717 | 50 | 80,325 | 31,671 | 1,725,368 | 0.810647 | [47494067806](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494067806) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434222071) |
| 02:34:48 | B | S | build | 1460 MIX-1 EQ | 1490 | pr_opened | 380888 | 56 | 70,802 | 35,787 | 1,691,052 | 0.810295 | [47494059754](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494059754) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434237601) |
| 02:41:09 | B | S | build | 1464 MIX-5 saturator | 1491 | pr_opened | 418445 | 38 | 80,657 | 45,577 | 1,162,174 | 0.894691 | [47494075616](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494075616) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434313685) |
| 02:41:23 | B | H | build | 1465 MIX-6 stereo tool | 1492 | pr_opened | 521025 | 56 | 109,780 | 73,268 | 2,365,483 | 0.218001 | [47494079451](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494079451) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434316692) |
| 02:41:41 | B | H | build | 1466 MIX-7 envelope follower | 1493 | pr_opened | 558377 | 72 | 127,016 | 90,714 | 3,544,712 | 0.339611 | [47494083551](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494083551) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434321111) |
| 02:46:56 | W | H | report | — | — | ok | 25918 | 6 | 19,971 | 6,131 | 68,365 | 0.007744 | [47494717933](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494717933) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434391038) |
| 02:47:53 | L | S | item | — | — | ok | 20260 | 14 | 27,104 | 2,241 | 201,996 | 0.151054 | [47494716101](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494716101) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434403637) |
| 02:48:03 | B | S | build | 1463 MIX-4 gate | 1494 | pr_opened | 584109 | 40 | 68,256 | 31,536 | 1,183,126 | 0.706777 | [47494071740](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494071740) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434405785) |
| 02:51:10 | B | S | build | 1468 MIX-9 transient shaper | 1495 | pr_opened | 260325 | 44 | 44,718 | 19,752 | 980,615 | 0.474542 | [47494714460](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494714460) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434442792) |
| 02:54:12 | B | H | build | 1467 MIX-8 mix filter | 1496 | pr_opened | 750430 | 3,080 | 167,052 | 111,802 | 4,343,259 | 0.423224 | [47494087700](https://github.com/kalharbi11/wirescape-lab/actions/runs/47494087700) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434478759) |
| 03:04:05 | L | S | item | — | — | ok | 29490 | 18 | 24,428 | 3,369 | 287,900 | 0.160228 | [47496711778](https://github.com/kalharbi11/wirescape-lab/actions/runs/47496711778) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434599207) |
| 03:06:33 | A | O | batch | — | — | ok | 105893 | 32 | 45,219 | 9,284 | 680,624 | 0.683685 | [47496714189](https://github.com/kalharbi11/wirescape-lab/actions/runs/47496714189) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434629606) |
| 03:18:40 | L | S | dispatch | — | — | ok | 13297 | 10 | 29,902 | 1,411 | 147,562 | 0.148494 | [47497576251](https://github.com/kalharbi11/wirescape-lab/actions/runs/47497576251) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434785221) |
| 03:18:53 | F | H | review | 1471 LAB-BLOCKED | 1481 | fix_pushed | 20290 | 14 | 14,548 | 2,777 | 179,918 | 0.006099 | [47497580480](https://github.com/kalharbi11/wirescape-lab/actions/runs/47497580480) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7434788271) |
| 03:50:29 | F | S | red | 1468 MIX-9 transient shaper | 1495 | infra | 11366 | 8 | 12,718 | 1,255 | 93,962 | 0.072834 | [47500105170](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500105170) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435188551) |
| 03:50:34 | F | S | red | 1471 LAB-BLOCKED | 1481 | no_commit | 164287 | 22 | 14,582 | 2,356 | 284,426 | 0.110375 | [47500101592](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500101592) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435189620) |
| 03:52:12 | L | S | item | — | — | ok | 28954 | 16 | 36,109 | 3,172 | 287,927 | 0.204981 | [47500107749](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500107749) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435210019) |
| 03:52:38 | A | O | batch | — | — | ok | 154832 | 30 | 62,411 | 11,755 | 797,798 | 0.894068 | [47500110108](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500110108) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435217671) |
| 03:53:06 | R | S | waited | — | — | ok | 266400 | 74 | 114,097 | 24,235 | 2,611,621 | 0.960048 | [47500111415](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500111415) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435226009) |
| 03:53:42 | W | H | cadence | — | — | ok | 24978 | 10 | 19,909 | 5,523 | 136,754 | 0.008112 | [47500112761](https://github.com/kalharbi11/wirescape-lab/actions/runs/47500112761) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435236764) |
| 03:56:31 | F | S | red | 1461 MIX-2 compressor | 1488 | no_commit | 17724 | 14 | 20,279 | 1,720 | 203,111 | 0.118655 | [47501078154](https://github.com/kalharbi11/wirescape-lab/actions/runs/47501078154) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435271722) |
| 04:00:32 | B | H | build | 1498 MAIN-PIN | 1500 | pr_opened | 49461 | 10 | 12,688 | 2,087 | 121,147 | 0.004794 | [47501552114](https://github.com/kalharbi11/wirescape-lab/actions/runs/47501552114) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435319469) |
| 04:00:33 | F | S | red | 1460 MIX-1 EQ | 1490 | unrelated | 16813 | 10 | 14,929 | 1,703 | 125,092 | 0.089275 | [47501542900](https://github.com/kalharbi11/wirescape-lab/actions/runs/47501542900) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435319768) |
| 04:01:54 | L | O | item | — | — | ok | 107359 | 32 | 44,138 | 8,888 | 651,745 | 0.661341 | [47501553928](https://github.com/kalharbi11/wirescape-lab/actions/runs/47501553928) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435337227) |
| 04:03:07 | F | S | red | 1462 MIX-3 limiter | 1489 | no_commit | 30693 | 24 | 19,439 | 2,947 | 345,276 | 0.141802 | [47501867600](https://github.com/kalharbi11/wirescape-lab/actions/runs/47501867600) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435352690) |
| 04:04:52 | F | S | red | 1463 MIX-4 gate | 1494 | no_commit | 15496 | 12 | 15,241 | 1,615 | 153,898 | 0.092528 | [47502161975](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502161975) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435377131) |
| 04:06:28 | F | H | red | 1466 MIX-7 envelope follower | 1493 | no_commit | 107383 | 28 | 33,495 | 10,599 | 499,188 | 0.016993 | [47502158526](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502158526) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435399102) |
| 04:08:00 | A | O | full-review | — | — | ok | 173216 | 42 | 71,005 | 15,006 | 1,250,359 | 1.118400 | [47502165032](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502165032) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435418278) |
| 04:08:10 | L | O | item | — | — | ok | 45488 | 14 | 32,077 | 3,666 | 239,003 | 0.377793 | [47502375286](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502375286) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435420231) |
| 04:09:43 | F | H | red | 1465 MIX-6 stereo tool | 1492 | no_commit | 292561 | 54 | 38,588 | 13,222 | 1,005,083 | 0.024385 | [47502155049](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502155049) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435439579) |
| 04:12:13 | F | H | red | 1467 MIX-8 mix filter | 1496 | fix_pushed | 110256 | 46 | 44,913 | 18,231 | 1,078,052 | 0.028883 | [47502707519](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502707519) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435470387) |
| 04:13:31 | F | S | review | 1478 REVIEW-PREC | 1485 | fix_pushed | 69857 | 32 | 34,827 | 6,951 | 634,587 | 0.272341 | [47502899363](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502899363) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435486136) |
| 04:14:21 | L | O | item | — | — | ok | 81308 | 20 | 46,995 | 6,953 | 439,804 | 0.603061 | [47502907541](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502907541) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435496536) |
| 04:34:06 | W | H | report | — | — | ok | 47111 | 12 | 26,921 | 10,544 | 192,897 | 0.012586 | [47503322801](https://github.com/kalharbi11/wirescape-lab/actions/runs/47503322801) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435742796) |
| 04:34:18 | F | O | red | 1464 MIX-5 saturator | 1491 | unrelated | 203269 | 36 | 25,402 | 5,226 | 569,110 | 0.421702 | [47502902854](https://github.com/kalharbi11/wirescape-lab/actions/runs/47502902854) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435745187) |
| 04:48:17 | L | O | item | — | — | ok | 72147 | 22 | 37,468 | 6,342 | 373,864 | 0.501445 | [47505046934](https://github.com/kalharbi11/wirescape-lab/actions/runs/47505046934) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7435947257) |
| 04:52:43 | F | O | red | 1478 REVIEW-PREC | 1485 | no_commit | 44574 | 18 | 24,512 | 2,949 | 266,509 | 0.308450 | [47505041960](https://github.com/kalharbi11/wirescape-lab/actions/runs/47505041960) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436013106) |
| 04:54:02 | F | O | red | 1468 MIX-9 transient shaper | 1495 | fix_pushed | 175177 | 42 | 33,673 | 5,937 | 757,250 | 0.539742 | [47505995924](https://github.com/kalharbi11/wirescape-lab/actions/runs/47505995924) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436031626) |
| 04:54:28 | R | S | waited | — | — | ok | 153343 | 44 | 80,798 | 13,329 | 1,303,531 | 0.586923 | [47505048704](https://github.com/kalharbi11/wirescape-lab/actions/runs/47505048704) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436037680) |
| 04:55:00 | A | O | batch | — | — | ok | 141690 | 36 | 58,874 | 10,534 | 892,224 | 0.860261 | [47505475156](https://github.com/kalharbi11/wirescape-lab/actions/runs/47505475156) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436045484) |
| 04:56:23 | F | S | red | 1465 MIX-6 stereo tool | — | error | 14497 | 8 | 14,034 | 1,641 | 93,822 | 0.081944 | [47506511979](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506511979) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436064652) |
| 04:59:07 | L | O | item | — | — | ok | 71329 | 20 | 44,036 | 5,630 | 400,272 | 0.545022 | [47506514971](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506514971) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436102965) |
| 04:59:56 | F | O | review | 1478 REVIEW-PREC | 1485 | fix_pushed | 29513 | 16 | 13,609 | 1,682 | 197,842 | 0.182144 | [47506867334](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506867334) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436116046) |
| 05:00:12 | W | S | report | — | — | ok | 20690 | 6 | 18,508 | 2,883 | 67,450 | 0.109619 | [47506883498](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506883498) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436119811) |
| 05:17:22 | F | O | red | 1462 MIX-3 limiter | 1489 | no_commit | 29131 | 12 | 18,072 | 2,241 | 157,420 | 0.220928 | [47506873818](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506873818) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436338244) |
| 05:19:37 | B | S | build | 1472 P7b chaos_lite | 1503 | pr_opened | 160440 | 34 | 53,122 | 5,961 | 920,719 | 0.364238 | [47506882185](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506882185) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436366062) |
| 05:19:50 | F | O | red | 1460 MIX-1 EQ | 1490 | fix_pushed | 287722 | 62 | 57,437 | 14,490 | 1,584,806 | 1.066505 | [47506876404](https://github.com/kalharbi11/wirescape-lab/actions/runs/47506876404) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436368729) |
| 05:35:37 | L | O | item | — | — | ok | 93252 | 28 | 57,223 | 8,882 | 625,044 | 0.760545 | [47507261157](https://github.com/kalharbi11/wirescape-lab/actions/runs/47507261157) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436561347) |
| 05:45:50 | F | S | red | 1472 P7b chaos_lite | 1503 | no_commit | 21233 | 18 | 21,179 | 2,167 | 247,461 | 0.131168 | [47510673204](https://github.com/kalharbi11/wirescape-lab/actions/runs/47510673204) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436684720) |
| 05:49:34 | R | S | waited | — | — | ok | 177370 | 60 | 88,939 | 15,623 | 1,956,868 | 0.707793 | [47508777078](https://github.com/kalharbi11/wirescape-lab/actions/runs/47508777078) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436730128) |
| 05:50:06 | L | O | item | — | — | ok | 113965 | 38 | 72,076 | 9,816 | 1,007,428 | 0.974566 | [47510674781](https://github.com/kalharbi11/wirescape-lab/actions/runs/47510674781) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436736453) |
| 05:50:48 | W | H | report | — | — | ok | 31196 | 10 | 24,946 | 7,004 | 140,718 | 0.009899 | [47510679594](https://github.com/kalharbi11/wirescape-lab/actions/runs/47510679594) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436745107) |
| 05:52:31 | A | O | batch | — | — | ok | 119710 | 36 | 67,171 | 10,135 | 991,833 | 0.938579 | [47510677818](https://github.com/kalharbi11/wirescape-lab/actions/runs/47510677818) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436765589) |
| 05:53:00 | F | O | red | 1463 MIX-4 gate | 1494 | no_commit | 16191 | 12 | 13,283 | 1,555 | 138,021 | 0.165016 | [47511376862](https://github.com/kalharbi11/wirescape-lab/actions/runs/47511376862) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436771435) |
| 05:54:26 | F | S | red | 1466 MIX-7 envelope follower | 1493 | no_commit | 102443 | 12 | 11,997 | 1,871 | 140,918 | 0.080814 | [47511373101](https://github.com/kalharbi11/wirescape-lab/actions/runs/47511373101) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7436789038) |
| 06:24:05 | R | S | dispatch | — | — | ok | 19784 | 12 | 21,176 | 2,336 | 162,509 | 0.124339 | [47511691305](https://github.com/kalharbi11/wirescape-lab/actions/runs/47511691305) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437151831) |
| 06:30:32 | L | O | item | — | — | ok | 66255 | 30 | 54,775 | 6,383 | 679,828 | 0.701946 | [47511831453](https://github.com/kalharbi11/wirescape-lab/actions/runs/47511831453) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437232750) |
| 06:37:30 | V | O | waited | — | — | ok | 12898 | 8 | 13,561 | 1,143 | 86,206 | 0.148621 | [47514704661](https://github.com/kalharbi11/wirescape-lab/actions/runs/47514704661) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437319799) |
| 07:08:40 | L | O | item | — | — | ok | 121730 | 36 | 70,094 | 12,957 | 963,941 | 1.012824 | [47517065130](https://github.com/kalharbi11/wirescape-lab/actions/runs/47517065130) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437714774) |
| 07:09:25 | W | H | cadence | — | — | ok | 31306 | 10 | 23,825 | 6,435 | 138,717 | 0.009371 | [47517066759](https://github.com/kalharbi11/wirescape-lab/actions/runs/47517066759) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437724385) |
| 07:11:57 | R | S | waited | — | — | ok | 33179 | 20 | 35,834 | 4,136 | 327,313 | 0.217467 | [47517742028](https://github.com/kalharbi11/wirescape-lab/actions/runs/47517742028) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437757052) |
| 07:12:34 | A | O | full-review | — | — | ok | 165281 | 66 | 64,568 | 16,140 | 1,847,851 | 1.209178 | [47517740462](https://github.com/kalharbi11/wirescape-lab/actions/runs/47517740462) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437765920) |
| 07:13:37 | L | O | item | — | — | ok | 62198 | 32 | 42,821 | 5,861 | 650,452 | 0.590006 | [47518192910](https://github.com/kalharbi11/wirescape-lab/actions/runs/47518192910) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437780478) |
| 07:14:42 | F | S | review | 1467 MIX-8 mix filter | 1496 | fix_pushed | 138226 | 28 | 31,575 | 14,106 | 480,018 | 0.315418 | [47518190936](https://github.com/kalharbi11/wirescape-lab/actions/runs/47518190936) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437795000) |
| 07:17:05 | B | H | build | 1506 M1-STUB | 1508 | pr_opened | 23406 | 14 | 22,303 | 4,956 | 214,895 | 0.009089 | [47518586335](https://github.com/kalharbi11/wirescape-lab/actions/runs/47518586335) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437825438) |
| 07:26:44 | L | O | item | — | — | ok | 42219 | 22 | 27,500 | 4,203 | 371,830 | 0.378514 | [47518743380](https://github.com/kalharbi11/wirescape-lab/actions/runs/47518743380) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7437952846) |
| 07:44:08 | L | O | item | — | — | ok | 87209 | 34 | 46,387 | 8,575 | 737,669 | 0.690266 | [47519901971](https://github.com/kalharbi11/wirescape-lab/actions/runs/47519901971) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438176893) |
| 07:47:44 | R | S | waited | — | — | ok | 43800 | 30 | 41,648 | 4,829 | 629,452 | 0.277887 | [47520999535](https://github.com/kalharbi11/wirescape-lab/actions/runs/47520999535) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438222656) |
| 07:49:39 | L | S | item | — | — | ok | 15962 | 12 | 18,963 | 1,567 | 158,680 | 0.107414 | [47521416641](https://github.com/kalharbi11/wirescape-lab/actions/runs/47521416641) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438247619) |
| 07:50:58 | A | O | batch | — | — | ok | 71995 | 28 | 64,920 | 7,426 | 769,710 | 0.821934 | [47521420078](https://github.com/kalharbi11/wirescape-lab/actions/runs/47521420078) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438264459) |
| 07:59:18 | L | O | item | — | — | ok | 36849 | 16 | 43,149 | 3,757 | 290,702 | 0.478536 | [47522068330](https://github.com/kalharbi11/wirescape-lab/actions/runs/47522068330) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438372120) |
| 08:09:02 | W | H | cadence | — | — | ok | 31838 | 10 | 22,121 | 7,039 | 142,185 | 0.009367 | [47522789469](https://github.com/kalharbi11/wirescape-lab/actions/runs/47522789469) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438505859) |
| 08:11:19 | L | O | item | — | — | ok | 37586 | 22 | 30,638 | 3,620 | 374,881 | 0.392568 | [47523056897](https://github.com/kalharbi11/wirescape-lab/actions/runs/47523056897) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438536011) |
| 08:28:48 | L | O | item | — | — | ok | 60470 | 28 | 48,523 | 6,000 | 599,663 | 0.628229 | [47524912741](https://github.com/kalharbi11/wirescape-lab/actions/runs/47524912741) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438773378) |
| 08:35:31 | L | O | item | — | — | ok | 53716 | 26 | 49,386 | 5,314 | 623,382 | 0.626148 | [47525504283](https://github.com/kalharbi11/wirescape-lab/actions/runs/47525504283) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438865376) |
| 08:43:33 | L | O | item | — | — | ok | 37924 | 18 | 40,136 | 3,902 | 339,138 | 0.467028 | [47526259019](https://github.com/kalharbi11/wirescape-lab/actions/runs/47526259019) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7438980600) |
| 08:53:49 | L | O | item | — | — | ok | 38318 | 22 | 30,224 | 3,928 | 367,348 | 0.393910 | [47527265928](https://github.com/kalharbi11/wirescape-lab/actions/runs/47527265928) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439122347) |
| 09:05:41 | W | H | cadence | — | — | ok | 27969 | 8 | 20,529 | 5,751 | 104,872 | 0.008031 | [47528313989](https://github.com/kalharbi11/wirescape-lab/actions/runs/47528313989) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439284023) |
| 09:33:50 | A | O | waited | — | — | ok | 58556 | 24 | 32,908 | 5,949 | 441,186 | 0.470577 | [47530935130](https://github.com/kalharbi11/wirescape-lab/actions/runs/47530935130) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439673394) |
| 09:37:14 | L | O | item | — | — | ok | 30811 | 14 | 27,264 | 3,080 | 209,352 | 0.321638 | [47531309441](https://github.com/kalharbi11/wirescape-lab/actions/runs/47531309441) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439720121) |
| 09:43:17 | L | O | item | — | — | ok | 39135 | 16 | 26,405 | 3,861 | 250,767 | 0.338677 | [47531881162](https://github.com/kalharbi11/wirescape-lab/actions/runs/47531881162) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7439806448) |
| 10:07:13 | W | H | cadence | — | — | ok | 29143 | 6 | 22,973 | 6,689 | 66,051 | 0.008600 | [47534081712](https://github.com/kalharbi11/wirescape-lab/actions/runs/47534081712) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7440142757) |
| 10:09:08 | A | O | full-review | — | — | ok | 103814 | 38 | 41,801 | 10,605 | 797,972 | 0.706254 | [47534168745](https://github.com/kalharbi11/wirescape-lab/actions/runs/47534168745) | [L](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7440170435) |

## Appendix B — Reproduction

Retrieve all #856 comments; parse fenced JSON; include `2026-12-05T06:05:00Z <= t < 2026-12-05T15:43:00Z`. For `kind=tick` count each `ops[].op`; for `kind=manual` keep null-usage records; for all others sum token fields and `cost_usd` by role/model/outcome and count unique `event_id`. Join #855 reports by `actions/runs/<run>` ID. Direct MIX builders = task IDs 1459–1468; DSP only 1460–1468; direct MIX fixers = 1460–1468 (including the 1465 `error` with null PR). Pull default-branch commits with `created_at` in the same UTC window and verify the PR number in each subject. EST = UTC − 5 h. Lead gap check: chronological Tick `dispatch` `t` where `role=lead`; do not join dispatch to completion by nearest time except where no overlap is shown (§8.3). Totals: 148 Tick, 102 hosted, 5 manual; 5,706 / 4,185,032 / 1,085,771 / 66,653,974 tokens; API eq. $38.616775 (unrounded).

## Appendix C — Pinned source behavior (as of final MIX commit `e448293`)

Pinned URLs reflect end-of-window code; TICK-EV and REVIEW-PREC changed behaviors during the window, so this is not a time-resolved replay. No source was changed.

| Observed implementation | Pinned evidence | Scope / caveat (v1) |
| --- | --- | --- |
| Lead base Sonnet, escalation Opus, opus_after 2; min gap 10 min; lock 90 min; max failed launches 2 | [config.json:8](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/config.json#L8) | No explicit Lead daily cap in this config. |
| Lead completion updates last_run_at and clears dispatched_at | [tick.py:814–823](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/tick.py#L814-L823) | A later dispatch is preserved; otherwise sent timestamp is erased. |
| Ordinary lead_wake checks min gap only if dispatched_at is set; fresh keys or escalation required | [tick.py:2140–2177](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/tick.py#L2140-L2177) | After completion clears timestamp, no persistent ordinary cooldown check in this function. |
| Explicit serve_lead checks online + lock / in-flight, dispatches reason=dispatch | [tick.py:1823–1838](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/tick.py#L1823-L1838) | Ordinary min-gap check is absent on this path. |
| Lead item scan excludes needs/architect from needs/lead but no explicit needs/owner exclusion in this scanner | [tick.py:2029–2040](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/tick.py#L2029-L2040) | Other rules may route or exclude owners elsewhere; no owner-held wake proven by this alone. |
| Lead model chosen over full packed items including recovery, not only fresh keys | [tick.py:2113–2138](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/tick.py#L2113-L2138) | Per-run causal reason for escalation requires replay / snapshot. |
| Architect ordinary wake considers batch 2, waited 45 min, starved, missed, daily / queue conditions; cap 24 | [tick.py:2188–2227](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/tick.py#L2188-L2227) [config.json:122–130](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/config.json#L122-L130) | Separate urgent/full-review modes. Full-review every 180 min, max 8/day in config. |
| Role pack excludes ordinary needs/lead from Architect if Lead live; Lead skips dual-labelled items | [architect_pack.py:50–83](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/architect_pack.py#L50-L83) | Observed dual-label stall in A263/A265 reports. |
| Architect covers Lead work only when Lead off, launch failure or starved | [ARCHITECT.md:7–10](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/docs/roles/ARCHITECT.md#L7-L10) [ARCHITECT.md:36–39](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/docs/roles/ARCHITECT.md#L36-L39) | Cloud session capabilities differ from hosted pack; role wording and actual permission gates are not identical. |
| Lead duty queue under 18 ready/queued, approved-plan tasks only; queue_exhausted when plan empty | [LEAD.md:47–55](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/docs/roles/LEAD.md#L47-L55) | Queue replenishment was not an independent trigger in lead_wake. Owner question #1473 remained open. |
| Workflow reviewer Haiku with Sonnet escalation; cadence stable 120m/degraded 60m/critical 30m | [config.json:19–22](https://github.com/kalharbi11/wirescape-lab/blob/e448293f314758d5623f147b24d11b8f10903a77/tools/lab/config.json#L19-L22) | Min gap 20m; report and cadence are distinct. |

Signed: data/workflow analyst (Claude), 2026-12-05
