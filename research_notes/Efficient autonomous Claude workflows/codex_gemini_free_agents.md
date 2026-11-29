# Non-Claude coding agents for a Claude-led workflow (Codex, Gemini CLI, free/open agents), as of 2026-11-28

Method caveat: in this cloud session WebFetch could only reach github.com (discussion page) and failed DNS for developers.openai.com, geminicli.com, community.openai.com, and most blogs. Almost everything below therefore comes from WebSearch result summaries (which quote the official pages) plus one fetched GitHub discussion. Official pages named should be re-read on a machine with open network access before any number is relied on. About 17 tool calls used. Hosts that need allowing for further research: developers.openai.com, geminicli.com, community.openai.com.

## OpenAI Codex on the $20 plan: models, limits, credits

### Takeaway
"Sol", "Terra" and "Luna" are real Codex model names (a three-tier family: Sol = top/most capable, Terra = balanced, Luna = fast/cheap), not reasoning tiers or agent presets. "Sol 6.2" is plausible but unconfirmed: sources conflict between a GPT-5.6 and a GPT-6.x numbering. Plus-plan limits are published only as per-5-hour message ranges; the weekly cap is unpublished.

### Cited Findings
- A third-party 2026 overview describes a Codex stack with GPT-6 Astra, GPT-5.6 Sol, GPT-5.6 Terra, GPT-5.6 Luna and GPT-5.3-Codex; Sol = advanced professional coding/reasoning, Terra = balanced default for lower tiers, Luna = fast low-cost option; says GPT-5.4 was removed from Codex sign-in on 2026-08-31. Page is partly undated with inconsistent "updated" line, treat as unverified — [Data Studios](https://www.datastudios.org/post/chatgpt-5-1-vs-5-1-codex-full-report-and-comparison-of-features-capabilities-pricing-and-more)
- An OpenAI community thread (Aug 2026) is a feature request for automatic Sol/Terra/Luna routing inside a Codex task, which confirms the three names exist as selectable models and that routing between them is not automatic — [OpenAI community](https://community.openai.com/t/feature-request-automatic-sol-terra-luna-routing-within-codex-tasks/1392521.md) (title seen in search only; page not fetched)
- Version numbering conflict: search summaries show some pages listing "GPT-6.1 Sol" on the Plus card and another listing "GPT-6.2 Sol and GPT-6.2 Astra", others "GPT-5.6 Sol/Luna"; search tool said model names and ranges vary by page and date — [Standard Compute, "Nov 2026"](https://standardcompute.com/codex-usage-limits), [Codex pricing hub](https://chatgpt.com/codex/pricing/) (search summaries only). So "Sol 6.2" may be a real current name; confirm with `/model` in the CLI.
- Plus local-message estimates per 5-hour window quoted from OpenAI's own pricing page: Sol 10-100, Luna 250-2,000 (same ranges for Standard Business); third-party guides give Terra 25-200 on Plus. OpenAI calls these estimates, not quotas — [Codex Pricing](https://chatgpt.com/codex/pricing/); [Morph pricing roundup](https://www.morphllm.com/codex-pricing)
- Conflict: one guide says OpenAI's two pricing pages disagree for Luna on Plus (250-2,000 vs 50-280) — [Tool Junction](https://www.tooljunction.io/blog/codex-rate-limits) / [Codex Pricing](https://chatgpt.com/codex/pricing/) (via search summary)
- Weekly cap: OpenAI does not publish a number; a forum-derived estimate of roughly $90 of credit-equivalent usage per week is unofficial — [Standard Compute](https://standardcompute.com/codex-usage-limits) (search summary)
- One source claims OpenAI temporarily removed the 5-hour window for Plus/Business/Pro in July 2026 with weekly limits unchanged; other sources still show the 5-hour window. Unresolved — [Standard Compute](https://standardcompute.com/codex-usage-limits) (search summary)
- Cloud tasks / code reviews on Plus are inconsistently reported: 10-60 cloud tasks and 20-50 reviews per 5 hours (one source); 10-25 reviews per week, or ~20-50/week under a promo (others). Reviews triggered on GitHub (`@codex review` or automatic reviews) count as Code Review usage; local `/review` counts against general limits — [eesel.ai](https://www.eesel.ai/blog/codex-pricing), [Toolcolumn](https://www.toolcolumn.com/learn/codex-task-limits-explained), [apidog](https://apidog.com/blog/codex-usage-limits/)
- Credits: Plus/Pro can buy credits that feed the same pool after included usage runs out; ~25 credits per cloud task or GitHub review (estimate); auto top-up exists; one source gives $0.04 per credit — [eesel.ai](https://www.eesel.ai/blog/codex-pricing), [aialleyway](https://aialleyway.com/codex-pricing/)
- Check live usage with `/status` in the CLI or the ChatGPT Codex usage page — [JD Hodges](https://www.jdhodges.com/blog/how-to-check-codex-usage-chatgpt-plus/)

### Inferences
- For the repo's AGENTS.md rule: Luna (cheap, high message count) fits scouting/log triage; Terra fits first-pass review; Sol is the scarce tier (10-100 messages / 5 h on Plus) and should be reserved. This mapping is my inference from the ranges, not an OpenAI statement.
- Because ranges are wide and the weekly cap hidden, "run until exhausted" must be implemented as: try, catch a rate-limit error, back off to the next tier or agent.

### Gaps
- Official, dated confirmation of Sol/Terra/Luna version strings, Terra's Plus range and relative API prices (developers.openai.com unreachable).
- Official weekly Plus limit, and whether cloud tasks and local messages share a pool.

## Codex CLI non-interactive use, auth in CI, MCP, plugin, cloud, SDK

### Takeaway
`codex exec` is the supported headless entry point; API key (`CODEX_API_KEY`) is OpenAI's default CI recommendation, but a documented advanced path lets a ChatGPT-plan `auth.json` be seeded once and reused on runners, which is how the $20 plan could be used headlessly. An official `openai/codex-plugin-cc` lets Claude Code call Codex for review and delegation.

### Cited Findings
- Headless login: `codex login --device-auth` (device code, beta; needs enabling in ChatGPT security/workspace settings, falls back to browser flow). Fallback: log in on a machine with a browser and copy `~/.codex/auth.json`, which holds tokens and must be treated like a password — [Codex auth docs](https://developers.openai.com/codex/auth)
- CI: `CODEX_API_KEY=<key> codex exec --json "triage open bug reports"`; `CODEX_API_KEY` is only supported by `codex exec`. Advanced guide for ChatGPT-managed auth: seed `auth.json` on a trusted machine, set `cli_auth_credentials_store = "file"`, persist the refreshed file between runs, and use one auth.json copy from only one machine or a serialized job stream — [CI/CD auth](https://developers.openai.com/codex/auth/ci-cd-auth), [auth docs](https://developers.openai.com/codex/auth)
- The (Japanese-language) non-interactive page reportedly says to avoid the ChatGPT-auth workflow on public/open-source repositories; only one source for this. The repo here is private — [non-interactive mode, ja](https://developers.openai.com/ja-JP/docs/non-interactive-mode)
- Official plugin: `openai/codex-plugin-cc` ("Codex plugin for Claude Code") provides `/codex:review` (read-only review), an adversarial review variant and task delegation; usage counts toward Codex limits — [openai/codex-plugin-cc](https://github.com/openai/codex-plugin-cc) (via search summary of its README)
- Third-party bridges: `codex-in-claude` (PyPI, alpha), `claude-in-codex` (reverse direction, review-only), `codex-claude-bridge` (MCP, Codex+Gemini failover), `tuannvm/codex-mcp-server`, `boyand/codex-review` — [PyPI codex-in-claude](https://pypi.org/project/codex-in-claude/), [PyPI claude-in-codex](https://pypi.org/project/claude-in-codex/), [tuannvm](https://docsearch.algolia.com/mcp/docs/repo/tuannvm/codex-mcp-server). A MindStudio post's package name `@openai/codex-mcp-server` is unconfirmed; the CLI's own `codex mcp-server` subcommand was not verified in this run.

### Inferences
- In an ephemeral Claude Code cloud session: `npm i -g @openai/codex` in a setup script, secret `CODEX_API_KEY` (pay-per-token, not the $20 plan) or an `auth.json` stored as an environment secret written to `~/.codex/` at start. The latter is fragile: refreshed tokens are not persisted back, and parallel sessions sharing one auth.json violate the "single stream" guidance. Allowlist hosts likely include api.openai.com and chatgpt.com (plus auth.openai.com); not verified.
- More robust for the flat-rate plan: run Codex in GitHub Actions or on the owner's computer, and have Claude trigger it via `/dev-run`-style comments or `gh workflow run`.
- Flags (`--model`, sandbox/approval, `resume`, `--output-schema`) are from my background knowledge of the CLI, not verified this run.

### Gaps
- Exact current flag names, `codex exec resume`, `codex mcp-server` behaviour, Codex SDK and `@codex` cloud environment setup: pages unreachable. Whether OpenAI terms permit ChatGPT-plan auth in automation beyond the documented advanced guide: not read in full.

## Gemini CLI, Jules, Antigravity

### Takeaway
The free personal-account route is gone: on 2026-06-18 Gemini CLI stopped serving free, Google AI Pro and Ultra consumers, who were moved to Antigravity CLI (`agy`). Gemini CLI remains for Code Assist Standard/Enterprise, Google Cloud access and paid API keys. Older "1,000 requests/day free" guidance is stale.

### Cited Findings
- Announcement 2026-05-19, effective 2026-06-18; unaffected: Code Assist Standard/Enterprise, Google Cloud users, paid Gemini API keys; repo stays Apache-2.0; Antigravity CLI is Go-built, keeps skills, hooks, subagents; open-source status of Antigravity CLI not stated; the post says nothing on headless use or data terms — [GitHub discussion #27274](https://github.com/google-gemini/gemini-cli/discussions/27274) (fetched)
- Quota page (search snippet) lists 250 requests/user/day, 10/min, Flash only for the free API key path; Code Assist Standard 1,500/day, Enterprise 2,000/day. Conflicts with the claim above that free API-key login still works; commenters report the AI Studio key login removed from Antigravity CLI — [Gemini CLI quota page](https://geminicli.com/docs/resources/quota-and-pricing), [discussion #27274](https://github.com/google-gemini/gemini-cli/discussions/27274)
- Antigravity free individual plan has weekly (not daily) quotas; no per-day figure published for the CLI; the oft-quoted "20/day" refers to the IDE — [yaw.sh](https://yaw.sh/blog/gemini-cli-not-free-alternatives/), [New Stack](https://thenewstack.io/gemini-cli-antigravity-replacement/) (search summaries)
- Headless: Google recommends API key or Vertex for scripted Gemini CLI use; one anecdotal test found Antigravity completed a headless edit task Gemini CLI did not; `ANTIGRAVITY_HEADLESS=true` avoids the IDE launching — [cubic.dev](https://www.cubic.dev/blog/gemini-cli-vs-claude-code), [codeagentswarm](https://www.codeagentswarm.com/en/guides/antigravity-cli-vs-gemini-cli) (anecdotal)
- Jules: ~15 free tasks per rolling 24 h, 3 concurrent (Gemini 2.5 Pro era); changelog reportedly quiet since March 2026 — [nxcode comparison](https://www.nxcode.io/resources/news/best-free-ai-coding-tools-2026) (search summary)

### Inferences
- Gemini is not a dependable free offload target for this owner now; only a paid API key/Vertex path is clearly supported headlessly. Antigravity CLI may work on a local computer but is unverified in an ephemeral container.

### Gaps
- Free-tier training/data-use terms for Antigravity (one unverified commenter claim only); context window size; official `google-github-actions/run-gemini-cli` status after the transition.

## Other free or cheap agents and model allowances

### Takeaway
No hosted free agent is truly unlimited; open-source agents (OpenCode, Aider, Goose, Crush, Cline/Roo) are free but need a model source, and free model tiers are small, rotate, and are weak for a large C++ repo. Best used for log triage and summarization, not builder work.

### Cited Findings
- OpenCode: MIT, pay only for model tokens via own keys or its Zen/Go services; some free models with unpublished limits that can change — [freeainews / betterclaw summaries](https://www.betterclaw.io/blog/free-ai-coding-agents)
- Qwen Code: Apache-2.0; free OAuth quota ended April 2026 — [betterclaw](https://www.betterclaw.io/blog/free-ai-coding-agents)
- GitHub Copilot Free: 2,000 completions/month plus an AI-credit allowance (amount not found) usable by chat, agent mode and Copilot CLI; usage-based billing in AI credits; Pro 1,500, Pro+ 7,000, Max 20,000 monthly credits; session credit caps in Copilot CLI/SDK (public preview, July 2026, CLI 1.0.66+) — [GitHub docs](https://docs.github.com/en/copilot/concepts/billing/usage-based-billing-for-individuals), [changelog 2026-07-01](https://github.blog/changelog/2026-07-01-set-ai-credit-session-limits-in-copilot-cli-and-sdk/)
- Copilot cloud agent and automated review are native to GitHub and can be requested through the GitHub MCP tools already in this session (`request_copilot_review`, `assign_copilot_to_issue`).
- OpenRouter `:free` models: ~20 req/min, 50 req/day, rising to ~1,000/day after a small purchase (threshold varies by source); free model IDs rotate — [OpenRouter blog](https://openrouter.ai/blog/tutorials/free-llm-apis-compared/), [fast.io](https://fast.io/resources/openrouter-rate-limit.md)
- Groq free: roughly 30 req/min and 6,000 tokens/min (unofficial); Cerebras: one source says the open no-card free tier ended 2026-07-21, replaced by a trial; unconfirmed — [Groq community](https://community.groq.com/t/is-there-a-free-tier-and-what-are-its-limits/790), [claudelog](https://claudelog.com/faqs/is-cerebras-free/), [Cerebras docs](https://inference-docs.cerebras.ai/support/rate-limits)
- GitHub Models: free rate-limited access for all accounts, limits vary by model and Copilot plan; third-party RPM/RPD figures inconsistent — [GitHub docs](https://docs.github.com/en/github-models/use-github-models/prototyping-with-ai-models)
- Amp, Mistral, Aider, Goose, Crush, Cline/Kilo/Roo, Ollama: not researched (budget). Kiro free plan 50 credits/month, Antigravity free weekly limits — [betterclaw](https://www.betterclaw.io/blog/free-ai-coding-agents)

### Inferences
- Privacy: free API tiers commonly allow training on inputs; none of the sources checked here state terms for a private repo, so treat any free tier as unsuitable for proprietary code until terms are read.
- Local Ollama avoids privacy/limits but needs the owner's computer and a capable GPU; a cloud container has none.

### Gaps
- Privacy/training terms for each free tier; quality benchmarks on large C++/TS repos; Amp, Mistral, Aider, Goose, Crush, Ollama facts.

## Integration patterns, failure modes, feasibility in cloud sessions

### Takeaway
The best-evidenced pattern is the official `codex-plugin-cc` (Claude Code calls Codex for review/delegation) or a plain Bash call to `codex exec`; routers and "consensus" MCP tools exist but I found no independent measured quality or savings data.

### Cited Findings
- Routing/saving claim: `claude-code-llm-router` self-reports 60-80% savings vs all-Opus, from its own 14-day sprint (22.6M tokens, $6.95), with a projected, not A/B-measured, baseline; it admits MCP tools are optional for the model and Claude can bypass routing with built-in tools, burning expensive tokens — [PyPI claude-code-llm-router](https://pypi.org/project/claude-code-llm-router/7.6.0/)
- zen-mcp/PAL MCP, claude-code-router, LiteLLM: searched once, no results; no data found.

### Inferences
- Likely failure modes (from the above and general CLI behaviour, unmeasured): auth.json token refresh races, plan limit errors mid-run, a second agent reading AGENTS.md but not CLAUDE.md conventions, sandbox/network allowlist blocks in the container, and Claude spending tokens waiting on the other agent's output.
- Realistic to automate: (1) GitHub-side cross-vendor review, with Codex and Copilot reviewing PRs without involving Claude's budget; (2) scheduled GitHub Actions jobs running `codex exec` for log triage and "is a wake-up needed" checks, using an API key or a seeded auth.json on a private repo; (3) Claude calling `codex exec` or the plugin only where the container allows it. Not realistic yet: unattended builder work on free tiers, or free Gemini.

### Gaps
- Independent comparisons with numbers; zen-mcp/PAL status; exact allowlist hosts required (verify by trial with `get_environment`/network logs).
