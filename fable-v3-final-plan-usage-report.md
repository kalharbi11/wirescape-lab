# Token usage report: "Workflow v3 trial final plan"

Session: `session_01TpuH3MKHef6jDZHWhgq6bb` (Fable, claude-fable-5-2, high effort)
Outcome branch: `claude/modest-rubin-0ne3x6` (not pushed to GitHub; session reports `unpushed_work: true`)
Measured: 2026-12-03, read-only, via `list_events` and `get_session`. Nothing was posted.

## Step 1: usage from result events

One result event (subtype `success`), so per-run figures equal cumulative ones. No aborted runs.

| Model | Input | Output | Thinking | Cache write 5m | Cache write 1h | Cache read | Web searches | costUSD |
|---|---|---|---|---|---|---|---|---|
| claude-fable-5-2 | 22 | 42,373 | 28,114 | 0 | 102,390 | 1,292,422 | 0 | 3.592 |
| claude-sonnet-5-5 | 46 | 21,577 | 1,126 | 270,325 | 0 | 1,580,408 | 0 | 1.050 |
| claude-haiku-5-5 | 73,452 | 21,206 | 8,224 | 153,255 | 0 | 688,132 | 5 | 0.094 |

`total_cost_usd` = 4.7355 (equals the sum of the rows). `get_session` shows 4.7364 for the same run; the small mismatch is untraced.

## Step 2: rate-limit utilization

7 events, all status `allowed`.

| | Time (UTC) | five_hour | seven_day |
|---|---|---|---|
| First | 2026-12-03 11:26:13 | 0.13 | 0.39 |
| Last | 2026-12-03 11:34:40 | 0.18 | 0.40 |

- five_hour rose 5 points; resets 2026-12-04 14:40 UTC.
- seven_day rose 1 point; resets 2026-12-07 08:00 UTC.
- `seven_day_overage_included` absent in the first two events, then 0.16 to 0.17. Overage is `rejected` (disabled at org level).

## Step 3: assistant calls

78 assistant records read.

| Thread | Model | Distinct calls | tool_use blocks |
|---|---|---|---|
| Main | claude-fable-5-2 | 11 | 16 (Bash 10, Agent 5, 1 other) |

| Subagent | Model | Calls |
|---|---|---|
| S1 live delta | haiku-5-5 | 5 |
| S2 options vs code | sonnet-5-5 | 10 |
| S3 repo settings | haiku-5-5 | 7 |
| S4 GitHub docs | sonnet-5-5 | 5 |
| S5 documents and rules | sonnet-5-5 | 8 |

Five subagents, 35 calls in total. Subagent `total_tokens` was not used as usage.

## Step 4: session settings

- effort_level: high
- configured_model: claude-fable-5-2
- user_switched_model: not present in the record; `last_served_model` is also claude-fable-5-2, so no switch is evident.

## Caveats

- The result event's `session_id` field reads `8fcba0d5-7f04-5cdc-a1bb-436b5c41479f`, not the requested ID (probably an internal CLI ID).
- The result's top-level `usage` block matches only the Fable row. Sonnet and Haiku figures come from `modelUsage`, which presumably includes subagents (unconfirmed).
- Fable was about 76% of cost with only 11 main-thread calls.

Method: three Haiku agents read the events (steps 1 to 3); step 4 came from `get_session`.
