# Usage report: Fable session "v3 activation and Owner Board review"

**Session:** `session_01TpuH3LaXQaU2UQeYDvWCAB` · **Title:** v3 activation and Owner Board review · **Configured model:** claude-fable-5-2 (effort xhigh, permission mode auto) · **Origin:** iOS · **Environment:** env_01WWJ36UQQ5n1DeVd6x5JwZm
**Created:** 2026-12-03 01:18:44 UTC · **Last update:** 01:40:56 UTC · **Status:** completed · **Outcome branch named:** `claude/v3-owner-board-review-rjoxx4` (not on the remote; no commits pushed)

## 1. Scope and method
- Session chat: all `result` events and all `user` events read through `list_events` (paging ended with `has_more: false`). Usage read from each result event's `model_usage_since_last_result` and cumulative `modelUsage`.
- Repo: GitHub REST via `gh api` for the branch, the session's comments, and PR state.
- Pricing: https://platform.claude.com/docs/en/about-claude/pricing, fetched 2026-12-03. The page lists "Claude Fable 5.2", "Claude Sonnet 5.5" and "Claude Haiku 5.5" by display name; the mapping to the API IDs is an inference.
- Checks: per-model sums of per-turn usage equal the final cumulative `modelUsage` on every field; re-priced costs equal the harness's recorded `costUSD` on every model.

## 2. Headline numbers
| Measure | Value |
|---|---|
| Owner prompts | 1 |
| Result events (turn ends) | 5 |
| Subagents spawned | 3 (all `general-purpose`) |
| Subagent hand-backs in user events | 5 (abe41f77 ×2, a25d70 ×2, a17ad16 ×1) |
| Total tokens, all types | 5,698 input + 168,957 output + 452,465 cache write 5m + 176,892 cache write 1h + 9,530,183 cache read = **10,334,195** |
| Estimated API cost at newest list prices | **$9.5587** (re-priced; equals harness total) |
| Session metadata `cost_usd` | $9.5598 (see §7) |

## 3. Usage by usage type (session totals)
| Usage type | Tokens | Share of tokens | Cost at list (USD) | Share of cost |
|---|---:|---:|---:|---:|
| Input (uncached) | 5,698 | 0.06% | 0.009074 | 0.09% |
| Output (includes thinking) | 168,957 | 1.63% | 4.862814 | 50.87% |
| Cache write, 5m | 452,465 | 4.38% | 0.721955 | 7.55% |
| Cache write, 1h | 176,892 | 1.71% | 2.830272 | 29.61% |
| Cache read | 9,530,183 | 92.22% | 1.134587 | 11.87% |
| **Total** | **10,334,195** | 100% | **9.558702** | 100% |

Of output tokens, 99,878 are thinking tokens (Fable 82,420; Sonnet 12,235; Haiku 5,223), which are billed as output.

## 4. Usage by agent type
The data records usage per model per turn, not per agent. Agent type below means the owner-facing main thread versus subagents; model is shown as recorded.

| Agent type | Model(s) recorded | Turns | Cost at list (USD) | Notes |
|---|---|---|---|---|
| Main session (planner run, owner prompt and orchestration) | claude-fable-5-2 | 5 turn ends | 7.667319 | Carries every turn's Fable usage, including the turns that processed subagent hand-backs |
| Subagents (`general-purpose`) | claude-sonnet-5-5, claude-haiku-5-5 | 3 spawned, 2 resumed | 1.891383 | Per-subagent token split is not recorded; the Sonnet and Haiku usage is the non-Fable total |

Fable's share of cost is 80.2%; Sonnet and Haiku together, 19.8%.

## Per-turn detail (result events, in order)

| # | created (UTC) | origin | turns | Fable 5.2 $ | Sonnet 5.5 $ | Haiku 5.5 $ | turn $ (re-priced) | cumulative $ |
|---|---|---|---|---|---|---|---|---|
| 1 | 2026-12-03 01:23:06 | Owner prompt | 9 | 1.4680 | 1.4237 | 0.0174 | 2.9090 | 2.9090 |
| 2 | 2026-12-03 01:27:11 | Subagent hand-back | 4 | 1.4164 | 0.2517 | 0.0000 | 1.6681 | 4.5771 |
| 3 | 2026-12-03 01:27:41 | Subagent hand-back | 1 | 0.1215 | 0.1297 | 0.0150 | 0.2663 | 4.8434 |
| 4 | 2026-12-03 01:27:41 | Task notification | 0 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 4.8434 |
| 5 | 2026-12-03 01:40:56 | Subagent hand-back | 7 | 4.6614 | 0.0539 | 0.0000 | 4.7153 | 9.5587 |

Sum of re-priced turn costs: **$9.55870226**; last cumulative total_cost_usd: **$9.55870226**.

## Session totals by model (cumulative, last result event)

| Model | Input | Output (incl. thinking) | of which thinking | Cache write 5m | Cache write 1h | Cache read | Recorded $ |
|---|---:|---:|---:|---:|---:|---:|---:|
| claude-fable-5-2 | 1,045 | 109,856 | 82,420 | 0 | 176,892 | 2,172,235 | 7.667319 |
| claude-sonnet-5-5 | 131 | 46,213 | 12,235 | 280,167 | 0 | 6,961,787 | 1.858988 |
| claude-haiku-5-5 | 4,522 | 12,888 | 5,223 | 172,298 | 0 | 396,161 | 0.032395 |
| **Total** | **5,698** | **168,957** | **99,878** | **452,465** | **176,892** | **9,530,183** | **9.558702** |

## Cost by usage type at newest list prices (USD)

| Model | Input | Output | Cache write 5m | Cache write 1h | Cache read | Total |
|---|---:|---:|---:|---:|---:|---:|
| claude-fable-5-2 | 0.008360 | 4.394240 | 0.000000 | 2.830272 | 0.434447 | 7.667319 |
| claude-sonnet-5-5 | 0.000262 | 0.462130 | 0.700418 | 0.000000 | 0.696179 | 1.858988 |
| claude-haiku-5-5 | 0.000452 | 0.006444 | 0.021537 | 0.000000 | 0.003962 | 0.032395 |
| **Total** | **0.009074** | **4.862814** | **0.721955** | **2.830272** | **1.134587** | **9.558702** |

Share of total: input 0.09%, output 50.87%, cache write 5m 7.55%, cache write 1h 29.61%, cache read 11.87%.

## Scenario estimates (total, USD)

| Scenario | Estimate |
|---|---:|
| Standard list prices (this report) | 9.5587 |
| Batch API (50% off, if the same tokens had run as batch) | 4.7794 |
| US-only inference (`inference_geo`, 1.1x on all categories) | 10.5146 |



## 5. Repo footprint (kalharbi11/wirescape-lab, read-only check)
| Item | Result |
|---|---|
| Branch `claude/v3-owner-board-review-rjoxx4` | Not on the remote (HTTP 404). No commits pushed; the session reports `unpushed_work: false`. |
| Comments by the session | 4: #1270 (2 comments, 01:40:25Z and 01:40:27Z, 15,836 and 7,242 chars), #1271 (01:40:26Z, 12,274 chars), #856 ledger line (01:40:28Z, 147 chars) |
| Bot comments on #856 in the session window | 6, by `wirescape-agent[bot]` (01:32–01:38Z). Not authored by this session; listed for context. |
| PRs touched (state at check time) | #1277 closed, #1263 closed, #929 open draft, #1273 closed, #1274 closed, #1276 closed, #1163 open draft |

## 6. Session outputs
- Owner prompt (01:18:44Z): the session was set up as claude-planner for one bounded, review-only run (text begins "Owner (2026-12-03): this session is claude-planner...").
- Subagent spawns at 01:21:01Z (three `general-purpose` subagents); hand-backs arrived 01:27:11Z to 01:40:56Z.
- Final turn (01:40:56Z) ended with a verdict stating v3 was not ready at eca30b5 and needed four fixes.

## 7. Reconciliation and caveats
- **Cost discrepancy:** session metadata `cost_usd` is 9.5598; the sum of the five result events is 9.5587 (difference 0.0011). Token totals match the metadata exactly.
- **Pricing tier:** Haiku 5.5 has a higher tier for prompts over 100,000 tokens. Per-request prompt sizes are not in the aggregate data, so the ≤100k tier was used. Haiku's total cost is $0.032, so the effect is negligible.
- **Batch and US-only figures** in §Scenario estimates are arithmetic on the list estimate, not billed amounts.
- **Subagent attribution:** subagent token usage is not separated from the main thread per turn beyond model; §4 separates by model only.

## 8. Sources
- Session metadata: `get_session` for session_01TpuH3LaXQaU2UQeYDvWCAB
- Events: `list_events` (kinds `result`, `user`) for the same session; extracted to `fable_v3_results.json` and `fable_v3_owner_prompts.json` in this scratchpad
- Pricing: https://platform.claude.com/docs/en/about-claude/pricing
- GitHub: `gh api` on kalharbi11/wirescape-lab (branch, issue comments, PR state)

Signed: claude, 2026-12-03
