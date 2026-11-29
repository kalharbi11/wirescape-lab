<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Trial A1 report

Data: `facts/workflow/trial-a1/` (collected 2026-11-29T19:53:50Z from `8659a04`; `README.md` line 3).
Citations: **[S]** `summary.md` section, **[T]** `tasks.json` task key, **[L n]** line n of `ledger.jsonl`;
"derived" = sum or ratio of cited fields. Tokens only; no dollar figures.
Ledger: 203 lines, 157 tick, 38 job, 8 architect/reviewer; 46 jobs ([S] Totals). #897 and #871 (this report)
were dispatched at [L 202], [L 203] and have no job line yet.

## 1. What ran
18 tasks in [T]: 17 merged PRs and #870 (closed, no PR). 46 jobs: 32 builder, 6 fixer, 6 Architect,
2 reviewer ([S] Per role); engine is `claude` on all 46 job lines (derived from [L] `engine`).

Minutes from first ready (derived from [T] `ready`, `claims`, `prs.*.opened`, `verdicts`, `merged`): claim / PR open / first green after open / first green to merge / ready to merge. Heads / branch updates from [T] `verdicts`, `branch_updates`. Tokens: [S] Per task.

| Task | PR | Tier | Merge | Att | Fix | Tokens | Minutes: claim/open/green/to merge/total | Heads/upd |
|---|---|---|---|---|---|---|---|---|
| #860 | 880 | standard | lead | 3 | 0 | 1,047,852 | 2/36/17/54/107 | 4/3 |
| #861 | 881 | light | lead | 3 | 0 | 695,644 | 2/36/10/0/46 | 1/0 |
| #862 | 887 | standard | lead | 3 | 2 | 1,934,102 | 2/48/566/55/669 | 4/2 |
| #863 | 882 | standard | lead | 2 | 0 | 875,150 | 2/37/14/64/115 | 2/1 |
| #864 | 883 | standard | architect | 2 | 0 | 1,734,929 | 4/41/10/73/125 | 2/1 |
| #865 | 889 | standard | architect | 2 | 1 | 1,316,511 | 5/64/33/99/197 | 4/2 |
| #866 | 884 | standard | lead | 2 | 0 | 1,069,597 | 5/43/7/84/134 | 2/1 |
| #867 | 885 | standard | lead | 2 | 0 | 856,149 | 6/45/5/4/55 | 2/1 |
| #868 | 886 | standard | lead | 2 | 1 | 2,014,300 | 8/47/30/66/143 | 3/1 |
| #869 | 888 | heavy | architect | 2 | 1 | 2,729,121 | 9/54/9/99/162 | 4/2 |
| #870 | none | light | lead | 2 | 0 | 177,049 | not merged | none |
| #890 | 893 | standard | lead | 1 | 1 | 1,010,619 | 0/8/64/169/241 | 6/4 |
| #891 | 914 | standard | lead | 1 | 0 | 1,352,210 | 7/25/9/8/42 | 2/1 |
| #896 | 907 | standard | lead | 1 | 0 | 478,591 | 61/69/16/0/86 | 1/0 |
| #902 | 910 | standard | lead | 1 | 0 | 861,027 | 27/38/17/88/143 | 2/1 |
| #903 | 913 | standard | lead | 1 | 0 | 2,359,545 | 7/18/17/42/78 | 3/2 |
| #904 | 906 | standard | architect | 1 | 0 | 294,332 | 0/4/10/111/125 | 2/1 |
| #908 | 911 | standard | lead | 1 | 0 | 503,363 | 0/7/7/1/15 | 1/0 |

Tier changes between attempts: #860 and #862 ran sonnet, opus, sonnet ([L 11], [L 26], [L 31]; [L 10], [L 24], [L 46]);
#861 haiku, sonnet, haiku ([L 8], [L 23], [L 32]). Merge classes of the 17 merged: 13 lead, 4 architect ([S] Per task).

## 2. Acceptance test (0027 section 12)
| Line | Limit | Result | Verdict |
|---|---|---|---|
| Average tokens per merged PR, all in | 10M | 1,682,484 = 28,602,225 / 17 (derived: [S] Totals, [S] Averages "Averages per merged PR (17)"). Task jobs only: 1,243,120 ([S] Averages) | Met |
| Largest context of any job | 250K | 130,634, builder #864 ([S] "Largest peak context"; [L 21]) | Met |
| Model turns caused by a CI event | 0 | 4 fixer jobs have `reason: red` ([L 60], [L 71], [L 72], [L 89]), 38 turns (16+6+4+12), each dispatched after a failing `lab/verdict` ([L 55], [L 65], [L 66], [L 85]). No ledger field says whether a red verdict counts as a "CI event" | Not met on the literal reading; the design reading is the Architect's to rule |
| Anything started by hand | 0 | All 203 ledger lines are authored by `wirescape-agent[bot]` (derived from `_author`). The ledger has no field for who started a run, and the time the pause label came off is not in the data | Not shown either way |

0027 section 13 also names fixers averaging more than one round per PR: 6 rounds over 17 PRs = 0.35 ([T] `fix_rounds`
sum: 862:2, 865:1, 868:1, 869:1, 890:1). A Codex lead acting from the board alone: not in the data.

## 3. Usage (tokens only)
New = input + output + cache write. Total = new + cache read. Source: [L] job and architect lines, summed; they equal [S] Totals, Per role, Per model.

| Role | Jobs | Total | New | Cache read | Output |
|---|---|---|---|---|---|
| builder | 32 | 19,234,382 | 1,833,441 | 17,400,941 | 396,707 |
| fixer | 6 | 2,075,709 | 202,433 | 1,873,276 | 24,680 |
| Architect | 6 | 6,338,085 | 412,247 | 5,925,838 | 66,768 |
| reviewer | 2 | 954,049 | 152,899 | 801,150 | 18,858 |
| probe | 0 | not in the data | | | |
| **all** | 46 | 28,602,225 | 2,601,020 | 26,001,205 | 507,013 |

| Model (`by_model`) | Total | New | Cache read | Output |
|---|---|---|---|---|
| claude-opus-5-5 | 10,659,253 | 966,603 | 9,692,650 | 212,582 |
| claude-sonnet-5-5 | 17,161,784 | 1,476,158 | 15,685,626 | 271,984 |
| claude-haiku-5-5 | 781,188 | 158,259 | 622,929 | 22,447 |

Cache reads are 90.9% of all tokens (26,001,205 / 28,602,225, derived).

## 4. Time from ready to merged
Ready is the first `status/ready` ([T] `ready[0]`), so it includes failed attempts (#860-#862 readied 3 times,
#863 twice). In all 17 PRs the merge came at the last green verdict, 0 minutes after it (derived from [T] `verdicts`).Where it went:
- **Queue:** 0-9 minutes for 15 of 17 first claims; 61m for #896 and 27m for #902 ([T] `claims`, `ready`).
- **Build:** for #860-#869 the first two attempts ended `no_commit` ([L 8]-[L 27]); the PR opened at the third
  claim (#860-#862) or second (#863-#869), 36-64 minutes after ready (table).
- **CI:** Lab CI ran 36-832 s per run ([T] `ci_runs`); hosted timings are diagnostics ([README] line 7).
- **Branch updates:** 23 (tick `update_branch` ops = [T] `branch_updates`); each new head
  restarts verdicts. First green to merge: 54-169 min on 7 lead PRs (#860, #862, #863, #866, #868, #890, #902), 73-111 min on
  the 4 architect PRs; the data does not split it between updates and waiting.
- **Review wait:** approvals at 09:44:34Z (#864), 10:50:23Z (#865), 10:50:26Z (#869), 12:27:56Z (#904) ([T] `approvals`),
  at Architect batch runs ([L 62], [L 102], [L 140]).
- **#862 tail:** first verdict failed 09:49:21Z, `needs/lead` was added six times ([L 73], [L 104], [L 114],
  [L 121], [L 125], [L 141]), and `fix-round/2` was added at 18:17 ([L 189]); merged 19:44:37Z ([T] 862).

## 5. Fixer rounds, failed attempts, limits, Architect and reviewer runs
- **Fixer jobs:** 6: red on #868, #862, #865, #890; review on #869 and #862 ([L 60], [L 71], [L 72], [L 89], [L 67], [L 190]).
  Outcomes: 5 `fix_pushed`, 1 `unrelated` (#862, [L 71]) ([S] outcomes derived from `outcome`).
- **Failed attempts:** 15 builder jobs ended `no_commit` (derived): 13 on #860-#869 ([L 8]-[L 27]) and 2 on #870
  ([L 91], [L 98]); the reason is not in the data. #870 was set `status/blocked` plus `needs/lead` at [L 105], is
  closed with no PR ([T] 870), and why it closed is not in the data.
- **Out-of-path stops:** no job outcome of that kind (outcomes: 17 `pr_opened`, 15 `no_commit`, 5 `fix_pushed`,
  1 `unrelated`; derived). The `no_commit` reasons are not recorded.
- **Limits hit:** none ([S] "Jobs that hit a limit" is empty; `limit.hit` is false on all 46 job lines). The 94 rate-limit events
  all have status `allowed`; five-hour utilization 0.01-0.37, seven-day 0.31-0.35 (derived from `rate_limit_events`).
- **Architect and reviewer runs** ([S] table; actions from [L]):

| Line | Role | Reason | Turns | Tokens | Actions |
|---|---|---|---|---|---|
| L4 | architect | starved | 22 | 498,639 | docs PR #876, 3 actions |
| L6 | reviewer | batch | 28 | 590,559 | 3 comments, 3 labels, 2 issues |
| L62 | architect | batch | 26 | 2,083,631 | docs PR #892, 1 approval, 1 change request |
| L93 | reviewer | waited | 9 | 363,490 | 1 comment, 1 label, 1 issue |
| L102 | architect | batch | 30 | 1,986,625 | docs PR #898, 2 approvals, 1 change request |
| L113 | architect | starved | 12 | 553,695 | docs PR #900, 4 actions |
| L140 | architect | batch | 19 | 942,287 | docs PR #909, 1 approval |
| L155 | architect | starved | 8 | 273,208 | docs PR #912, no actions |

## 6. Comparison with the 2026-11-28 Claude trial
Given numbers (source file unreadable here): 25.9M cache-read tokens per merged PR; 21 PRs in 6.3 h.
- **Measures:** the Claude-trial figure is cache-read tokens per merged PR; which jobs it counts is not in what I was
  given. Trial A1 all-in: 26,001,205 cache-read / 17 merged = **1,529,483** per PR ([S] Totals, derived; includes
  Architect and reviewer jobs). Attributed to the 17 merged tasks only: 1,125,471 ([T] `tokens.cache_read` summed over
  merged tasks, derived). Cache read against cache read, all-in: 25.9M / 1.53M = 16.9 times (derived).
- **Output:** 507,013 output tokens, 29,824 per merged PR ([S] Totals, derived); the Claude-trial output is not given.
- **Speed:** 16 PRs merged within 6h30m50s of the first ready (08:35:06Z to 15:05:56Z, #903; [T]); the 17th (#862)
  at 19:44:37Z, 11h09m31s after (derived). Claude trial: 21 PRs in 6.3 h. The Claude trial's task set is not in the data.

## 7. The five largest wastes (tokens, no merged change or not on one PR)
1. **No-commit builders:** 15 jobs, 6,324,931 tokens (22.1%), of which 5,457,172 cache read (derived from [L 8]-[L 27],
   [L 91], [L 98]). Largest: #869 [L 27] 1,054,615 and #864 [L 21] 1,080,155 tokens.
2. **Architect batch runs:** [L 62] 2,083,631 and [L 102] 1,986,625 = 4,070,256 (14.2%), 1.98M-2.08M each, against
   0.27M-0.55M for the three `starved` runs ([S] Architect and reviewer runs). All Architect and reviewer runs together
   are 7,292,134 (25.5%; [S] Per role), not attributed to a task.
3. **Largest single job:** #903 builder [L 168], 2,359,545 tokens, 35 turns, 2,246,829 cache read, peak context
   105,035; it merged ([T] 903). Whether the turns were needed is not in the data.
4. **Fixer jobs:** 6 jobs, 2,075,709 (7.3%) ([S] Per role). One produced no commit ([L 71], 168,522 tokens, `unrelated`).
   #862 alone used 417,255 in two fixers ([L 71], [L 190]).
5. **Reviewer runs:** 2 jobs, 954,049 (3.3%) ([S] Per role): [L 6] 590,559 and [L 93] 363,490 (actions in section 5).

## 8. What the data cannot show
- Cloud Architect sessions, owner sessions and the planner runs: only runs through the ledger have token lines.
- Codex usage: all 46 job lines are `claude`; none from Codex ([L] `engine`). A Codex worker's usage is not reported.
- How the plan meter weighs cache reads against new tokens: the ledger carries `rate_limit_events` (seven-day
  utilization 0.31 to 0.35) but no conversion; the effect of 26.0M cache-read tokens on it cannot be derived.
- Why 15 builder jobs ended with no commit, why #870 closed with no PR, and what stopped #862 for about eight hours.
- Who started each run, when the pause label came off, and whether any CI event woke a model beyond the `red` fixers.
- The split of first green to merge; Tick `merge` ops (22) exceed merged PRs (17), reason not in the data (derived).
- Probe usage: no probe job line exists ("not in the data"). #871 and #897: after the collection point.

## Questions for the Architect
1. Does a fixer started by a red `lab/verdict` count as "a model turn caused by a CI event" in 0027 section 12?
2. What counts as "started by hand": any person's `workflow_dispatch`, or non-Tick starts after the pause label?
3. Is the all-in average (1,682,484) or the task-attributed average (1,243,120) the one the acceptance line means?
4. Why did 15 builder jobs end `no_commit`, and should the ledger record a reason?
5. Which cache-read figure from the 2026-11-28 review is comparable to 1,529,483 per PR?
6. Does #870's closure with no PR count as a failed task? Should the 6 `needs/lead` labels and ~8-hour gap on #887 be a defect?
7. Should ledger lines record who or what dispatched each run, so the "by hand" line can be checked?

Signed: builder (task #871), 2026-11-29
