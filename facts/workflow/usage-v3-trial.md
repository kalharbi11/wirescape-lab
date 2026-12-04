<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Usage facts for the v3 first-release trial (0036 US-2)

Facts only: numbers, sources and method. No recommendation.

## Sources
- Ledger: `facts/workflow/run-data/ledger.jsonl` (exported by `tools/lab/collect.py`), 1490 lines; **last line time 2026-12-03T11:58:46Z**.
- Lab commit: `5ab5006c67d20b911cba45dd1a447fa6fd94e9ba`.
- Window: from the `v3` boundary `2026-12-03T04:52:26Z` (`tools/lab/config.json` `usage_checkpoints`) to this job's start `2026-12-03T12:08:29Z`.
- Tables: `tools/report/usage_study.py` (US-1). Fit: `tools/report/usage_fit.py` (US-2). Prices and ratios: facts/workflow/usage-cost-model-2026-12-03.md section 2.
- Regenerate: `python tools/report/usage_fit.py --ledger facts/workflow/run-data/ledger.jsonl --since 2026-12-03T04:52:26Z --until 2026-12-03T12:08:29Z --tasks 976=2026-12-03T06:13:02Z,1124=2026-12-03T05:35:25Z,1311=2026-12-03T05:29:42Z,1310=2026-12-03T05:33:41Z,1258=2026-12-03T11:53:51Z --other 1321=2026-12-03T06:54:08Z,1329=2026-12-03T08:44:35Z --note 'Rows: the First release table rows merged by the end of the window (merge times from facts/workflow/run-data/tasks.json). Not merged: #1040 (PR #1325 open), #1041 and #1042 (not started). The #1258 builder job ran before the boundary (PR #1280 opened 02:19Z), so only its fixer job is in the window. #1231 (PR #1163, the v3 activation, merged at the boundary instant) is not a trial task.' --out facts/workflow/usage-v3-trial.md`.

## Method
- Meter readings are the `unifiedWindows` utilizations of each job line's `rate_limit_events`, stamped with the line's `t` (the ledger has no per-event clock). An interval is two consecutive readings of one window with the same `resetsAt`; a run belongs to the interval its start falls in (US-1 conventions).
- Fit: non-negative least squares (Lawson-Hanson) of Δ`five_hour` in points (Δ×100) on tokens per million, one column per token type per model family; a column non-zero in fewer than 5 used intervals is merged into its family's `total`. Excluded: other window, `outside`, crossing a reset, an unknown (`null`) token figure or unknown model with tokens. Fewer than 30 used intervals: `insufficient`, no weights.
- Spread: one refit per used interval with that interval left out; min, max and jackknife standard error. A price ratio is inside the spread when it lies between the min and max of the fitted ratio over the refits.
- Per task: jobs are ledger lines whose `issue` is the task, inside the window. Meter points = Σ over its jobs of (Δ×100 of the five-hour interval the job started in) / (runs that started in that interval). Review, Lead and Architect lines carry no `issue` and are not attributed to tasks.
- Of 32 five-hour intervals, 6 have Δ<0 (readings are ordered by line time, not event time, and the meter is account-wide); they are kept in the fit as observed.

## Meter coverage (what the intervals see)

Within one `resetsAt` the window's utilization is not expected to fall; a line's own readings (first and last `five_hour` of one run) share the line's `t`, so the rise between them forms no interval (US-1: two readings at the same instant form no interval).

| window | resetsAt | first | last | net_rise | sum_interval_delta | sum_within_line_rise | intervals | negative_intervals |
|---|---|---|---|---|---|---|---|---|
| five_hour | 1796289600 | 0.05 | 0.26 | 0.21 | -0.01 | 0.22 | 32 | 6 |
| seven_day | 1796630400 | 0.35 | 0.38 | 0.03 | -0.01 | 0.04 | 32 | 2 |

## Fit of Δ`five_hour` on token types per model family

- Status: **ok**.
- Intervals used: **30**; excluded: other_window 32, unknown_tokens 2.
- Columns: `opus:output`, `opus:cache_write`, `opus:cache_read`, `opus:input`, `sonnet:output`, `sonnet:cache_write`, `sonnet:cache_read`, `sonnet:input`; merged into family totals: none.
- Units: meter points (% of the five-hour window) per million tokens.

- Residual: RSS 12.5 points², RMS 0.6454 points per interval; total sum of squares about the mean 12.97; Σ observed Δ -1 points, Σ fitted 3.049 points.

| column | non-zero intervals | weight | LOO min | LOO max | jackknife SE |
|---|---|---|---|---|---|
| `opus:output` | 13 | 0 | 0 | 0 | 0 |
| `opus:cache_write` | 13 | 2.171 | 1.226 | 3.022 | 1.834 |
| `opus:cache_read` | 13 | 0 | 0 | 0 | 0 |
| `opus:input` | 13 | 0 | 0 | 0 | 0 |
| `sonnet:output` | 14 | 0 | 0 | 0 | 0 |
| `sonnet:cache_write` | 14 | 4.956 | 2.147 | 6.432 | 4.287 |
| `sonnet:cache_read` | 14 | 0 | 0 | 0 | 0 |
| `sonnet:input` | 14 | 0 | 0 | 0 | 0 |

## Fitted weight ratios against the price ratios (facts file §2)

`null` = not identified (a column merged or absent, a zero denominator weight, or no fit). `inf` = numerator weight > 0 over a zero denominator.

| ratio | price ratio | fitted | LOO min | LOO max | refits undefined | price inside spread |
|---|---|---|---|---|---|---|
| output vs cache read (`fable:output` / `fable:cache_read`) | 200 | null | null | null | null | null |
| output vs cache read (`opus:output` / `opus:cache_read`) | 100 | null | null | null | 30 | null |
| output vs cache read (`sonnet:output` / `sonnet:cache_read`) | 100 | null | null | null | 30 | null |
| output vs cache read (`haiku:output` / `haiku:cache_read`) | 50 | null | null | null | null | null |
| 1h write vs cache read (`fable:cache_write` / `fable:cache_read`) | 80 | null | null | null | null | null |
| 5m write vs cache read (`fable:cache_write` / `fable:cache_read`) | 50 | null | null | null | null | null |
| 1h write vs cache read (`opus:cache_write` / `opus:cache_read`) | 40 | inf | inf | inf | 0 | no |
| 5m write vs cache read (`opus:cache_write` / `opus:cache_read`) | 25 | inf | inf | inf | 0 | no |
| 1h write vs cache read (`sonnet:cache_write` / `sonnet:cache_read`) | 40 | inf | inf | inf | 0 | no |
| 5m write vs cache read (`sonnet:cache_write` / `sonnet:cache_read`) | 25 | inf | inf | inf | 0 | no |
| output: fable vs sonnet (`fable:output` / `sonnet:output`) | 4 | null | null | null | null | null |
| output: opus vs sonnet (`opus:output` / `sonnet:output`) | 2 | null | null | null | 30 | null |
| output: sonnet vs haiku (`sonnet:output` / `haiku:output`) | 20 | null | null | null | null | null |
| writes: fable vs sonnet (`fable:cache_write` / `sonnet:cache_write`) | 4 | null | null | null | null | null |
| writes: opus vs sonnet (`opus:cache_write` / `sonnet:cache_write`) | 2 | 0.4381 | 0.2347 | 0.8131 | 0 | no |
| writes: sonnet vs haiku (`sonnet:cache_write` / `haiku:cache_write`) | 20 | null | null | null | null | null |
| reads: fable vs sonnet (`fable:cache_read` / `sonnet:cache_read`) | 2 | null | null | null | null | null |
| reads: opus vs sonnet (`opus:cache_read` / `sonnet:cache_read`) | 2 | null | null | null | 30 | null |
| reads: sonnet vs haiku (`sonnet:cache_read` / `haiku:cache_read`) | 10 | null | null | null | null | null |

## Per merged trial task (V3_ACCEPTANCE "First release" table)

Rows: the First release table rows merged by the end of the window (merge times from facts/workflow/run-data/tasks.json). Not merged: #1040 (PR #1325 open), #1041 and #1042 (not started). The #1258 builder job ran before the boundary (PR #1280 opened 02:19Z), so only its fixer job is in the window. #1231 (PR #1163, the v3 activation, merged at the boundary instant) is not a trial task.

| task | merged | jobs | roles | input | output | cache_write | cache_read | cost_usd | meter_points | jobs_without_interval |
|---|---|---|---|---|---|---|---|---|---|---|
| #976 | 2026-12-03T06:13:02Z | 2 | builder, fixer | 58 | 8475 | 47677 | 903532 | 0.3659 | 0 | 1 |
| #1124 | 2026-12-03T05:35:25Z | 1 | builder | 28 | 22956 | 74116 | 741362 | 0.6002 | null | 1 |
| #1311 | 2026-12-03T05:29:42Z | 1 | builder | 10 | 5280 | 20509 | 133644 | 0.1482 | null | 1 |
| #1310 | 2026-12-03T05:33:41Z | 1 | builder | 22 | 16668 | 42555 | 454159 | 0.3824 | null | 1 |
| #1258 | 2026-12-03T11:53:51Z | 1 | fixer | 12 | 1086 | 12627 | 145058 | 0.0759 | -1 | 0 |

Merged in the window but not rows of the First release table (for completeness):

| task | merged | jobs | roles | input | output | cache_write | cache_read | cost_usd | meter_points | jobs_without_interval |
|---|---|---|---|---|---|---|---|---|---|---|
| #1321 | 2026-12-03T06:54:08Z | 3 | builder, fixer | 44 | 18563 | 71663 | 686947 | 0.755 | 0.5 | 0 |
| #1329 | 2026-12-03T08:44:35Z | 3 | builder, fixer | 50 | 14496 | 65127 | 763028 | 0.6317 | 1 | 0 |

## Outside use (0036 G2)

- `five_hour`: 0 `outside` intervals of 32; summed Δ null.
- `seven_day`: 0 `outside` intervals of 32; summed Δ null.
- The last meter reading in the window is at 2026-12-03T08:43:41Z. Use after it, up to 2026-12-03T12:08:29Z, is not observed by the ledger (no reading), so it is neither lab nor outside here.

## Runs (US-1)

| time | role | issue | model | tier | input | output | cache_write | cache_read | cost_usd | repriced_usd | num_turns | peak_context | subagents | five_hour_first | five_hour_last | seven_day_first | seven_day_last |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 2026-12-03T05:17:59Z | architect | 1163 | claude-opus-5-5 | null | null | null | null | null | null | null | null | null | null | null | null | null | null |
| 2026-12-03T05:18:13Z | builder | 1124 | claude-sonnet-5-5 | standard | 28 | 22956 | 74116 | 741362 | 0.600216 | 0.489042 | 18 | 87517 | 0 | 0.04 | 0.06 | 0.35 | 0.36 |
| 2026-12-03T05:18:38Z | builder | 976 | claude-sonnet-5-5 | standard | 22 | 4327 | 21967 | 328861 | 0.164068 | 0.131118 | 12 | 36903 | 0 | 0.05 | 0.07 | 0.35 | 0.36 |
| 2026-12-03T05:18:40Z | builder | 1311 | claude-sonnet-5-5 | standard | 10 | 5280 | 20509 | 133644 | 0.14822 | 0.117457 | 9 | 35445 | 0 | 0.05 | 0.05 | 0.35 | 0.35 |
| 2026-12-03T05:19:10Z | builder | 1310 | claude-sonnet-5-5 | standard | 22 | 16668 | 42555 | 454159 | 0.38236 | 0.318527 | 13 | 57491 | 0 | 0.05 | 0.07 | 0.35 | 0.36 |
| 2026-12-03T05:20:30Z | fixer | 1258 | claude-sonnet-5-5 | standard | 12 | 1086 | 12627 | 145058 | 0.0758978 | 0.056957 | 7 | 27563 | 0 | 0.06 | 0.06 | 0.36 | 0.36 |
| 2026-12-03T05:30:08Z | architect | null | claude-opus-5-5 | null | 32 | 6965 | 40237 | 625770 | 0.586478 | 0.465767 | 18 | 53638 | 0 | 0.07 | 0.07 | 0.36 | 0.36 |
| 2026-12-03T05:30:24Z | fixer | 976 | claude-sonnet-5-5 | standard | 36 | 4148 | 25710 | 574671 | 0.201859 | 0.163294 | 19 | 40646 | 0 | 0.07 | 0.09 | 0.36 | 0.36 |
| 2026-12-03T05:33:23Z | review | null | claude-sonnet-5-5 | null | 14 | 3529 | 24663 | 197835 | 0.153754 | 0.116759 | 8 | 39599 | 0 | 0.08 | 0.08 | 0.36 | 0.36 |
| 2026-12-03T05:35:49Z | design-reviewer | 1271 | claude-opus-5-5 | null | null | null | null | null | null | null | null | null | null | null | null | null | null |
| 2026-12-03T05:46:30Z | architect | null | claude-opus-5-5 | null | null | null | null | null | null | null | null | null | null | null | null | null | null |
| 2026-12-03T05:49:03Z | builder | 1321 | claude-sonnet-5-5 | standard | 14 | 9346 | 34896 | 251735 | 0.258246 | 0.205901 | 10 | 49832 | 0 | 0.1 | 0.11 | 0.36 | 0.36 |
| 2026-12-03T06:10:09Z | review | null | claude-sonnet-5-5 | null | 16 | 3621 | 32782 | 246926 | 0.192063 | 0.14289 | 9 | 47718 | 0 | 0.11 | 0.11 | 0.36 | 0.36 |
| 2026-12-03T06:11:35Z | lead | null | claude-sonnet-5-5 | null | 12 | 2512 | 21236 | 163318 | 0.12642 | 0.094566 | 7 | 36172 | 0 | 0.11 | 0.11 | 0.36 | 0.36 |
| 2026-12-03T06:23:23Z | builder | 1040 | claude-sonnet-5-5 | standard | 8 | 1571 | 15553 | 93568 | 0.0872948 | 0.063965 | 5 | 30489 | 0 | 0.11 | 0.11 | 0.36 | 0.36 |
| 2026-12-03T06:33:22Z | builder | 1040 | claude-opus-5-5 | heavy | 18 | 4065 | 25763 | 268480 | 0.341172 | 0.263883 | 9 | 39164 | 0 | 0.12 | 0.12 | 0.36 | 0.36 |
| 2026-12-03T06:34:35Z | fixer | 1321 | claude-sonnet-5-5 | standard | 8 | 1296 | 11699 | 90631 | 0.0688351 | 0.051287 | 6 | 26635 | 0 | 0.12 | 0.12 | 0.36 | 0.36 |
| 2026-12-03T06:37:44Z | lead | null | claude-opus-5-5 | null | 28 | 6879 | 38561 | 515076 | 0.549195 | 0.433512 | 16 | 53573 | 0 | 0.12 | 0.13 | 0.36 | 0.36 |
| 2026-12-03T06:41:37Z | fixer | 1321 | claude-opus-5-5 | heavy | 22 | 7921 | 25068 | 344581 | 0.427968 | 0.352764 | 11 | 40080 | 0 | 0.13 | 0.14 | 0.36 | 0.36 |
| 2026-12-03T06:42:08Z | builder | 1040 | claude-sonnet-5-5 | standard | 52 | 10480 | 48324 | 1306887 | 0.428889 | 0.356403 | 27 | 63260 | 0 | 0.13 | 0.14 | 0.36 | 0.36 |
| 2026-12-03T06:46:55Z | lead | null | claude-opus-5-5 | null | 24 | 5559 | 28580 | 400903 | 0.420097 | 0.334357 | 12 | 44381 | 0 | 0.15 | 0.15 | 0.36 | 0.36 |
| 2026-12-03T06:51:58Z | architect | null | claude-opus-5-5 | null | 22 | 6761 | 31846 | 378178 | 0.465712 | 0.370174 | 11 | 46858 | 0 | 0.15 | 0.16 | 0.36 | 0.37 |
| 2026-12-03T06:56:22Z | fixer | 1040 | claude-sonnet-5-5 | standard | 48 | 6658 | 35300 | 915187 | 0.299395 | 0.246445 | 26 | 50236 | 0 | 0.16 | 0.17 | 0.37 | 0.37 |
| 2026-12-03T07:04:27Z | architect | null | None | null | 0 | 0 | 0 | 0 | 0 | null | null | 0 | 0 | null | null | null | null |
| 2026-12-03T07:05:48Z | lead | null | claude-sonnet-5-5 | null | 26 | 6051 | 40978 | 507631 | 0.275237 | 0.21377 | 14 | 55914 | 0 | 0.17 | 0.17 | 0.37 | 0.37 |
| 2026-12-03T07:19:16Z | fixer | 1040 | claude-opus-5-5 | heavy | 60 | 8762 | 34587 | 1088275 | 0.669831 | 0.56607 | 12 | 49599 | 0 | 0.17 | 0.18 | 0.37 | 0.37 |
| 2026-12-03T07:24:27Z | lead | null | claude-opus-5-5 | null | 76 | 16879 | 86434 | 2677009 | 1.56476 | 1.30546 | 41 | 101446 | 0 | 0.18 | 0.2 | 0.37 | 0.37 |
| 2026-12-03T07:31:03Z | fixer | 1040 | claude-sonnet-5-5 | standard | 12 | 1896 | 15381 | 156020 | 0.09611 | 0.073039 | 6 | 30317 | 0 | 0.2 | 0.2 | 0.37 | 0.37 |
| 2026-12-03T07:40:27Z | architect | null | claude-opus-5-5 | null | 80 | 30959 | 90661 | 2741827 | 1.89315 | 1.62117 | 40 | 105673 | 0 | 0.2 | 0.22 | 0.37 | 0.37 |
| 2026-12-03T07:49:19Z | lead | null | claude-opus-5-5 | null | 16 | 4688 | 30457 | 267171 | 0.390914 | 0.299543 | 9 | 45469 | 0 | 0.22 | 0.22 | 0.37 | 0.37 |
| 2026-12-03T07:49:28Z | fixer | 1040 | claude-opus-5-5 | heavy | 16 | 2532 | 21264 | 226689 | 0.266154 | 0.202362 | 8 | 36276 | 0 | 0.22 | 0.23 | 0.37 | 0.37 |
| 2026-12-03T07:50:56Z | builder | 1329 | claude-sonnet-5-5 | standard | 18 | 7903 | 33782 | 336596 | 0.247854 | 0.197181 | 14 | 48718 | 0 | 0.22 | 0.23 | 0.37 | 0.37 |
| 2026-12-03T08:13:19Z | fixer | 1329 | claude-sonnet-5-5 | standard | 10 | 1782 | 13553 | 121716 | 0.0842236 | 0.063894 | 5 | 28489 | 0 | 0.24 | 0.24 | 0.37 | 0.37 |
| 2026-12-03T08:17:22Z | lead | null | claude-opus-5-5 | null | 24 | 9036 | 57174 | 582194 | 0.754647 | 0.583125 | 12 | 73023 | 0 | 0.24 | 0.25 | 0.37 | 0.37 |
| 2026-12-03T08:21:42Z | fixer | 1329 | claude-opus-5-5 | heavy | 22 | 4811 | 17792 | 304716 | 0.299587 | 0.246211 | 11 | 32804 | 0 | 0.25 | 0.25 | 0.37 | 0.37 |
| 2026-12-03T08:42:39Z | review | null | claude-sonnet-5-5 | null | 16 | 3346 | 39909 | 276807 | 0.220809 | 0.160945 | 10 | 54845 | 0 | 0.26 | 0.26 | 0.38 | 0.38 |
| 2026-12-03T08:42:55Z | lead | null | claude-opus-5-5 | null | 18 | 4560 | 27716 | 287305 | 0.370461 | 0.287313 | 10 | 43565 | 0 | 0.26 | 0.26 | 0.38 | 0.38 |
| 2026-12-03T10:14:36Z | planner | 1333 | claude-fable-5-2 | null | null | null | null | null | null | null | null | null | null | null | null | null | null |
| 2026-12-03T11:34:40Z | planner | 1333 | claude-fable-5-2 | null | null | null | null | null | null | null | null | null | null | null | null | null | null |

## Summaries (US-1)

Re-priced at facts/workflow/usage-cost-model-2026-12-03.md section 2; cache writes at the 5m price.

### by role

| key | tokens | token_share | cost_usd | cost_share |
|---|---|---|---|---|
| architect | 3953338 | 0.2069 | 2.94534 | 0.2246 |
| builder | 4315545 | 0.2258 | 2.65832 | 0.2027 |
| fixer | 4221663 | 0.2209 | 2.48986 | 0.1899 |
| lead | 5788131 | 0.3029 | 4.45173 | 0.3395 |
| review | 829464 | 0.0434 | 0.566625 | 0.0432 |

### by model

| key | tokens | token_share | cost_usd | cost_share |
|---|---|---|---|---|
| null | 0 | 0 | 0 | 0 |
| claude-opus-5-5 | 11385149 | 0.5958 | 9.00013 | 0.6864 |
| claude-sonnet-5-5 | 7722992 | 0.4042 | 4.11175 | 0.3136 |

### by token type

| key | tokens | token_share | cost_usd | cost_share |
|---|---|---|---|---|
| input | 842 | 0 | 0.0026 | 0.0002 |
| output | 234833 | 0.0123 | 3.5521 | 0.3353 |
| cache_write | 1121680 | 0.0587 | 4.19455 | 0.3959 |
| cache_read | 17750786 | 0.929 | 2.8459 | 0.2686 |

## Meter intervals (US-1)

| window | start | end | resetsAt | utilization_start | utilization_end | delta | runs | cost_usd | outside | by_family |
|---|---|---|---|---|---|---|---|---|---|---|
| five_hour | 2026-12-03T05:19:13Z | 2026-12-03T05:20:44Z | 1796289600 | 0.05 | 0.04 | -0.01 | 1 | 0.075898 | False | sonnet: input=12, output=1086, cache_write=12627, cache_read=145058, cost_usd=0.0758978 |
| seven_day | 2026-12-03T05:19:13Z | 2026-12-03T05:20:44Z | 1796630400 | 0.35 | 0.35 | 0 | 1 | 0.075898 | False | sonnet: input=12, output=1086, cache_write=12627, cache_read=145058, cost_usd=0.0758978 |
| five_hour | 2026-12-03T05:20:44Z | 2026-12-03T05:20:46Z | 1796289600 | 0.06 | 0.06 | 0 | 0 | null | False | - |
| seven_day | 2026-12-03T05:20:44Z | 2026-12-03T05:20:46Z | 1796630400 | 0.36 | 0.36 | 0 | 0 | null | False | - |
| five_hour | 2026-12-03T05:20:46Z | 2026-12-03T05:20:55Z | 1796289600 | 0.06 | 0.05 | -0.01 | 0 | null | False | - |
| seven_day | 2026-12-03T05:20:46Z | 2026-12-03T05:20:55Z | 1796630400 | 0.36 | 0.35 | -0.01 | 0 | null | False | - |
| five_hour | 2026-12-03T05:20:55Z | 2026-12-03T05:20:56Z | 1796289600 | 0.07 | 0.05 | -0.02 | 0 | null | False | - |
| seven_day | 2026-12-03T05:20:55Z | 2026-12-03T05:20:56Z | 1796630400 | 0.36 | 0.35 | -0.01 | 0 | null | False | - |
| five_hour | 2026-12-03T05:20:56Z | 2026-12-03T05:31:35Z | 1796289600 | 0.07 | 0.07 | 0 | 2 | 0.788337 | False | opus: input=32, output=6965, cache_write=40237, cache_read=625770, cost_usd=0.586478; sonnet: input=36, output=4148, cache_write=25710, cache_read=574671, cost_usd=0.201859 |
| seven_day | 2026-12-03T05:20:56Z | 2026-12-03T05:31:35Z | 1796630400 | 0.36 | 0.36 | 0 | 2 | 0.788337 | False | opus: input=32, output=6965, cache_write=40237, cache_read=625770, cost_usd=0.586478; sonnet: input=36, output=4148, cache_write=25710, cache_read=574671, cost_usd=0.201859 |
| five_hour | 2026-12-03T05:31:35Z | 2026-12-03T05:33:54Z | 1796289600 | 0.07 | 0.08 | 0.01 | 1 | 0.153754 | False | sonnet: input=14, output=3529, cache_write=24663, cache_read=197835, cost_usd=0.153754 |
| seven_day | 2026-12-03T05:31:35Z | 2026-12-03T05:33:54Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.153754 | False | sonnet: input=14, output=3529, cache_write=24663, cache_read=197835, cost_usd=0.153754 |
| five_hour | 2026-12-03T05:33:54Z | 2026-12-03T05:39:23Z | 1796289600 | 0.08 | 0.07 | -0.01 | 1 | null | False | opus: input=null, output=null, cache_write=null, cache_read=null, cost_usd=null |
| seven_day | 2026-12-03T05:33:54Z | 2026-12-03T05:39:23Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | null | False | opus: input=null, output=null, cache_write=null, cache_read=null, cost_usd=null |
| five_hour | 2026-12-03T05:39:23Z | 2026-12-03T05:50:49Z | 1796289600 | 0.09 | 0.1 | 0.01 | 2 | 0.258246 | False | opus: input=null, output=null, cache_write=null, cache_read=null, cost_usd=null; sonnet: input=14, output=9346, cache_write=34896, cache_read=251735, cost_usd=0.258246 |
| seven_day | 2026-12-03T05:39:23Z | 2026-12-03T05:50:49Z | 1796630400 | 0.36 | 0.36 | 0 | 2 | 0.258246 | False | opus: input=null, output=null, cache_write=null, cache_read=null, cost_usd=null; sonnet: input=14, output=9346, cache_write=34896, cache_read=251735, cost_usd=0.258246 |
| five_hour | 2026-12-03T05:50:49Z | 2026-12-03T06:10:36Z | 1796289600 | 0.11 | 0.11 | 0 | 1 | 0.192063 | False | sonnet: input=16, output=3621, cache_write=32782, cache_read=246926, cost_usd=0.192063 |
| seven_day | 2026-12-03T05:50:49Z | 2026-12-03T06:10:36Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.192063 | False | sonnet: input=16, output=3621, cache_write=32782, cache_read=246926, cost_usd=0.192063 |
| five_hour | 2026-12-03T06:10:36Z | 2026-12-03T06:11:56Z | 1796289600 | 0.11 | 0.11 | 0 | 1 | 0.12642 | False | sonnet: input=12, output=2512, cache_write=21236, cache_read=163318, cost_usd=0.12642 |
| seven_day | 2026-12-03T06:10:36Z | 2026-12-03T06:11:56Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.12642 | False | sonnet: input=12, output=2512, cache_write=21236, cache_read=163318, cost_usd=0.12642 |
| five_hour | 2026-12-03T06:11:56Z | 2026-12-03T06:23:47Z | 1796289600 | 0.11 | 0.11 | 0 | 1 | 0.087295 | False | sonnet: input=8, output=1571, cache_write=15553, cache_read=93568, cost_usd=0.0872948 |
| seven_day | 2026-12-03T06:11:56Z | 2026-12-03T06:23:47Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.087295 | False | sonnet: input=8, output=1571, cache_write=15553, cache_read=93568, cost_usd=0.0872948 |
| five_hour | 2026-12-03T06:23:47Z | 2026-12-03T06:34:10Z | 1796289600 | 0.11 | 0.12 | 0.01 | 1 | 0.341172 | False | opus: input=18, output=4065, cache_write=25763, cache_read=268480, cost_usd=0.341172 |
| seven_day | 2026-12-03T06:23:47Z | 2026-12-03T06:34:10Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.341172 | False | opus: input=18, output=4065, cache_write=25763, cache_read=268480, cost_usd=0.341172 |
| five_hour | 2026-12-03T06:34:10Z | 2026-12-03T06:34:46Z | 1796289600 | 0.12 | 0.12 | 0 | 1 | 0.068835 | False | sonnet: input=8, output=1296, cache_write=11699, cache_read=90631, cost_usd=0.0688351 |
| seven_day | 2026-12-03T06:34:10Z | 2026-12-03T06:34:46Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.068835 | False | sonnet: input=8, output=1296, cache_write=11699, cache_read=90631, cost_usd=0.0688351 |
| five_hour | 2026-12-03T06:34:46Z | 2026-12-03T06:39:05Z | 1796289600 | 0.12 | 0.12 | 0 | 1 | 0.549195 | False | opus: input=28, output=6879, cache_write=38561, cache_read=515076, cost_usd=0.549195 |
| seven_day | 2026-12-03T06:34:46Z | 2026-12-03T06:39:05Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.549195 | False | opus: input=28, output=6879, cache_write=38561, cache_read=515076, cost_usd=0.549195 |
| five_hour | 2026-12-03T06:39:05Z | 2026-12-03T06:43:53Z | 1796289600 | 0.13 | 0.13 | 0 | 2 | 0.856857 | False | opus: input=22, output=7921, cache_write=25068, cache_read=344581, cost_usd=0.427968; sonnet: input=52, output=10480, cache_write=48324, cache_read=1306887, cost_usd=0.428889 |
| seven_day | 2026-12-03T06:39:05Z | 2026-12-03T06:43:53Z | 1796630400 | 0.36 | 0.36 | 0 | 2 | 0.856857 | False | opus: input=22, output=7921, cache_write=25068, cache_read=344581, cost_usd=0.427968; sonnet: input=52, output=10480, cache_write=48324, cache_read=1306887, cost_usd=0.428889 |
| five_hour | 2026-12-03T06:43:53Z | 2026-12-03T06:45:12Z | 1796289600 | 0.14 | 0.13 | -0.01 | 0 | null | False | - |
| seven_day | 2026-12-03T06:43:53Z | 2026-12-03T06:45:12Z | 1796630400 | 0.36 | 0.36 | 0 | 0 | null | False | - |
| five_hour | 2026-12-03T06:45:12Z | 2026-12-03T06:48:23Z | 1796289600 | 0.14 | 0.15 | 0.01 | 1 | 0.420097 | False | opus: input=24, output=5559, cache_write=28580, cache_read=400903, cost_usd=0.420097 |
| seven_day | 2026-12-03T06:45:12Z | 2026-12-03T06:48:23Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.420097 | False | opus: input=24, output=5559, cache_write=28580, cache_read=400903, cost_usd=0.420097 |
| five_hour | 2026-12-03T06:48:23Z | 2026-12-03T06:53:10Z | 1796289600 | 0.15 | 0.15 | 0 | 1 | 0.465712 | False | opus: input=22, output=6761, cache_write=31846, cache_read=378178, cost_usd=0.465712 |
| seven_day | 2026-12-03T06:48:23Z | 2026-12-03T06:53:10Z | 1796630400 | 0.36 | 0.36 | 0 | 1 | 0.465712 | False | opus: input=22, output=6761, cache_write=31846, cache_read=378178, cost_usd=0.465712 |
| five_hour | 2026-12-03T06:53:10Z | 2026-12-03T07:02:17Z | 1796289600 | 0.16 | 0.16 | 0 | 1 | 0.299395 | False | sonnet: input=48, output=6658, cache_write=35300, cache_read=915187, cost_usd=0.299395 |
| seven_day | 2026-12-03T06:53:10Z | 2026-12-03T07:02:17Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.299395 | False | sonnet: input=48, output=6658, cache_write=35300, cache_read=915187, cost_usd=0.299395 |
| five_hour | 2026-12-03T07:02:17Z | 2026-12-03T07:06:38Z | 1796289600 | 0.17 | 0.17 | 0 | 2 | 0.275237 | False | sonnet: input=26, output=6051, cache_write=40978, cache_read=507631, cost_usd=0.275237; unknown: input=0, output=0, cache_write=0, cache_read=0, cost_usd=0 |
| seven_day | 2026-12-03T07:02:17Z | 2026-12-03T07:06:38Z | 1796630400 | 0.37 | 0.37 | 0 | 2 | 0.275237 | False | sonnet: input=26, output=6051, cache_write=40978, cache_read=507631, cost_usd=0.275237; unknown: input=0, output=0, cache_write=0, cache_read=0, cost_usd=0 |
| five_hour | 2026-12-03T07:06:38Z | 2026-12-03T07:21:37Z | 1796289600 | 0.17 | 0.17 | 0 | 1 | 0.669831 | False | opus: input=60, output=8762, cache_write=34587, cache_read=1088275, cost_usd=0.669831 |
| seven_day | 2026-12-03T07:06:38Z | 2026-12-03T07:21:37Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.669831 | False | opus: input=60, output=8762, cache_write=34587, cache_read=1088275, cost_usd=0.669831 |
| five_hour | 2026-12-03T07:21:37Z | 2026-12-03T07:27:23Z | 1796289600 | 0.18 | 0.18 | 0 | 1 | 1.56476 | False | opus: input=76, output=16879, cache_write=86434, cache_read=2677009, cost_usd=1.56476 |
| seven_day | 2026-12-03T07:21:37Z | 2026-12-03T07:27:23Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 1.56476 | False | opus: input=76, output=16879, cache_write=86434, cache_read=2677009, cost_usd=1.56476 |
| five_hour | 2026-12-03T07:27:23Z | 2026-12-03T07:37:24Z | 1796289600 | 0.2 | 0.2 | 0 | 1 | 0.09611 | False | sonnet: input=12, output=1896, cache_write=15381, cache_read=156020, cost_usd=0.09611 |
| seven_day | 2026-12-03T07:27:23Z | 2026-12-03T07:37:24Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.09611 | False | sonnet: input=12, output=1896, cache_write=15381, cache_read=156020, cost_usd=0.09611 |
| five_hour | 2026-12-03T07:37:24Z | 2026-12-03T07:45:23Z | 1796289600 | 0.2 | 0.2 | 0 | 1 | 1.89315 | False | opus: input=80, output=30959, cache_write=90661, cache_read=2741827, cost_usd=1.89315 |
| seven_day | 2026-12-03T07:37:24Z | 2026-12-03T07:45:23Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 1.89315 | False | opus: input=80, output=30959, cache_write=90661, cache_read=2741827, cost_usd=1.89315 |
| five_hour | 2026-12-03T07:45:23Z | 2026-12-03T07:50:02Z | 1796289600 | 0.22 | 0.22 | 0 | 2 | 0.657068 | False | opus: input=32, output=7220, cache_write=51721, cache_read=493860, cost_usd=0.657068 |
| seven_day | 2026-12-03T07:45:23Z | 2026-12-03T07:50:02Z | 1796630400 | 0.37 | 0.37 | 0 | 2 | 0.657068 | False | opus: input=32, output=7220, cache_write=51721, cache_read=493860, cost_usd=0.657068 |
| five_hour | 2026-12-03T07:50:02Z | 2026-12-03T07:51:49Z | 1796289600 | 0.22 | 0.22 | 0 | 1 | 0.247854 | False | sonnet: input=18, output=7903, cache_write=33782, cache_read=336596, cost_usd=0.247854 |
| seven_day | 2026-12-03T07:50:02Z | 2026-12-03T07:51:49Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.247854 | False | sonnet: input=18, output=7903, cache_write=33782, cache_read=336596, cost_usd=0.247854 |
| five_hour | 2026-12-03T07:51:49Z | 2026-12-03T07:54:44Z | 1796289600 | 0.23 | 0.22 | -0.01 | 0 | null | False | - |
| seven_day | 2026-12-03T07:51:49Z | 2026-12-03T07:54:44Z | 1796630400 | 0.37 | 0.37 | 0 | 0 | null | False | - |
| five_hour | 2026-12-03T07:54:44Z | 2026-12-03T08:13:33Z | 1796289600 | 0.23 | 0.24 | 0.01 | 1 | 0.084224 | False | sonnet: input=10, output=1782, cache_write=13553, cache_read=121716, cost_usd=0.0842236 |
| seven_day | 2026-12-03T07:54:44Z | 2026-12-03T08:13:33Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.084224 | False | sonnet: input=10, output=1782, cache_write=13553, cache_read=121716, cost_usd=0.0842236 |
| five_hour | 2026-12-03T08:13:33Z | 2026-12-03T08:18:48Z | 1796289600 | 0.24 | 0.24 | 0 | 1 | 0.754647 | False | opus: input=24, output=9036, cache_write=57174, cache_read=582194, cost_usd=0.754647 |
| seven_day | 2026-12-03T08:13:33Z | 2026-12-03T08:18:48Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.754647 | False | opus: input=24, output=9036, cache_write=57174, cache_read=582194, cost_usd=0.754647 |
| five_hour | 2026-12-03T08:18:48Z | 2026-12-03T08:22:28Z | 1796289600 | 0.25 | 0.25 | 0 | 1 | 0.299587 | False | opus: input=22, output=4811, cache_write=17792, cache_read=304716, cost_usd=0.299587 |
| seven_day | 2026-12-03T08:18:48Z | 2026-12-03T08:22:28Z | 1796630400 | 0.37 | 0.37 | 0 | 1 | 0.299587 | False | opus: input=22, output=4811, cache_write=17792, cache_read=304716, cost_usd=0.299587 |
| five_hour | 2026-12-03T08:22:28Z | 2026-12-03T08:43:07Z | 1796289600 | 0.25 | 0.26 | 0.01 | 2 | 0.59127 | False | opus: input=18, output=4560, cache_write=27716, cache_read=287305, cost_usd=0.370461; sonnet: input=16, output=3346, cache_write=39909, cache_read=276807, cost_usd=0.220809 |
| seven_day | 2026-12-03T08:22:28Z | 2026-12-03T08:43:07Z | 1796630400 | 0.37 | 0.38 | 0.01 | 2 | 0.59127 | False | opus: input=18, output=4560, cache_write=27716, cache_read=287305, cost_usd=0.370461; sonnet: input=16, output=3346, cache_write=39909, cache_read=276807, cost_usd=0.220809 |
| five_hour | 2026-12-03T08:43:07Z | 2026-12-03T08:43:41Z | 1796289600 | 0.26 | 0.26 | 0 | 0 | null | False | - |
| seven_day | 2026-12-03T08:43:07Z | 2026-12-03T08:43:41Z | 1796630400 | 0.38 | 0.38 | 0 | 0 | null | False | - |

Signed: claude (builder, task #1313), 2026-12-03
