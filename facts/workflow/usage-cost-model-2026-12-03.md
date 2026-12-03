<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Usage cost facts for wirescape-lab agent work

For the Claude Architect: trial analysis and workflow changes. Facts and arithmetic only; no rulings.

Prepared 2026-12-03 (ET). All dollar figures are **API-equivalent at list prices**, not subscription
consumption. How the subscription weights each token type is not published. These figures show
*relative* cost, which is what workflow decisions need.

## 1. Sources
| ID | What | Where | Status |
|---|---|---|---|
| P | List prices per model and token type | Anthropic API reference bundled with Claude Code (cached 2026-11-03). A usage report re-fetched the pricing page on 2026-12-03 and got the same values | verified twice |
| T | Claude trial, 2026-11-28: 33 sessions, an Opus coordinator, Opus and Sonnet builders, 23 merged PRs | `reports/claude-trial-review-2026-11-28.md` on branch `claude/great-brown-age45a` (`d2a379b`), Part B | token counts measured; dollars below are computed here |
| F1 | Fable multi-role planner run (planner, Architect, writer and coordinator in one session; CLI) | external cost assessment; token counts confirmed by the owner | measured tokens, computed dollars |
| F2 | Fable review-only planner run, 2026-12-03 01:18–01:41Z (cloud session "v3 activation and Owner Board review") | usage report from that session's `result` events | measured; per-model costUSD reproduces exactly at P |

## 2. Prices (USD per million tokens, source P)
| Model | Input | Cache write 5m | Cache write 1h | Cache read | Output (includes thinking) |
|---|---|---|---|---|---|
| Fable 5.2 | 8 | 10 | 16 | 0.20 | 40 |
| Opus 5.5 | 4 | 5 | 8 | 0.20 | 20 |
| Sonnet 5.5 | 2 | 2.50 | 4 | 0.10 | 10 |
| Haiku 5.5 (prompts up to 100K) | 0.10 | 0.125 | 0.20 | 0.01 | 0.50 |

Price ratios that matter:
- **Output vs cache read on the same model:** Fable 200×, Opus 100×, Sonnet 100×, Haiku 50×.
- **New context (1h write) vs cache read:** Fable 80×, Opus 40×, Sonnet 40×.
- **Same token type across models:**

  | Token type | Fable vs Sonnet | Opus vs Sonnet | Sonnet vs Haiku (≤100K) |
  |---|---|---|---|
  | Output | 4× | 2× | 20× |
  | Writes | 4× | 2× | 20× |
  | Reads | 2× | 2× | 10× |
- **Thinking is billed as output.** Effort sets how much thinking a turn does.

Cache mechanics:
- A write costs 1.25× input for the 5-minute tier and 2× input for the 1-hour tier. A read refreshes
  the timer.
- Measured in F2: the main session wrote only the 1-hour tier; subagents wrote only the 5-minute tier.
- If a session sits idle past its TTL, the next call writes the whole context again at write price.

## 3. Measured runs

### F2: review-only planner run (Fable main session, 3 scouts, 22 min)
| Model | Output (thinking) | Write 1h | Write 5m | Read | Cost | Share |
|---|---|---|---|---|---|---|
| Fable 5.2 | 109,856 (82,420) | 176,892 | 0 | 2,172,235 | $7.67 | 80.2% |
| Sonnet 5.5 | 46,213 (12,235) | 0 | 280,167 | 6,961,787 | $1.86 | 19.4% |
| Haiku 5.5 | 12,888 (5,223) | 0 | 172,298 | 396,161 | $0.03 | 0.3% |
| **Total** | 168,957 | 176,892 | 452,465 | 9,530,183 | **$9.56** | |

By token type, all models together:
| Token type | Share of tokens | Share of cost |
|---|---|---|
| Output | 1.6% | 50.9% |
| 1h writes | 1.7% | 29.6% |
| 5m writes | 4.4% | 7.6% |
| Reads | 92.2% | 11.9% |

Fable's own split:
- Output 57% (of which 75% thinking, at effort **xhigh**).
- 1h writes 37%.
- Reads 6%.

Turns: the decide-and-write turn was 49% of the run ($4.66 of Fable). A mid-run turn that processed a
subagent's report cost $1.42 of Fable.

### F1: multi-role planner run (Fable main session plus Opus, Sonnet and Haiku subagents)
- **Size:** 22.44M tokens over 141 API calls. The detailed snapshot covers 21.87M tokens and $23.10.
- **By agent:**

  | Agent | Cost | Share |
  |---|---|---|
  | Fable main session | $17.73 | 76.8% |
  | Opus task drafting | $3.38 | 14.6% |
  | Opus audit | $1.34 | 5.8% |
  | Sonnet scout | $0.47 | 2.0% |
  | Haiku agents | $0.18 | 0.8% |
- **Fable's own split:**

  | Token type | Tokens | Cost | Share |
  |---|---|---|---|
  | Output | 199,616 | $7.98 | 45% |
  | 1h writes | 440,118 | $7.04 | 40% |
  | Reads | 13.5M | $2.70 | 15% |

### T: Claude trial (long-lived, event-driven Opus and Sonnet sessions)
Token counts are measured (T, Part B). Dollars are computed here at P. The report does not split
cache writes by tier, so each dollar figure is a range: all 5m at the low end, all 1h at the high end.

| Group | Sessions | Reads | Writes | Output | Cost (computed) | Reads' share of cost | Per session |
|---|---|---|---|---|---|---|---|
| Coordinator (Opus 5.5) | 1 | 196.1M | 0.55M | 167K | $45–47 | **84–87%** | $45–47 |
| Opus builders | 5 | 147.3M | 2.04M | 343K | $47–53 | 56–63% | **$9.3–10.5** |
| Sonnet builders | 16 | 147.0M | 2.81M | 346K | $25–29 | 50–58% | **$1.6–1.8** |
| Sonnet two-repo standby chats | 2 | 89.4M | 1.34M | 131K | $14–16 | 57–66% | $6.8–7.8 |
| Architect wakes (Opus; 6 of 7 estimated) | 7 | 15.2M | 0.62M | 63K | $7–9 | 33–41% | $1.1–1.3 |
| **Total** | 33 | ≈595M | ≈7.4M | ≈1.05M | **≈$138–154** | | **≈$6.0–6.7 per merged PR** (23) |

Assumption: builders were priced at the 5.5 tier of their family. Only the coordinator is named as
Opus 5.5 in T.

Other measured facts from T:
- **Context growth:** the coordinator gained about 85K per hour, reaching 660K (mean 375K per call),
  and never compacted.
- **Turns that did nothing:** 40 of the coordinator's 110 turns had no outward action (33.6M reads).
  One no-tool turn read 0.57M to write 8 tokens.
- **Fixed prefix:** instructions plus tool list come to 54.6–75.6K tokens per session and are re-read
  on every call. That was 24% of the reads in one two-repo session.
- **Subagent cold start:** about 65K of 5m writes each, before any work.
- **Cache held:** the 1h cache held in every session. The only re-cache followed a 2.9-hour idle gap.

## 4. Where the money balances (derived from sections 2–3)

### 4.1 Session shape decides which token type dominates
| Shape | Examples | What dominates cost |
|---|---|---|
| Short, reasoning-heavy session: few turns, context ≤ ~200K | F1, F2 planner runs | **Output (thinking + writing) and new context.** Reads 6–15% |
| Long-lived or event-driven session: many turns, context of hundreds of K | T coordinator and builders | **Reads.** 50–87% of cost. Each turn re-reads the whole context |

Reads cost about calls × context × read price. They dominate only when calls × context is large:
- Fable, 20 calls at 260K: $1.04.
- Opus coordinator, 461 calls at a mean of 375K: about $35.

### 4.2 Unit costs for workflow decisions
| Event | Fable 5.2 | Opus 5.5 | Sonnet 5.5 | Haiku 5.5 |
|---|---|---|---|---|
| 1K output tokens (thinking or text) | $0.040 | $0.020 | $0.010 | $0.0005 |
| Taking a 10K-token file or report into context (1h main / 5m subagent) | $0.16 / $0.10 | $0.08 / $0.05 | $0.04 / $0.025 | $0.002 / $0.001 |
| One call re-reading a 150K context | $0.030 | $0.030 | $0.015 | $0.0015 |
| One call re-reading a 500K context | $0.10 | $0.10 | $0.05 | n/a (over 100K tier) |
| Spawning a subagent (50–65K start-up, 5m) | $0.50–0.65 | $0.25–0.33 | $0.13–0.16 | $0.006–0.008 |
| Waking after the cache expired: rewrite 150K / 400K (1h) | $2.40 / $6.40 | $1.20 / $3.20 | $0.60 / $1.60 | n/a |

Worked equivalences:
- A Fable thinking burst of 25K tokens ($1.00) costs the same as about 33 Fable calls on a 150K
  context.
- A Sonnet scout in F2 cost about $0.6 each, all-in. That is about 15K Fable output tokens.

### 4.3 Model choice: tokens understate the money gap
- **Opus vs Sonnet builders (T):** 3.2× in tokens, but **≈5.7× in dollars per session** ($9.3–10.5
  vs $1.6–1.8). Opus prices are 2× Sonnet on every token type, and Opus sessions also used 3.2× the
  tokens.
- **Below the main session (F1 vs F2):** subagents cost $5.37 in F1 (Opus-heavy) against $1.89 in F2
  (Sonnet and Haiku only).
- **Haiku:** 0.3–0.8% of cost in both Fable runs.

### 4.4 Metrics that mislead
- **Token totals:** in F2, reads were 92% of tokens and 12% of cost, while output was 1.6% of tokens
  and 51% of cost. In T, reads were 98.6% of tokens and still 50–87% of cost. A token total alone
  gives the wrong ranking for short sessions and roughly the right one for long sessions.
- **`subagent_tokens` in a subagent notification** is the subagent's final context size, not its
  billed usage. One subagent showed 243K but was billed about 16M tokens (reported second-hand in an
  earlier planning session; not re-measured).
- **Turn and call counts** cost nothing in themselves. Each costs (context × read price) plus whatever
  it writes and outputs.

### 4.5 Exact measurement
- Every `result` event of a Claude Code session carries per-model token types and `costUSD`. F2's
  usage report re-priced them at P and reproduced costUSD exactly per model.
- The session-level `cost_usd` differed from the event sum by $0.0011.
- A separate cheap session can read a finished session's events with `list_events` (kinds `result`).

## 5. Not known
- **Subscription weighting:** how subscription usage counts each token type and model.
- **Cache TTL of `claude -p` builder jobs (Tick).** Not measured; it decides whether their writes cost
  1.25× or 2× input.
- **T's dollar split by write tier,** and therefore its exact dollars (hence the ranges).
- **Thinking at High vs xhigh** for the same planner task (F2 ran at xhigh; no High run measured yet).
- **Per-subagent cost within a model:** F2 attributes by model only.

Signed: claude, 2026-12-03 (at lab `main` `9ddf66f`)
