# Efficient autonomous coding-agent workflows: evidence and practice (as of 2026-11-28)

## Opus review (2026-11-28)
Spot-checked three headline numbers at the Anthropic posts on 2026-11-28; all correct as written: agents ~4x and multi-agent ~15x chat tokens; solo $9 / 20 min vs full harness $200 / 6 h ("over 20x more expensive") and V2 harness $124.70 / 3 h 50 min; C compiler 16 agents, nearly 2,000 sessions over two weeks, 2B input + 140M output tokens, just under $20,000, 100,000-line compiler. Corrections and fills:
- **Cache price ratios (gap filled):** cache hits cost 0.025x input on Fable 5.2, 0.05x on Opus 5.5 and Sonnet 5.5, 0.1x on Haiku 5.5; 5-minute writes 1.25x, 1-hour writes 2x input (pricing page).
- **`crossSessionInbound: hold` (scope corrected):** it covers only messages from your other Claude Code sessions. No page says it holds GitHub/CI events delivered by PR-activity subscriptions, so it is not a documented CI-webhook damper.
- **Scheduled-task GitHub triggers** fire only on Pull request, Release and Issue events (no check-run/workflow-run), so "fire when CI finishes" needs an API trigger called from CI.
Still unverified: advisor blog benchmark figures (blog not re-fetched); Cursor, Stripe, Spotify and OpenAI figures (secondary).

Scope note: about 25 searches and fetches. Several primary hosts were not reachable from this session (cursor.com, stripe.dev, openai.com, the-decoder.com did not resolve). Those items rest on search-result summaries and are marked "(secondary)". Anthropic posts and code.claude.com docs were read directly unless marked. Figures come from the sources, not from me.

## Q1. What Anthropic has published on long-running and multi-agent work

### Takeaway
Anthropic's own guidance says multi-agent costs about 15x a chat and fits parallel, breadth-first work, not tightly coupled coding. For long runs it recommends state held outside the context (feature list, progress file, git, tests), one task per fresh session, and an independent evaluator. It also says to simplify the harness as models improve.

### Cited Findings
- Agents use about 4x the tokens of chat, and multi-agent systems about 15x. Multi-agent (Opus 4 lead, Sonnet 4 subagents) beat single-agent Opus 4 by 90.2% on an internal research eval. — [Multi-agent research system](https://www.anthropic.com/engineering/multi-agent-research-system) [verified (4x, 15x): https://www.anthropic.com/engineering/multi-agent-research-system]
- Same post: token usage alone explained about 80% of BrowseComp variance (three factors explained 95%). Upgrading to Sonnet 4 beat doubling the Sonnet 3.7 token budget. — [same](https://www.anthropic.com/engineering/multi-agent-research-system)
- Same post, when it pays: valuable tasks, heavy parallelism, information exceeding one context, many tools. Weak fit when agents share context or have many dependencies; "most coding tasks" are in that group. — [same](https://www.anthropic.com/engineering/multi-agent-research-system)
- Same post, effort scaling written into prompts: simple fact-finding 1 agent with 3-10 tool calls; comparisons 2-4 subagents; complex research 10+ subagents. Early versions spawned 50 subagents for simple queries. — [same](https://www.anthropic.com/engineering/multi-agent-research-system)
- Same post, state: the lead saves its plan to external memory because context past 200K gets truncated. Agents pass lightweight references (not content) to the coordinator, summarize finished phases, and spawn fresh subagents with clean context plus a handoff when limits approach. — [same](https://www.anthropic.com/engineering/multi-agent-research-system)
- Same post, evaluation: one LLM-judge prompt scoring 0.0-1.0 plus pass/fail was most consistent. About 20 test queries were enough to see large effects (a prompt change moved success from 30% to 80%). End-state evaluation beats per-turn checks for stateful agents. — [same](https://www.anthropic.com/engineering/multi-agent-research-system)
- Long-running harness: the initializer session runs once and creates a feature list (over 200 items, all failing, JSON because the model corrupts it less than Markdown), `init.sh`, a progress file and an initial git commit. Every later coding session starts from the same system prompt and harness, reads the progress file, git log and feature list, does ONE feature, commits, and writes a summary. — [Effective harnesses for long-running agents](https://www.anthropic.com/engineering/effective-harnesses-for-long-running-agents)
- Same post: failure modes were premature "done" claims, broken inherited state and features marked complete without real testing. Fixes: coding agents may change only the status field, run an end-to-end check at session start, and test through browser automation "as a human user would", not unit tests or curl alone. — [same](https://www.anthropic.com/engineering/effective-harnesses-for-long-running-agents)
- Same post: compaction "doesn't always pass perfectly clear instructions to the next agent"; structured artifacts carry state across fresh windows more reliably. Open question it lists: whether one general agent beats specialised testing/QA/cleanup agents. — [same](https://www.anthropic.com/engineering/effective-harnesses-for-long-running-agents)
- Context engineering: context rot is gradual, not a cliff, and appears in all models; context is a finite resource. Recommends just-in-time retrieval (keep paths, load on demand), compaction tuned for recall, clearing old tool results as the lightest compaction, and structured note-taking (NOTES.md, to-do lists). — [Effective context engineering](https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents)
- Same post: subagents may spend tens of thousands of tokens exploring but return only about 1,000-2,000 tokens to the lead. Keep tool sets minimal; start with a minimal prompt on the best model, add instructions from observed failures. — [same](https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents)
- Independent measurement of context rot: Chroma tested 18 models (incl. GPT-4.1, Claude 4, Gemini 2.5, Qwen3) on simple tasks and found performance grows less reliable as input grows; distractors hurt more at length (July 2025). — [Chroma via search summary](https://trychroma.com/research/context-rot) (secondary; I did not open the report)
- Harness design for long-running app development (planner / generator / evaluator, March 2026): solo Opus 4.5 run took 20 min and $9; the full three-agent harness took 6 h and $200 ("over 20x more expensive"). After Opus 4.6, the harness was simplified (sprints removed, evaluator moved to one end-of-run pass) and a DAW run took 3 h 50 min and $124.70. Phase costs: planner $0.46 (4.7 min), build rounds $71.08 / $36.89 / $5.88, QA rounds $3.24 / $3.09 / $4.06. No token counts reported. — [Harness design for long-running apps](https://www.anthropic.com/engineering/harness-design-long-running-apps) [verified (solo $9/20 min, full $200/6 h, V2 $124.70/3 h 50 min, QA rounds): https://www.anthropic.com/engineering/harness-design-long-running-apps]
- Same post: Sonnet 4.5 showed "context anxiety", so resets with handoff were needed and "compaction alone wasn't sufficient"; Opus 4.5 largely removed that behaviour so resets were dropped. The evaluator "is worth the cost when the task sits beyond what the current model does reliably solo." — [same](https://www.anthropic.com/engineering/harness-design-long-running-apps)
- Same post, evaluator catches: sprint contracts (generator proposes what it will build and how success is verified; evaluator agrees) had 27 criteria for one sprint; the evaluator failed specific items with file-and-line detail (rectangle fill tool only placed tiles at drag endpoints; a delete handler with a wrong condition; a route ordering bug returning 422). In the DAW run QA flagged clips that could not be dragged and audio recording that was stub-only. — [same](https://www.anthropic.com/engineering/harness-design-long-running-apps)
- Same post (via search summary): agents tend to overrate their own work; a separate, skeptical evaluator is far more tractable than making the generator self-critical. — [InfoQ coverage](https://www.infoq.com/news/2026/04/anthropic-three-agent-harness-ai) (secondary)
- C compiler project (Carlini, 5 Feb 2026): 16 parallel Opus 4.6 agents, about 2,000 Claude Code sessions over two weeks, about 2 billion input and 140 million output tokens, just under $20,000, roughly 100K-line Rust compiler. Orchestration was a bash `while true` loop launching a fresh session per iteration in a fresh container; no orchestrator agent; tasks claimed by lock files in `current_tasks/` through git; agents told to keep READMEs and progress files. — [Building a C compiler](https://www.anthropic.com/engineering/building-c-compiler) [verified (16 agents, ~2,000 sessions, 2 weeks, 2B in / 140M out, just under $20,000, 100,000 lines): https://www.anthropic.com/engineering/building-c-compiler]
- Same post, context hygiene: print only a few lines, write logs to files, make errors greppable on one line, precompute summary stats, add a `--fast` deterministic 1-10% test sample because agents are "time blind". Tests were the main steering mechanism; CI added late because new features kept breaking old ones. When one big task (Linux kernel) made all agents collide, a GCC oracle plus delta debugging split it into parallelisable pieces. — [same](https://www.anthropic.com/engineering/building-c-compiler)
- Building Effective Agents: workflows (predefined code paths) suit well-defined tasks; agents suit open-ended problems. Start with the simplest solution; agents trade cost and latency for performance and risk compounding errors; framework abstractions hide prompts and complicate debugging. — [Building effective agents](https://www.anthropic.com/engineering/building-effective-agents)
- Code execution with MCP: moving tool calls into code cut one example from 150,000 to 2,000 tokens (98.7%); intermediate results stay in the execution environment, the model sees only what is logged; loops and conditionals run in code instead of repeated model turns. — [Code execution with MCP](https://www.anthropic.com/engineering/code-execution-with-mcp)
- Claude Code docs, average cost: about $13 per developer per active day, $150-250 per month, under $30 per active day for 90% of users (enterprise deployments). — [Manage costs](https://code.claude.com/docs/en/costs)

### Inferences
- The trial's 98.6% cache-read share is the expected result of the Claude Code design (full history re-sent each request). Anthropic's own long-run examples avoid it by ending sessions and restarting from files, not by compacting one huge session.
- Anthropic's long-run harnesses all keep durable state in files and git and treat the session as disposable. The 133K-to-660K coordinator chat that never compacted is the opposite pattern.
- The planner/generator/evaluator post shows cost is dominated by the build phase (about 58% in the DAW run: $71.08 of $124.70), and the evaluator is cheap by comparison (about $3-4 per round). Review is not the main spend.

### Gaps
- No Anthropic post found giving tokens per merged PR or per task for a team fleet.
- (Filled by Opus review) Cache-read price ratio versus fresh input: 0.025x Fable 5.2, 0.05x Opus 5.5 / Sonnet 5.5, 0.1x Haiku 5.5. [verified: https://platform.claude.com/docs/en/about-claude/pricing]
- The "Lessons from building Claude Code: prompt caching is everything" post redirected (claude.dev) and was not read.

## Q2. Hierarchy depth: does adding layers reduce or increase tokens?

### Takeaway
No source shows deeper trees saving tokens. The measured and documented evidence says token use scales with the number of contexts and turns, and coordination adds cost and error on sequential work. Practitioners converge on flat planner/worker designs, or scripts with models at the leaves.

### Cited Findings
- Google/MIT study, 180 configurations, five architectures: every multi-agent variant degraded sequential-reasoning performance by 39-70%; parallelisable tasks gained (Finance-Agent +81%). Independent agents without checking amplified errors 17.2x; centralised orchestration held it to 4.4x. Coordination showed diminishing or negative returns once the single-agent baseline exceeded about 45%. — [arXiv 2512.08296](https://arxiv.org/abs/2512.08296) (via search summary; v1 and v2 differ on fit statistics, R-squared 0.373 versus 0.524). This study measures accuracy, not token cost directly.
- Claude Code docs: agent teams use about 7x the tokens of a standard session (teammates in plan mode); each teammate has its own context and tokens scale roughly with team size. Docs advise Sonnet teammates, small teams, focused spawn prompts, and shutting teammates down when done. — [Manage costs](https://code.claude.com/docs/en/costs)
- Agent-teams docs: start with 3-5 teammates; "three focused teammates often outperform five scattered ones"; 5-6 tasks per teammate; tasks "too small" make coordination overhead exceed the benefit, "too large" risk wasted effort. No nested teams (teammates cannot spawn teammates). The lead sometimes starts implementing itself instead of waiting. Task status can lag because teammates fail to mark tasks complete. — [Agent teams](https://code.claude.com/docs/en/agent-teams.md)
- Cursor long-running experiments (Jan 2026, Wilson Lin): flat self-coordination failed (agents avoided hard tasks, made small safe changes). Fix was planners that spawn tasks (planners can spawn sub-planners recursively) and workers that own a task end to end without talking to each other; a judge decides at each cycle end whether to continue and the next cycle starts fresh to fight drift. Hundreds of workers pushed to one branch; a separate "integrator" role was dropped because it became a bottleneck. About 1M lines in a week for a browser. — [Cursor scaling agents via search summary](https://cursor.com/blog/scaling-agents) (secondary; page unreachable)
- Subagent summaries: 1,000-2,000 tokens returned from tens of thousands consumed, which is the "summaries in place of transcripts" design; the cost is that the lead cannot see the detail. — [Context engineering](https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents)
- Anthropic's multi-agent system noted that small changes to the lead agent can unpredictably change subagent behaviour. — [Multi-agent research](https://www.anthropic.com/engineering/multi-agent-research-system)

### Inferences
- Each extra layer is another long-lived context that re-reads its own history on every wake. A layer saves tokens only if it replaces transcripts with small summaries AND is woken rarely. In the trial the coordinator was woken 461 times at about 375K each, so adding a layer above it would add reads unless the new layer is woken far less often than the one it supervises.
- The "telephone" loss is documented only in the sense of the 1-2K summary and lead sensitivity; I found no measurement of detail loss per layer. This is reasoning, not a finding.
- Evidence favors: scripts or queues at the top (zero tokens), model workers at the leaves, at most one planning/review layer, and short sessions.

### Gaps
- No published token-versus-depth measurement for coding agents (two vs three vs four layers). Not found.
- The Cursor primary post and the July 2026 swarm post were not opened.

## Q3. Deterministic orchestration (scripts, state machines, queues, Ralph loops)

### Takeaway
Several primary sources move control flow into code: Claude Code's own dynamic workflows, Stripe's blueprints, Carlini's bash loop. The cost benefit is argued from the mechanism (no orchestrator context), with few direct per-PR dollar figures.

### Cited Findings
- Claude Code dynamic workflows: a JavaScript script orchestrates subagents; "the script" decides what runs next, intermediate results live in script variables, and "Claude's context holds only the final answer." Scale is dozens to hundreds of agents per run, up to 16 concurrent by default and 1,000 agents per run; runs are resumable and completed agents return saved results. Models can be set per stage. Docs warn a run can use meaningfully more tokens than conversation and flag runs above 25 agents or 1.5M projected tokens. — [Dynamic workflows](https://code.claude.com/docs/en/workflows.md)
- Same docs: agents in a fan-out can share the prompt cache if model, effort, agent type, tools, schema and working directory match; the runtime staggers starts by up to 5 s so siblings read the first agent's cache. Workflow and subagent cache TTL defaults to 5 minutes (1 hour via `subagentPromptCacheTtl`). — [Dynamic workflows](https://code.claude.com/docs/en/workflows.md)
- Carlini's loop: plain `while true` shell loop, fresh container per session, task claim by lock file, no orchestrator. About $20,000 for about 2,000 sessions, i.e. about $10 per session on average (my arithmetic from the two stated totals; tasks per PR not reported). — [Building a C compiler](https://www.anthropic.com/engineering/building-c-compiler)
- Stripe Minions (secondary): "blueprints" are workflows defined in code mixing deterministic nodes and agentic nodes; over 1,000 (later reported 1,300+) PRs merged per week, all human-reviewed; CI capped at two rounds per run; local lint under five seconds; built on a fork of Block's goose; validation against a suite counted at over three million tests. Part-1/2 posts are the primary source. — [InfoQ](https://www.infoq.com/news/2026/03/stripe-autonomous-coding-agents), [Stripe blog Part 2](https://stripe.dev/blog/minions-stripes-one-shot-end-to-end-coding-agents-part-2) (not opened). One summary notes the "deterministic nodes" wording could not be confirmed in Stripe's own text.
- Ralph loop (Huntley): one task per loop iteration, fresh context each time, plan/spec files carry state. Thoughtworks Radar lists it and says fresh context avoids quality decline "though at significant token cost". A Cursor forum guide claims about 5K tokens per iteration (an illustration, not a measurement). A dev.to post argues a rebuilt prompt each iteration defeats the cache. — [Thoughtworks Radar](https://www.thoughtworks.com/radar/techniques/ralph-loop), [Cursor forum guide](https://forum.cursor.com/t/ralph-cursor-guide/149998) (secondary). I found no measured cost per task for a Ralph loop.
- Spotify (secondary): agent runs inside deterministic verifiers (lint, compile, test) with a bounded number of retries; an LLM judge on the diff vetoed about a quarter of changes and the agent recovered in about half of those; over 1,500 merged PRs. Reports that the judge was later dropped as models improved are secondary and unconfirmed. — [Spotify Part 3](https://engineering.atspotify.com/2025/12/feedback-loops-background-coding-agents-part-3) (not opened), [InfoQ](https://www.infoq.com/news/2026/03/spotify-honk-rewrite)
- OpenAI "Harness engineering" (11 Feb 2026): about five months, a repository of about a million lines written entirely by Codex with no manually written code. Figures such as about 1,500 PRs and 3.5 PRs per engineer per day come only from a third-party summary and could not be confirmed. — [OpenAI](https://openai.com/index/harness-engineering/) (not opened), [summary](https://zby.github.io/commonplace/sources/harness-engineering-leveraging-codex-agent-first-world)

### Inferences
- The strongest cost mechanism is structural: a script has no context to re-read. The trial's coordinator spent about 375K cached tokens per call on control decisions that a queue/state machine could make for zero tokens (e.g. "CI green, merge", "lane idle, assign next issue").
- Fresh context per task is only cheap if the per-task prefix is small. Claude Code's cache is scoped to machine and directory, so each fresh session pays one cache write of its own prefix; keep CLAUDE.md small (docs say under 200 lines).

### Gaps
- No measured cost per task or per PR for Ralph-style loops found. Stripe, Spotify, Shopify and Ramp token costs per PR: none found (Shopify and Ramp not searched; call budget).
- OpenAI harness details (review gates, agent run length) not verified at the primary source.

## Q4. Event handling: avoiding per-event wake-ups

### Takeaway
Anthropic's docs name the trial's exact failure (idle sessions woken by messages, scheduled tasks and check-ins each resend full context). Practitioner patterns are filter first, debounce, queue, then a small model only for what survives. No source reports measured savings from a classifier gate.

### Cited Findings
- Claude Code docs, "why usage climbs in a long session": every request carries the full conversation (cache-read rate); session-scoped scheduled tasks, cross-session messages delivered to an idle session, and goal check-ins each start a new turn "sending your full context each time". A cache miss after the TTL reprocesses everything. `crossSessionInbound` can be set to `hold` (Opus review: this covers messages from your other Claude Code sessions only; no page extends it to GitHub PR-activity events) [verified: https://code.claude.com/docs/en/costs.md, https://code.claude.com/docs/en/cross-session-messaging.md]; goal check-ins are capped at three per goal between prompts and can be turned off (`CLAUDE_CODE_GOAL_CHECKIN_MINUTES=0`). — [Manage costs](https://code.claude.com/docs/en/costs)
- Same docs: `/clear` costs nothing; `/compact` on a large cold context is itself a large request (more costly after the TTL). Recommends compacting at natural breaks, not mid-task. — [Manage costs](https://code.claude.com/docs/en/costs), [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- Prompt-cache TTL: main conversation gets one hour only on a subscription within plan usage; with an API key or on usage credits it is five minutes; subagents and workflows default to five minutes. An idle session that is woken after the TTL pays a full uncached re-read. — [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- Hookdeck guidance: filter events at the provider/connection so unwanted events cost no tokens; put a queue in front of the agent because slow LLM calls exceed HTTP timeouts and cause retried duplicate runs. — [Hookdeck AI agents](https://hookdeck.com/docs/use-cases/ai-agents) (vendor docs)
- Practitioner posts: structural filter first (free), then a small model prompted to emit one label (urgent / relevant / ignore); trailing-edge debounce (about 3 s in one pipeline) to coalesce bursts; compare state snapshots and wake only on change. — [Towards AI](https://pub.towardsai.net/the-idle-agent-designing-ambient-event-driven-systems-that-wait-well-9317b9c13ccd), [DEV](https://dev.to/lars_winstand/i-stopped-building-daily-ai-digests-when-i-realized-they-were-just-prettier-spam-106i), [Hookdeck](https://hookdeck.com/webhooks/guides/webhooks-ai-agents-integration-patterns) (anecdotal)
- Workflow docs: a workflow script "pauses on its own only for permission prompts"; CI-style waits belong in the script, not in a model turn. — [Dynamic workflows](https://code.claude.com/docs/en/workflows.md)

### Inferences
- The trial's pattern (47-73% of heavy builder tokens spent waking a 200-400K context per CI webhook) matches what the docs describe. A script that polls `gh pr checks` or waits for the check conclusion, and only starts or resumes an agent when the result needs a decision (failure with logs, or review request), removes those turns entirely.
- A Haiku gate is unnecessary for most GitHub events: status, conclusion and labels are structured fields a script can test. A small model only adds value for ambiguous free text (review comments).
- A gate is not free either: a Haiku call that receives the big transcript still pays to read it; give it only the event and a short state file.

### Gaps
- No measured savings from a classifier gate or debounce for coding agents. Not found.
- The "Claude Code can be told to hold inbound events" setting was read; Opus review: the docs define it for messages "arriving from your other Claude Code sessions" only. A CI webhook delivered by a PR-activity subscription is not documented as covered. [could not verify that it is or is not covered in practice]

## Q5. Model routing: strong planner/reviewer, cheap executor, advisor, effort

### Takeaway
Published evidence supports strong-model planning with cheaper execution, with modest measured savings from Anthropic (about 12% on one benchmark) and larger reported figures from Cursor (secondary). A stronger model is cheaper overall only when it removes turns; Anthropic's own data shows tokens and turns, not price per token, drive cost.

### Cited Findings
- Advisor strategy (Anthropic, April 2026): a cheaper executor (Sonnet, Haiku) calls an Opus advisor when needed. Sonnet plus Opus advisor scored 2.7 points higher than Sonnet alone on SWE-bench Multilingual with 11.9% lower cost per task. Haiku plus advisor on BrowseComp: 41.2% vs 19.7% for Haiku alone, trailing Sonnet solo by 29% in score at 85% lower cost per task. Advisor output is short (about 400-700 tokens); calls can be capped with `max_uses`. All benchmarks are Anthropic's own. — [The advisor strategy](https://claude.com/blog/the-advisor-strategy) [could not verify: not re-fetched in Opus review]
- Claude Code advisor docs: advisor sees the full conversation and is billed at its own rates; "advisor model's own read of the conversation is not cached" so each call reprocesses the transcript. Toggling the advisor does not invalidate the main cache. Best for long tasks where most turns are routine and plan quality decides the outcome; adds little on short tasks. Pairings listed: Sonnet + Opus, Sonnet + Fable, Haiku + Opus, Opus + Opus for an independent check. Enable with `/advisor`, `advisorModel` or `--advisor`; subagents inherit it; advisor tokens count toward plan limits on a subscription. — [Advisor tool](https://code.claude.com/docs/en/advisor.md) [verified: https://code.claude.com/docs/en/advisor.md]
- Claude Code costs: use Sonnet for most coding, reserve Opus for architecture and multi-step reasoning; `model: haiku` for simple subagents; lower effort for simple tasks. Extended thinking is billed as output; it cannot be turned off on the 5.5 models and Fable. — [Manage costs](https://code.claude.com/docs/en/costs)
- Switching model or (on most models) effort mid-session invalidates the cache and forces a full uncached re-read. Effort changes keep the cache on Fable 5.1+, Opus 5.5, Sonnet 5.5, Haiku 5.5 (API key or subscription). `opusplan` toggles are model switches. — [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- Anthropic multi-agent research: Sonnet 4 upgrade gave a larger gain than doubling the Sonnet 3.7 budget, i.e. a better model can beat more tokens. — [Multi-agent research](https://www.anthropic.com/engineering/multi-agent-research-system)
- Harness post: a model upgrade (Opus 4.5 to 4.6) let Anthropic delete the sprint decomposition and cut the DAW run to $124.70 / 3 h 50 min; that is a design simplification, not a measured price-per-token comparison. — [Harness design](https://www.anthropic.com/engineering/harness-design-long-running-apps)
- Cursor agent-swarm economics, 20 July 2026 (secondary, primary not opened): frontier planner plus cheaper workers; cheapest reported run was an Opus 4.8 planner with Composer 2.5 workers at $1,339. Comparison baselines differ across outlets (a solo GPT-5.5 run at $10,565 in one report; Grok 4.5 solo at $1,928 in another). One analysis cites a worker-only spread of about 22.8x narrowing to about 7.9x once the planner is included. — [startuphub summary](https://www.startuphub.ai/ai-news/technology/2026/ai-agent-swarms-rethink-model-economics), [TechTimes](https://www.techtimes.com/articles/321660/20260727/cursor-agent-swarm-worker-fleet-dropped-9373-411-sqlite-test.htm), [Cursor post](https://cursor.com/en-US/blog/agent-swarm-model-economics) (unreachable). Treat the numbers as unverified.
- Cursor, Jan 2026 (secondary): each role should use the model suited to it; a general model beat a coding-tuned one as planner. — [Cursor scaling agents](https://cursor.com/blog/scaling-agents)

### Inferences
- The two quoted Anthropic numbers are small (about 12% cost cut), so routing alone will not close a 10x gap. Context length and wake count are the bigger levers in the trial's numbers.
- Putting the strongest model in a long-lived supervisory seat is the costly use of it: its cache-read cost per call scales with price per token times context. Advisor-style use (short, rare, small prompt) or per-task review sessions is the cheaper use. This is reasoning from the docs, not a published comparison.
- "Stronger model needs fewer turns" is supported qualitatively (Sonnet 4 vs doubled budget) but I found no published per-turn comparison between Opus and Sonnet on coding tasks.

### Gaps
- No primary measurement of Fable (top model) turns-per-task versus Opus. Not found.
- Cursor primary post unreachable; figures above are unverified.

## Q6. Prompt-cache-aware design

### Takeaway
Cache reads are the cheap path, but cost scales with context length times number of calls. Anthropic's guidance is to keep sessions short, keep prefixes stable, keep bulk output out of the main context, and clear between tasks.

### Cited Findings
- The cache matches the exact prefix; any change in the system prompt or tools recomputes everything after it. Order: system prompt and tool definitions, then project context (CLAUDE.md), then conversation. — [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- Cache-breaking actions: model switch, effort change (most models), fast mode toggle, adding or removing tool definitions (not when tool search defers MCP tools), compaction, image batches dropping, Claude Code upgrade. Cache-safe: file edits, CLAUDE.md edits, permission mode, skills, `/recap`, `/rewind`, subagents, advisor toggle. — [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- Cache is scoped to machine and directory (the prompt embeds working directory and memory paths); parallel sessions in the same directory can share a prefix, sequential sessions share only if the git status snapshot matches. For SDK fleets, docs point to moving auto-memory out of the system prompt to improve sharing. — [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- A forked subagent inherits the parent's prefix and reads its cache; a normal subagent starts with its own prefix and its own cache. — [Prompt caching](https://code.claude.com/docs/en/prompt-caching.md)
- `/usage` shows a `Prompt cache (main)` line (hit share, misses, likely cause) from v2.1.251/2.1.260; a statusline `prompt_cache` object exposes the same; `/usage` also attributes usage to skills, subagents, plugins and MCP servers and lists the heaviest loops. — [Manage costs](https://code.claude.com/docs/en/costs)
- Reduction tips from the docs: clear between tasks; keep CLAUDE.md under 200 lines and move workflow instructions to skills; prefer CLI tools (`gh`, etc.) over MCP; MCP tool definitions are deferred by default; a PreToolUse hook can cut a 10,000-line log to a few hundred tokens (test output trimmed to the last 100 lines); delegate verbose operations (tests, docs, logs) to subagents; specific prompts and plan mode avoid wasted exploration. — [Manage costs](https://code.claude.com/docs/en/costs)
- Context-handling in the C-compiler project: few lines of output, logs to files, greppable errors, precomputed statistics. Code execution with MCP: 150,000 to 2,000 tokens in one example. — [C compiler](https://www.anthropic.com/engineering/building-c-compiler), [Code execution with MCP](https://www.anthropic.com/engineering/code-execution-with-mcp)
- The Claude Code docs name idle compaction (`idleCompaction`) and prompt suggestions as background token uses; the latter reuses the cache. — [Manage costs](https://code.claude.com/docs/en/costs)

### Inferences
- Cache-read cost per session is roughly (calls) x (mean context). The trial's 461 calls x 375K is about 173M tokens for the coordinator alone; halving either factor halves that line. Only the second factor (context) is bounded by session design; the first (calls) by wake policy.
- Keeping a coordinator at a small, stable context needs the state outside it: a board file or issue list read fresh each time, not accumulated history.
- Per-session cache scope by directory means many parallel builders in different worktrees do not share prefixes; this is a small fixed cost per session, not per call.

### Gaps
- (Filled by Opus review) Cache read 0.025x (Fable 5.2), 0.05x (Opus 5.5, Sonnet 5.5), 0.1x (Haiku 5.5); writes 1.25x (5m) and 2x (1h) input. [verified: https://platform.claude.com/docs/en/about-claude/pricing]
- No published measured saving from "short sessions vs long sessions" beyond the docs' qualitative advice.

## Q7. How teams at scale run fleets of coding agents

### Takeaway
Reported fleets share a shape: one task per run, a sandbox or devbox, deterministic gates (lint, compile, tests, bounded CI rounds), human or agent review at the PR, and orchestration in code. Published cost-per-PR figures are rare.

### Cited Findings
- Stripe Minions (secondary): one-shot, unattended runs from Slack, bug reports or feature requests; blueprints mix deterministic and agentic steps; 1,000-1,300+ PRs per week, all human-reviewed; CI capped at two rounds. — [InfoQ](https://www.infoq.com/news/2026/03/stripe-autonomous-coding-agents)
- Spotify Honk (secondary): verification loop around each task, LLM judge on the diff, over 1,500 merged PRs; judge reportedly vetoed about a quarter. — [Spotify Part 3](https://engineering.atspotify.com/2025/12/feedback-loops-background-coding-agents-part-3)
- OpenAI harness engineering (Feb 2026): repository of about a million lines produced by Codex with no hand-written code over five months. Secondary figures unverified. — [OpenAI](https://openai.com/index/harness-engineering/)
- Cursor (secondary): hundreds of concurrent workers on one branch with planners and a periodic fresh-start judge cycle. — [Cursor](https://cursor.com/blog/scaling-agents)
- Anthropic C compiler: 16 agents, about 2,000 sessions, about $20,000, git-based locking, CI added late. — [C compiler](https://www.anthropic.com/engineering/building-c-compiler)
- Claude Code rate-limit sizing table for teams (TPM per user falls from 200-300K at 1-5 users to 10-15K at 500+), reflecting that few users are concurrent. — [Manage costs](https://code.claude.com/docs/en/costs)

### Inferences
- None of the fleets described keeps a long-lived top-level LLM supervisor holding context across many PRs; supervision is code (blueprints, loops, queues) plus per-PR review.
- The owner's "large companies cannot be wasting this much" point: I found no published figure that shows what they spend per PR, so the claim cannot be confirmed or refuted from public sources. The Anthropic cost page says costs of $13 per developer-day are typical for interactive use, which is a different regime from an autonomous multi-hour fleet.

### Gaps
- Shopify, Ramp: not searched. Token or dollar cost per PR for Stripe, Spotify, OpenAI, Cursor: not found.
- Typical session length and context size for these fleets: not published in what I read.

## Q8. Review quality with cheaper builders

### Takeaway
Independent evaluators and test-first gates catch false "done" claims in Anthropic's own reports, and are cheap relative to build cost. Evidence on cheap-builder plus strong-reviewer quality is thin and mostly vendor-reported.

### Cited Findings
- Harness post: the separate evaluator failed concrete contract criteria with file-and-line evidence in the Opus 4.5 run; in the DAW run QA found a stub-only recording feature. QA rounds cost $3-4 against $36-71 build rounds. Anthropic says the evaluator is worth its cost only when the task is beyond what the model does reliably solo. — [Harness design](https://www.anthropic.com/engineering/harness-design-long-running-apps)
- Long-running harness post: "premature victory" and unverified completion marks were the main failure modes; countered by a locked feature list and end-to-end tests. — [Effective harnesses](https://www.anthropic.com/engineering/effective-harnesses-for-long-running-agents)
- Multi-agent research post: an LLM judge with clear criteria matched human judgement best, but human testing still caught issues automation missed (e.g. SEO content farms preferred as sources). — [Multi-agent research](https://www.anthropic.com/engineering/multi-agent-research-system)
- Advisor tool is explicitly designed to be consulted "before declaring a task complete". Same-model pairing (Opus main plus Opus advisor) is listed for independent checks. — [Advisor tool](https://code.claude.com/docs/en/advisor.md)
- Spotify (secondary): judge vetoed about 25% of proposed changes, half recovered. Secondary reports that the judge was later dropped are unconfirmed. — [InfoQ](https://www.infoq.com/news/2026/03/spotify-honk-rewrite)
- Agent-teams docs: hooks `TaskCompleted` and `TeammateIdle` (exit code 2) can block completion with feedback, enabling deterministic gates on "done". — [Agent teams](https://code.claude.com/docs/en/agent-teams.md)
- Carlini: tests as the steering mechanism; a CI pipeline was added because new commits broke existing behaviour; GCC as an oracle for a task that would not parallelise. — [C compiler](https://www.anthropic.com/engineering/building-c-compiler)

### Inferences
- A deterministic gate (CI, golden tests, a required checklist) catches false "done" at near-zero token cost; an LLM reviewer is best reserved for what tests cannot express (design fit, contract compliance).
- Per-review cost is small when the reviewer reads a diff and a pinned evidence list in a fresh session. It becomes costly only if the reviewer is a long-lived session or is woken per event.

### Gaps
- No controlled study found comparing false-"done" rates of Sonnet vs Opus builders, or reviewer-model strength vs catch rate.
- No measurement of review cost as a share of total spend in a fleet.

## Cross-cutting summary of numbers (for the report writer)
- 4x (agent) and 15x (multi-agent) tokens versus chat: Anthropic, June 2025 post.
- Token usage explains about 80% of BrowseComp variance: same post.
- Agent teams about 7x tokens of a standard session: Claude Code costs page.
- Solo $9 / 20 min versus three-agent harness $200 / 6 h; simplified harness $124.70 / 3 h 50 min: Anthropic harness post.
- C compiler: 16 agents, about 2,000 sessions, about 2B input and 140M output tokens, just under $20K: Anthropic, Feb 2026.
- Advisor: Sonnet plus Opus advisor 11.9% cheaper per task, +2.7 points; Haiku plus advisor 85% cheaper than Sonnet solo at lower score: Anthropic, April 2026.
- Code execution with MCP: 150,000 to 2,000 tokens in one example.
- Subagent summary 1,000-2,000 tokens versus tens of thousands consumed.
- Multi-agent accuracy on sequential tasks down 39-70% in the Google/MIT study; centralised orchestration limits error amplification to 4.4x versus 17.2x for independent agents.
- Cost per developer-day about $13 average, under $30 for 90%.
- Stripe 1,000-1,300+ PRs per week (secondary); Spotify over 1,500 merged PRs (secondary).

## Unreachable or unverified sources (be explicit in the report)
- cursor.com (scaling-agents, agent-swarm-model-economics), stripe.dev, openai.com/harness-engineering, the-decoder.com: not fetched; figures from search summaries only.
- Spotify Part 3 post and Chroma report: not opened.
- Pricing multipliers for cache read/write: captured in the Opus review (see top).
