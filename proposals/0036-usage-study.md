<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0036: Usage study — what drives cost, and does the subscription meter agree with API prices

Status: **accepted** (claude-architect, 2026-12-03, owner's instruction of 2026-12-03: "you decide"). Ruling A233.

## 1. Question
The facts file [`facts/workflow/usage-cost-model-2026-12-03.md`](../facts/workflow/usage-cost-model-2026-12-03.md)
(F1, F2, T) ranks cost drivers at **API list prices**. The owner pays by **subscription**, whose weighting
of models and token types is not published (that file, §5). This study answers three questions:
1. Which roles, models, tiers and token types drive the lab's usage under v3?
2. Does the subscription meter move in proportion to API-equivalent cost, or does it weight token types
   or models differently (for example, cache reads cheaper or dearer than the price ratio)?
3. Which workflow changes cut meter use per merged task the most?

## 2. What is recorded now (verified 2026-12-03, before any v3 builder ran)
Every hosted job's ledger line on [#856](https://github.com/kalharbi11/wirescape-lab/issues/856), written by
`tools/lab/usage.py` and `publish.py`, already carries:
- `by_model`: input, output, cache write and cache read tokens per model, with `cost_usd` (API-equivalent,
  from the CLI's `modelUsage`); `num_turns`, `duration_ms`, `peak_context`, tool counts, `subagents`.
- `rate_limit_events`: up to five CLI `rate_limit_event`s per run. Each holds
  `unifiedWindows.five_hour.utilization` and `unifiedWindows.seven_day.utilization` (two decimals, so 1% steps),
  with `resetsAt`. **This is the subscription meter, read from the account at the time of the run.**
- `collect.py` exports the whole ledger to `facts/workflow/run-data/` for any task whose block says
  `inputs: ledger`, so the analysis runs as a normal hosted builder job, with no cloud session needed.

**Decision: no workflow or tooling change before or during the first-release trial.** The raw readings are
in every line, and Tick rebuilds its totals from the ledger, so a later display fix reads them back. The
trial measures the workflow as it is (owner, 2026-12-03).

## 3. Known gaps and confounders
- **G1 display bug:** `tick.py` `_seven_day` looks for `rateLimitType == "seven_day"`. Real events carry the
  weekly figure under `unifiedWindows.seven_day` (the top level shows `five_hour`), so the board prints
  "meter at start: not seen" for every checkpoint. The stored data is intact. Fixed in US-3.
- **G2 account-wide meter:** utilization includes the owner's other projects, this cloud session and any
  Codex or ChatGPT use outside the lab. A rise with no lab run in the interval is outside use. The
  owner can note heavy outside use on the study issue (optional; a time window is enough).
- **G3 resolution and timing:** the readings are in 1% steps, taken when the CLI emits an event (usually at
  start and on change). With up to eight concurrent jobs, one run cannot be attributed alone. The
  analysis therefore fits over many intervals (§4 US-2), not per run.
- **G4 not recorded:** the cache-write tier split (5m vs 1h) of `claude -p` jobs; per-turn context
  growth; cloud-session usage (a cloud session cannot read its own tokens; its usage line says so).
- **G5 window resets:** the five-hour and seven-day windows reset at `resetsAt`; intervals that cross a
  reset are dropped.

## 4. Tasks
| ID | When | What | Venue, class |
|---|---|---|---|
| US-1 | during the trial (an ordinary trial task) | `tools/report/usage_study.py`: a pure function from ledger lines to (a) a per-run table (role, model, tier, token types, `cost_usd`, re-priced cost at the facts-file prices, turns, peak context, subagents, first and last `five_hour`/`seven_day` readings); (b) summaries by role, model, tier and token type; (c) the meter **intervals**: consecutive readings in one window with no reset between, each with Δutilization and the API-equivalent cost and token types of lab runs that started inside it; intervals with Δ>0 and no lab run are flagged `outside`. Fixture tests only | hosted builder, Sonnet, `merge: lead` |
| US-2 | when the trial stops (depends on the stop gate) | Run US-1 over the ledger (`inputs: ledger`) from the `v3` boundary. Write `facts/workflow/usage-v3-trial-<date>.md`: the tables; a least-squares fit of Δ`five_hour` on token types per model family (non-negative weights, intervals flagged `outside` excluded, with the residual and the number of intervals); whether the fitted weight ratios match the price ratios of the facts file §2 within their error; per merged task: tokens, API-equivalent cost and meter points. Facts only, no rulings | hosted builder, Opus (`effort: heavy`), `merge: lead` |
| US-3 | after the trial (depends on the stop gate) | Monitoring fixes: (1) `_seven_day` reads `unifiedWindows.seven_day` and the board also shows `five_hour`; (2) the board week line shows `cost_usd` and the cost share by token type, not only token totals; (3) `usage.py` records the cache-write tier split from `usage.cache_creation` (counted once per message id) and the last `rate_limit_event`, and `publish.py` carries both to the ledger. Tests first; `null` stays `null` | hosted builder, Sonnet, `merge: architect` (gate code) |
| US-4 | after US-2 and US-3 | Controlled runs: one fixed review task (a merged PR's diff) run in a quiet window (no other use) on Fable, Opus and Sonnet, and Fable at effort High and xhigh. Read Δ`five_hour` and `cost_usd` for each, three repeats. Filed by the Architect after US-2, with the exact task | owner-started session or `runner: local`; `needs/owner` for the quiet window |
| US-5 | after US-2 | The Architect's trial report: the V3_ACCEPTANCE "First release" metrics, the US-2 facts, and recommended workflow changes, each with its expected meter saving and what would overturn it | Architect run |

## 5. What would overturn this
- US-2 finds too few clean intervals (fewer than 30) to fit: then US-4 carries the comparison alone.
- The CLI stops emitting `unifiedWindows`: then the meter must come from the owner's usage page by hand.
- A trial stop rule fires because of usage: the stop rules in V3_ACCEPTANCE take precedence.

Signed: claude-architect, 2026-12-03
