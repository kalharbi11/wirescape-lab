# Claude usage metering, API pricing and subscription-eligible surfaces (as of 2026-11-28)

Source dates: the Anthropic docs pages fetched below carry no "last updated" date; I fetched all of them on 2026-11-28 and they reflect that day's state. Dated events inside them are noted. Unofficial sources are labelled UNOFFICIAL.

## (a) How subscription limits count tokens; plans, per-model limits, resets

### Takeaway
Max 5x ($100) and Ultra ($200, the renamed Max 20x) have a 5-hour limit (Ultra: none if verified), a weekly all-models limit and a separate weekly Fable limit. Anthropic publishes no token-weighting formula and no numeric caps. The only measurement I found (UNOFFICIAL, Dec 2025) says cache reads weigh almost nothing and cache writes weigh about 1x input, so the 0.1x API discount is not the right model. Anthropic's own docs only say cached re-reads are billed "at the cached token rate".

### Cited Findings
- Max is $100/month and gives 5x Pro usage every five hours and every week. It has a five-hour limit, a weekly limit across all models, and a separate weekly limit for Fable. The weekly reset is at a fixed time assigned to the account. Anthropic may add weekly/monthly caps or limits on specific models; service is not guaranteed. — [Support: What is the Max plan?](https://support.claude.com/en/articles/11049741-what-is-the-max-plan)
- Ultra is $200/month, "10 times the Pro plan's usage every week". The former Max 20x is now called Ultra, same price. Verified Ultra accounts have no five-hour limit (no "Current session" bar in Settings > Usage). Ultra has a weekly all-models limit plus a separate Fable weekly limit. — [Support: Ultra plan](https://support.claude.com/en/articles/17728952-what-is-the-ultra-plan); rename also in [search snippet of Max article](https://support.claude.com/en/articles/11049741-what-is-the-max-plan)
- Claude chat, Claude Code and IDE usage all count against the same shared limits. Wrap-up allowance: on Max, a small capped allowance to finish the current step after hitting the 5-hour limit, counted toward the weekly limit (rolling out gradually). — [Support: Use Claude Code with your plan](https://support.claude.com/en/articles/11145838-use-claude-code-with-your-pro-or-max-plan)
- Fable on Max/Ultra: "up to 50% of your weekly usage limits on Fable models at no extra cost". The 50% is not a bonus: Fable draws from the same weekly limit, "uses them faster than other models", and other models share that weekly limit. After the cap, Fable continues only via usage credits, or switch model. Pro: Fable is not in plan limits (credits only). — [Support: Fable models on your plan](https://support.claude.com/en/articles/15424964-claude-fable-5-on-your-plan); "Fable models use your usage limits faster than other Claude models" — [Support: Fable 5.2 launch offer](https://support.claude.com/en/articles/17506494-claude-fable-5-2)
- Weekly-limit history: a May 13 to Aug 31, 2026 promotion raised Claude Code weekly limits 50% (5-hour limits unaffected) — [Support: May-July 2026 weekly limits promotion](https://support.claude.com/en/articles/15910845-claude-code-may-july-2026-weekly-limits-promotion) (title says May-July; the end date varies by snippet; one third-party summary says it ended 2026-09-13 leaving limits 25% above the pre-May level, UNOFFICIAL and unverified).
- Shared pool: when a model-family message appears ("You've hit your Opus limit" / "Sonnet limit") switching to another family keeps you working; "session limit"/"weekly limit" messages are shared across all models and `/model` cannot restore access. — [Claude Code costs doc](https://code.claude.com/docs/en/costs) ("When a developer asks about a limit"). So per-family Opus/Sonnet caps exist as an error state, but neither the Max nor the Ultra support article lists them as published limits.
- Cache handling, official wording: Claude Code "re-reads that history at the cached token rate, so a one-line question in a session that has been open all day still draws usage for the whole conversation"; a cache miss after the TTL "reprocesses your full context". No numeric weight is given. — [Claude Code costs doc](https://code.claude.com/docs/en/costs)
- Cache handling, measurement (UNOFFICIAL, single experiment, posted 2025-12-18, derived from `anthropic-ratelimit-unified-5h-utilization` response headers): cache creation of 4,325 tokens moved 5-hour utilization by 0.00026264, about 1.0x standard input weight (not 1.25x); a cache read moved it by 5.45e-07, which the author attributes to the 3 input + 1 output dummy tokens, so cache reads are "effectively free"; output about 5x input. The author notes the method may conflict with Anthropic terms. — [gist by andrew-kramer-inno](https://gist.github.com/andrew-kramer-inno/34f9303a5cc29a14af7c2e729b676fc9). Measured in Dec 2025 on older models; not re-verified for Opus 5.5 / Sonnet 5.5 / Fable 5.2.
- Claude.ai help says cached portions of Projects content count less against limits than new content (claude.ai chat, not Claude Code). — [Usage limit best practices](https://support.claude.com/en/articles/9797557-usage-limit-best-practices) (via search summary; not fetched in full)
- Usage credits ("extra usage"): Pro/Max/Ultra can keep working past a session or weekly limit; billed at standard API rates; monthly spend cap, auto-reload, alerts; used by chat and Claude Code terminal; Cowork excluded. Session and weekly resets are unchanged by credits. Credits bought on or after 2026-12-07 generally expire 12 months after purchase (earlier ones do not). — [Support: usage credits](https://support.claude.com/en/articles/12429409-extra-usage-for-paid-claude-plans)
- Fable limit reset (what the owner's "resets until March" is): a reset restores only the Fable usage counted in the weekly limit (other models' usage stays), and fully refills the five-hour window if the account has one. It does not raise limits, can be used any time (not only at the limit), and is not transferable and lost on cancel/downgrade. Max, Ultra and premium Team seats get 1 reset (<6 months as paying subscriber), 2 (6-12 months) or 3 (>12 months), measured from the first paid bill. Tenure-based resets expire 2027-03-08 11:59 pm PT. Use: Settings > Usage > "Limit resets" > "Reset for free". Eligibility needed paid billing before 2026-11-09 10:00 am PT. — [Support: Fable 5.2 launch offer](https://support.claude.com/en/articles/17506494-claude-fable-5-2). The Max article also says "Where available, a limit reset can return your five-hour or weekly limit to full".
- Fable pricing/plan history: Fable 5 promo (50% of weekly limit free) ended 2026-07-19; Fable 5 then moved to usage credits on Pro/standard seats. — [Support: Fable on your plan](https://support.claude.com/en/articles/15424964-claude-fable-5-on-your-plan)
- Included API credits (Oct 2026): Max includes $100/month and Ultra $200/month of Claude API credits, claimable by linking a Console organization. They cover the Claude API, Managed Agents, the Agent SDK and playground; they do not cover Claude Code or extra usage in the Claude apps; they expire at the end of each billing cycle with no rollover; new subscribers can claim after 7 days; they do not change plan limits. — [Platform docs: API credits for Max, Ultra, Team](https://platform.claude.com/docs/en/about-claude/api-credits-for-subscribers)

### Inferences
- The trial's 595M cache reads vs 15% of the weekly allowance is consistent with cache reads being heavily discounted in the meter; if they counted at full input weight, 604M tokens in 6.3 h would likely have used far more. This is inference only: Anthropic gives no weights and the one measurement is old.
- If the 15% figure is roughly linear, the allowance is about 6-7 such trials per week (each 6.3 h); the owner can calibrate better with `rate_limits.seven_day.used_percentage` before/after.
- Fable's "50% of weekly limit" plus "uses limits faster" means the owner's mostly unused Fable bar is a separate meter, but it shares the weekly pool with other models per the Fable article (the Max article says "separate weekly limit for Fable"; the two wordings are not fully reconciled).

### Gaps
- No official token-type weights (input/output/cache read/write) and no official per-model weighting factors (Haiku vs Sonnet vs Opus vs Fable) for plan limits. Not published.
- No numeric 5-hour/weekly token or message caps for Max/Ultra in any official source fetched (older "hours per week" numbers are 2025 estimates).
- Opus-specific and Sonnet-specific weekly caps: error messages imply they exist, support articles do not list them.
- Anthropic's Max help page for per-model weighting returned nothing; `support.claude.com/en/articles/11014257` returned 404.

## (b) API list prices (USD per million tokens)

### Takeaway
Opus 5.5 $4 in / $20 out; Sonnet 5.5 $2 / $10; Haiku 5.5 $0.10 / $0.50 (up to 100k-token prompts, then $0.50 / $2.50); Fable 5.2 $8 / $40. Cache reads are 0.05x on Opus 5.5 and Sonnet 5.5, 0.025x on Fable 5.2, and 0.1x on Haiku 5.5.

### Cited Findings (all from [Anthropic pricing page](https://platform.claude.com/docs/en/about-claude/pricing), fetched 2026-11-28)
| Model | Input | 5m write | 1h write | Cache read | Output | Batch in/out |
|---|---|---|---|---|---|---|
| Fable 5.2 | 8 | 10 | 16 | 0.20 (0.025x) | 40 | 4 / 20 |
| Opus 5.5 | 4 | 5 | 8 | 0.20 (0.05x) | 20 | 2 / 10 |
| Sonnet 5.5 | 2 | 2.50 | 4 | 0.10 (0.05x) | 10 | 1 / 5 |
| Haiku 5.5, prompt <=100k | 0.10 | 0.125 | 0.20 | 0.01 | 0.50 | 0.05 / 0.25 |
| Haiku 5.5, prompt >100k | 0.50 | 0.625 | 1.00 | 0.05 | 2.50 | 0.25 / 1.25 |
- Long context: Claude 4.6+ models except Haiku 5.5 include the full 1M window at standard rates (no premium). Haiku 5.5 is priced per request by prompt length, where the length counts cache reads and writes, so a request over 100k pays the higher rates even on cache hits. (Same page)
- Batch API: 50% off input and output; stacks with caching multipliers; not available with fast mode. (Same page)
- Fast mode (up to 2.5x output speed): Fable 5.2 $16 in / $80 out; Opus 5.5 $8 / $40; cache multipliers apply on top; separate cache from standard speed. Not listed for Sonnet 5.5 or Haiku 5.5. (Same page; [Claude Code prompt caching doc](https://code.claude.com/docs/en/prompt-caching))
- Multipliers: 5m write 1.25x, 1h write 2x input. Data-residency `inference_geo: "us"` adds 1.1x. Claude 4.7+ tokenizer yields about 30% more tokens for the same text than older models. (Same page)
- Managed Agents add $0.08 per session-hour of `running` time on top of tokens. (Same page)
- Claude Code estimates cost at list price client-side; the figure "may differ from your actual bill". — [Claude Code costs](https://code.claude.com/docs/en/costs)

### Trial cost on the API (595M cache read, 7.4M 1h cache write, 1.05M output)
Uncached input (about 0.55M by subtraction of the stated figures from 604M) is ignored: it is tiny. Arithmetic, $ per MTok x MTok:
- All Fable 5.2: read 595 x 0.20 = 119.00; write 7.4 x 16 = 118.40; output 1.05 x 40 = 42.00; **total $279.40**
- All Opus 5.5: read 595 x 0.20 = 119.00; write 7.4 x 8 = 59.20; output 1.05 x 20 = 21.00; **total $199.20**
- All Sonnet 5.5: read 595 x 0.10 = 59.50; write 7.4 x 4 = 29.60; output 1.05 x 10 = 10.50; **total $99.60**
- All Haiku 5.5, if every request is <=100k prompt: read 595 x 0.01 = 5.95; write 7.4 x 0.20 = 1.48; output 1.05 x 0.50 = 0.525; **total $7.96**
- All Haiku 5.5, if every request is >100k prompt: read 595 x 0.05 = 29.75; write 7.4 x 1.00 = 7.40; output 1.05 x 2.50 = 2.625; **total $39.78**
- Notes: with 5-minute writes instead of 1h, write cost falls by 37.5% (Opus 5.5: 7.4 x 5 = 37.00, total $177.00). A mixed Opus/Sonnet fleet falls between $99.60 and $199.20. Batch is not usable for interactive agent sessions. Cache reads are about 60% of the Opus total ($119 of $199.20).
- Compared with the plan: the owner used about 15% of one week's Max allowance for what would be roughly $100-200 at API list prices. Whether that is cheaper depends on the plan price ($100 or $200/month), so the trial cost about $15-30 of subscription value if the allowance is fully used (inference; the weekly allowance is not a published dollar figure).

### Gaps
- Pricing page has no "last updated" date. Opus 5.5 and Sonnet 5.5 are the priced versions; Opus 5.5's cache read ($0.20) equals Fable 5.2's.

## Prompt caching mechanics

### Takeaway
Two TTLs (5m default, 1h at 2x write price); 512-token minimum on the 5.x models; cache is per model and exact-prefix, never shared across organizations, and in Claude Code effectively scoped to one machine and directory. On a subscription the main conversation gets 1h; subagents get 5m by default.

### Cited Findings
- TTL: 5 minutes (default, hits refresh it at no cost) or 1 hour (`"ttl":"1h"`); 1h entries must precede 5m entries; reads cost the same either way; break-even is one read for 5m and two for 1h. — [Prompt caching docs](https://platform.claude.com/docs/en/build-with-claude/prompt-caching), [pricing](https://platform.claude.com/docs/en/about-claude/pricing)
- Minimum cacheable prompt: 512 tokens for Fable/Mythos 5.x, Opus 5.5, Opus 5, Sonnet 5.5, Haiku 5.5; 1,024 for Opus 4.8, Sonnet 5/4.6/4.5; 4,096 for Opus 4.6/4.5, Haiku 4.5. — [Prompt caching docs](https://platform.claude.com/docs/en/build-with-claude/prompt-caching)
- Invalidation: hierarchy is tools, then system, then messages; a change at one level invalidates it and all later levels. Tool definition changes invalidate everything; `tool_choice` and adding/removing images invalidate tools and system; switching models starts a new cache; the fast/standard speed setting changes the cache; exact 100% prefix match required. — same docs
- Sharing: never shared across organizations; workspaces are isolated on the first-party API; a cache entry becomes available only after the first response begins, so parallel requests sent at once may miss. — same docs
- Claude Code: cached prefix is invalidated by `/model` switches (including `opusplan` and skill `model:` overrides), effort changes on older models (kept on Fable 5.1+, Opus 5.5, Sonnet 5.5, Haiku 5.5), fast mode toggles, MCP tool-list changes when tool search is off, compaction, image pruning and Claude Code upgrades. Editing CLAUDE.md, permission mode, output style and skills do not invalidate it. — [Claude Code prompt caching](https://code.claude.com/docs/en/prompt-caching)
- Sharing in Claude Code: the cache is effectively scoped to one machine and directory (system prompt embeds memory paths and working directory). Parallel sessions in the same directory can read each other's cache; different directories miss. A subagent has its own system prompt and tools so it does not read the parent's cache; a fork inherits the parent's prefix and reads it. Workflow fan-outs hold all but the first agent up to 5 s so they can read the first agent's cache. — same page
- TTL on subscriptions: main conversation (interactive, `-p`, Agent SDK turns) gets 1h on a Claude subscription within plan usage, 5m on usage credits, API key or cloud provider. Everything else (subagents, workflows, in-process teammates, forks, compaction, titles) gets 5m, except a few server-controlled helper requests. Override with `CLAUDE_CODE_PROMPT_CACHE_TTL` / `promptCacheTtl` (main) and `CLAUDE_CODE_SUBAGENT_PROMPT_CACHE_TTL` / `subagentPromptCacheTtl` (others), or `ENABLE_PROMPT_CACHING_1H=1` / `FORCE_PROMPT_CACHING_5M=1`; need Claude Code v2.1.242+. Verify with `claude -p "hello" --output-format json` and read `usage.cache_creation.ephemeral_1h_input_tokens`. — same page
- Because Claude Code API-key sessions default to 5m TTL, an API-billed trial would need `promptCacheTtl=1h` to match the 1h-write arithmetic above. — same page

### Gaps
- Whether Claude Code cloud sessions use 1h TTL is not stated on the pages fetched.

## (c) Which surfaces may draw on the subscription

### Takeaway
Interactive Claude Code (CLI, desktop, IDE, cloud sessions) uses plan limits. As of 2026-11-28 Anthropic's support page says `claude -p` and the Agent SDK signed in with a plan still draw from subscription limits (a planned separate-credit scheme was paused 2026-06-15). Third-party developers may not route their users through subscription credentials, but a person using their own subscription in unmodified Claude Code is allowed.

### Cited Findings
- Policy text: "OAuth authentication is intended exclusively for purchasers of Claude Free, Pro, Max, Ultra, Team, and Enterprise subscription plans and is designed to support ordinary use of Claude Code and other native Anthropic applications." Developers building products, "including those using the Agent SDK, should use API key authentication". "Anthropic does not permit third-party developers to offer Claude.ai login into their own applications, or to route requests through Free, Pro, Max, or Ultra plan credentials on behalf of their users"; credentials may not be collected or intermediated. This does not stop "an end user from signing in to the unmodified Claude Code binary with their own Claude subscription". "Advertised usage limits for Pro, Max, and Ultra plans assume ordinary, individual usage of Claude Code and the Agent SDK." Anthropic can enforce without notice. — [Claude Code legal and compliance](https://code.claude.com/docs/en/legal-and-compliance)
- Agent SDK / `claude -p`: support page states (update 2026-06-15) "We've paused the previously-announced changes to Claude Agent SDK usage... nothing has changed", and that Agent SDK, `claude -p` and third-party apps still draw from subscription limits when signed in with your plan. Update 2026-10-07 adds the monthly API credits, with "Nothing changes for your plan". GitHub Actions is not mentioned there. — [Support: Use the Claude Agent SDK with your Claude plan](https://support.claude.com/en/articles/15036540-use-the-claude-agent-sdk-with-your-claude-plan)
- Earlier 2026 background (secondary): Feb 2026 Anthropic clarified a ban on third-party harnesses using subscription logins — [The Register, 2026-02-20](https://www.theregister.com/2026/02/20/anthropic_clarifies_ban_third_party_claude_access); a May 2026 announcement of a separate Agent SDK credit (about $200 for Max 20x, from June 15) covering `claude -p`, GitHub Actions and third-party apps was reported by [VentureBeat](https://venturebeat.com/ai/anthropic-reinstates-openclaw-and-third-party-agent-usage-on-claude-subscriptions-with-a-catch/) (UNOFFICIAL summary via search snippet), and was then paused per the official page above.
- claude-code-action: README usage doc lists `anthropic_api_key` or `claude_code_oauth_token` as alternatives, plus workload identity federation, Bedrock and Vertex. It does not mention `setup-token`, subscription use or billing. — [claude-code-action usage.md](https://github.com/anthropics/claude-code-action/blob/main/docs/usage.md)
- If `ANTHROPIC_API_KEY` is set in the environment Claude Code uses it instead of the subscription and bills API rates; `claude logout`/`login` or `/status` shows which auth is active. — [Support: Use Claude Code with your plan](https://support.claude.com/en/articles/11145838-use-claude-code-with-your-pro-or-max-plan)
- Cloud sessions: "share rate limits with all other Claude and Claude Code usage within your account"; running tasks in parallel consumes limits proportionally. — [Claude Code on the web](https://code.claude.com/docs/en/claude-code-on-the-web) (search snippet; not fetched in full)
- Session-scoped scheduled tasks (`/loop`), cross-session messages, goal check-ins and subagents/workflows each add requests that send full context and draw on usage even while idle. — [Claude Code costs](https://code.claude.com/docs/en/costs)

### Inferences
- A Max owner running their own GitHub Actions with `CLAUDE_CODE_OAUTH_TOKEN` generated by `claude setup-token` is not explicitly addressed by any page I fetched. It is their own account, unmodified action, but it is automation; the official page that would settle it (support GitHub Actions article) was not found. Treat as unconfirmed and low-risk-to-ask rather than explicitly allowed.
- A harness that spawns many Claude Code CLI processes under the owner's own login on the owner's own machines/cloud sessions fits "ordinary, individual usage" less clearly as the number of agents grows; no numeric threshold is published.

### Gaps
- No official statement found on GitHub Actions + subscription token, `claude setup-token` terms, or routines/scheduled cloud tasks metering.
- Whether the $100/$200 API credits can fund `claude-code-action` is unclear: they list "Claude Code: No" but "Agent SDK: Yes", and the action runs Claude Code.

## Observability

### Takeaway
`/usage` (plan bars, session tokens by model, cache hit line), status-line JSON `rate_limits`, local JSONL transcripts and OpenTelemetry cover observation. No public API for remaining plan quota was found beyond the status-line fields.

### Cited Findings
- `/usage` shows plan usage bars, per-session cost estimate, per-model tokens including cache read/write, attribution by skill/subagent/plugin/MCP, 24 h / 7 d toggle (local history only), and, from v2.1.251, a `Prompt cache (main)` hit-rate line. `/cost` is not covered in the current docs (the costs page documents `/usage`). — [Claude Code costs](https://code.claude.com/docs/en/costs)
- Status-line stdin JSON includes `rate_limits.five_hour.used_percentage` and `.resets_at`, `rate_limits.seven_day.used_percentage` and `.resets_at` (Pro/Max/Ultra only, after first API response), `cost.total_cost_usd`, `context_window.current_usage` with `cache_read_input_tokens`, and a `prompt_cache` object. A Fable-specific weekly field is not listed in the fields I grepped. — [Status line docs](https://code.claude.com/docs/en/statusline)
- OpenTelemetry export reports tokens (including cache read/creation) per user and session on any setup. `/context` shows what fills context. — [Claude Code costs](https://code.claude.com/docs/en/costs), [prompt caching](https://code.claude.com/docs/en/prompt-caching)
- `claude -p ... --output-format json` returns `usage.cache_creation` split by TTL. — [prompt caching](https://code.claude.com/docs/en/prompt-caching)
- Unofficial: local session logs in `~/.claude/projects/` record per-session input, output, cache creation, cache read tokens and model (source: search summary of third-party guide; `ccusage` not verified by me).

### Gaps
- `ccusage` and similar tools not fetched; no official API endpoint to read remaining quota (the `/usage` endpoint is rate limited per the costs page).

## Model choice economics

### Takeaway
Sonnet 5.5 is half the price of Opus 5.5 and has reported coding scores at or above it; Haiku 5.5 is about 1/20 of Sonnet 5.5 on input. Anthropic's Claude Code guidance: Sonnet for most coding and for agent teammates, Opus for complex reasoning, Haiku for simple subagents.

### Cited Findings
- Release dates: Opus 5.5 2026-09-22, Sonnet 5.5 2026-09-28, Haiku 5.5 2026-10-07. — [DeepLearning.AI The Batch](https://www.deeplearning.ai/the-batch/claude-fills-out-its-model-family/) (via search summary)
- Sonnet 5.5 Terminal-Bench 4.0: 70.6% vs Opus 5.5 66.4% (Anthropic self-reported); Artificial Analysis 63.6% vs 59.6% (independent, pre-release build). — [Anthropic: Claude Sonnet 5.5](https://www.anthropic.com/claude-sonnet-5-5), [Decrypt](https://decrypt.co/379482/anthropic-claude-sonnet-5-5-release) (search summaries; not fetched in full)
- Claude Code guidance: Sonnet for most coding, Opus for complex architecture and multi-step reasoning, `model: haiku` for simple subagents; "Use Sonnet for teammates"; agent teams use about 7x more tokens than standard sessions in plan mode; thinking cannot be turned off on Opus 5.5, Sonnet 5.5, Haiku 5.5 or Fable. Subagents inherit the session model. Enterprise average about $13 per developer per active day (90% under $30). — [Claude Code costs](https://code.claude.com/docs/en/costs)

### Gaps
- No published relative plan-usage weights per model; Haiku 5.5 and Opus 5.5 SWE-bench numbers not verified; Fable 5.2 coding benchmark not fetched.
