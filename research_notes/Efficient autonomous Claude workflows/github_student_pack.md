# GitHub Student Developer Pack and Copilot Student: automation facts (as of 2026-11-28)

Method note: docs.github.com and github.blog were read with curl via Bash (WebFetch could not resolve those hosts). education.github.com was not fetched; the offer list below comes from search snippets and one docs page. Docs pages were fetched live on 2026-11-28.

## 1. The current Copilot plan for verified students

### Takeaway
The plan is "Copilot Student": free, unlimited code completions, a small monthly AI Credits allowance (200 credits = about $2), and auto model selection only, with no manual model choice. Usage-based billing began 2026-06-01 and a credit is $0.01. The user's "200 credits" is probably right, but the figure rests on community and third-party sources, not on GitHub's docs.

### Cited Findings
- 2026-03-13: students with GitHub Education benefits were moved to the new "GitHub Copilot Student plan", with a reduced model lineup. — [changelog 2026-03-13](https://github.blog/changelog/2026-03-13-updates-to-github-copilot-for-students/)
- 2026-04-27: GPT-5.3-Codex was removed from the Student model picker. Auto selection still has it, per search-result summaries. — [changelog 2026-04-27](https://github.blog/changelog/2026-04-27-copilot-student-gpt-5-3-codex-removal-from-model-picker/) (title only; page body not read)
- 2026-06-01: "As of June 1, all Copilot plans bill based on GitHub AI Credits consumed. Each plan comes with monthly included usage." Copilot Max was added. "New user sign-ups remain paused for Copilot Student, Pro, Pro+, and Max plans." — [changelog 2026-06-01](https://github.blog/changelog/2026-06-01-updates-to-github-copilot-billing-and-plans/)
- Credit definition: "1 AI credit = $0.01 USD". Credits are computed from input, output and cached tokens at the per-model API rate. — [Usage-based billing for individuals](https://docs.github.com/en/copilot/concepts/billing/usage-based-billing-for-individuals)
- The allowance table covers only paid plans (Pro $10: 1,000 base + 500 flex = 1,500; Pro+ $39: 7,000 total; Max $100: 20,000 total). For Student the docs say only: "Copilot Free and Copilot Student both have an allowance of AI credits and access to models through auto model selection only... Copilot Student includes unlimited code completions." No number is given. — [same page](https://docs.github.com/en/copilot/concepts/billing/usage-based-billing-for-individuals); [Plans](https://docs.github.com/en/copilot/get-started/plans)
- The Plans table lists Student as: Pricing "Free"; Credits "An allowance of GitHub AI Credits"; Agents "Excludes third-party agents"; Models "Auto model selection only". — [Plans](https://docs.github.com/en/copilot/get-started/plans)
- The 200 figure comes from a community announcement, quoted in search snippets as "Copilot Student accounts will now receive 200 monthly included usage AI Credits as of June 1". Layer3Labs and a Korean guide repeat it. — [Community #189268](https://github.com/orgs/community/discussions/189268) (page not renderable by curl; snippet only); [Community #197557](https://github.com/orgs/community/discussions/197557)
- Students report the allowance running out fast ("200 Credits Exhausted on Day 1", after 4-5 VS Code chat requests). — [Community #197557](https://github.com/orgs/community/discussions/197557) (title and search snippet only)
- 2026-06-24: "Copilot Free and Student plans will now use Copilot auto model selection as the default and only model selection experience." — [changelog 2026-06-24](https://github.blog/changelog/2026-06-24-changes-to-model-selection-for-free-and-student-plans/)
- Auto routes by task complexity and system health, along cache boundaries. The tiers (Efficiency, Balance, Intelligence) are documented, and "Usage is still charged based on the model auto selects". The 10% auto discount applies to paid plans only. The docs do not say whether Student can choose a tier. — [Auto model selection](https://docs.github.com/en/copilot/concepts/auto-model-selection)
- Reset and exhaustion: credits reset at 00:00:00 UTC on the 1st of each month, unused credits are forfeited, and there is no carry-over. When credits run out you can "upgrade your plan" or "continue working by setting a budget for additional usage" in USD. "For individual plans, we may limit your total additional AI Credits based on your usage patterns, billing history, and verification status." Whether Student may buy extra credits is not stated; the text covers individual plans in general. — [Usage-based billing](https://docs.github.com/en/copilot/concepts/billing/usage-based-billing-for-individuals); [changelog 2026-06-01](https://github.blog/changelog/2026-06-01-updates-to-github-copilot-billing-and-plans/)
- Student eligibility: "GitHub reevaluates your eligibility every month." — [Set up for students](https://docs.github.com/en/copilot/how-tos/copilot-on-github/set-up-copilot/enable-copilot/set-up-for-students)
- Credit cost per token (Copilot model pricing, $ per 1M tokens: input / cached input / output): Claude Haiku 5.5 0.10 / 0.01 / 0.50 (<=100K context); GPT-5.4 nano 0.20 / 0.02 / 1.25; GPT-5.6 Luna 0.20 / 0.02 / 1.20; GPT-5.3-Codex 1.75 / 0.175 / 14.00; Claude Haiku 4.5 1.00 / 0.10 / 5.00; Claude Sonnet 4.6 3.00 / 0.30 / 15.00; GPT-5.6 Sol 4.00 / 0.40 / 20.00; Claude Opus 4.8 5.00 / 0.50 / 25.00. — [Models and pricing](https://docs.github.com/en/copilot/reference/copilot-billing/models-and-pricing)
- Credits are billed for Copilot Chat, Copilot CLI, cloud agent, Spaces, Spark and third-party coding agents. Completions are not billed. — [Usage-based billing](https://docs.github.com/en/copilot/concepts/billing/usage-based-billing-for-individuals)

### Inferences
- Worked cost examples (my arithmetic from the table above, not GitHub figures): a 20K-in / 1K-out call on Haiku 5.5 is about 0.25 credit; on GPT-5.4 nano about 0.5 credit; on Sonnet 4.6 about 7.5 credits; on Opus 4.8 about 12.5 credits. 200 credits is therefore roughly 800 small-model triage calls, or about 25 Sonnet-class calls of that size. A single multi-step agent session on a big model could use the whole month (matches the "exhausted on Day 1" reports).
- Because auto is the only choice, the user's concern is valid. Auto on Student is "subject to plan restrictions", so the pool of models may be smaller than the paid table. The Student auto pool is not listed anywhere I could read.

### Gaps
- No GitHub-owned page states the Student allowance figure. 200 comes from a community post (snippet only). Check github.com/settings/copilot usage dashboard.
- Which models are in Student's auto pool, and whether Student can buy additional credits: not found.
- Sign-up status for new students after June 2026: conflicting. A community FAQ said reopening around 2026-06-16, while the changelog only says "coming weeks". I found no later confirmation. Existing students keep access.

## 2. Spending the allowance without a person in the loop

### Takeaway
The Copilot CLI is the only clearly Student-compatible headless route. The docs mention a `--model` flag, but Student is "auto only", so whether the flag is honored on Student is unverified. The cloud agent, the new "Copilot in the cloud", and third-party agents (Claude, Codex) appear closed to Student.

### Cited Findings
- All plans include Copilot CLI ("All plans include Copilot CLI and the Copilot app"). Minimum CLI version for usage billing is 1.0.48. — [Plans](https://docs.github.com/en/copilot/get-started/plans); [Usage-based billing](https://docs.github.com/en/copilot/concepts/billing/usage-based-billing-for-individuals)
- Programmatic use: `copilot -p "PROMPT" --allow-all-tools`. The reference states `--allow-all-tools` is required for programmatic use (env var `COPILOT_ALLOW_ALL`), and `--allow-all` / `--yolo` covers tools, paths and URLs. Docs advise using these only in an isolated environment. — [CLI programmatic reference](https://docs.github.com/en/copilot/reference/copilot-cli-reference/cli-programmatic-reference); [Allowing tools](https://docs.github.com/en/copilot/how-tos/copilot-cli/use-copilot-cli/allowing-tools)
- Other flags: `--model=MODEL` ("Choose the AI model (for example, gpt-6-astra or claude-haiku-4.5). Useful for pinning a model in reproducible workflows"), `--no-ask-user`, `--output-format=json` (JSONL), `-s/--silent`, `--share=PATH`, `--share-gist`, `--no-auto-update`, `--fleet`, `--autopilot`, `--secret-env-vars`, and `copilot workflow run NAME --args @file.json --silent --output-format json`. — [CLI programmatic reference](https://docs.github.com/en/copilot/reference/copilot-cli-reference/cli-programmatic-reference)
- Headless authentication: "Environment variables: Recommended for CI/CD pipelines, containers, and non-interactive environments... `COPILOT_GITHUB_TOKEN`, `GH_TOKEN`, or `GITHUB_TOKEN`". Device-code OAuth is the default on SSH/CI/headless. The `gh` CLI token is a lowest-priority fallback. BYOK (own provider API keys) needs no GitHub authentication. — [Authenticating Copilot CLI](https://docs.github.com/en/copilot/how-tos/copilot-cli/set-up-copilot-cli/authenticate-copilot-cli)
- The CLI supports auto model selection (changelog 2026-04-17, title only). — [changelog](https://github.blog/changelog/2026-04-17-GitHub-copilot-cli-now-supports-copilot-auto-model-selection/)
- Cloud agent: "Copilot cloud agent is available for all paid Copilot plans... You can only assign issues to Copilot if you have access to Copilot through a paid Copilot plan." Sessions on Actions have a 59-minute maximum. Since 2026-10-28 the new "Copilot in the cloud" experience is for paid plans, and Free plans stay on the old Chat. — [Troubleshoot cloud agent](https://docs.github.com/en/copilot/how-tos/use-copilot-agents/cloud-agent/troubleshoot-cloud-agent); [About Copilot on GitHub.com](https://docs.github.com/en/copilot/concepts/agents/cloud-agent/about-cloud-agent)
- Contradiction: a 2025-06 changelog said Student/Teacher/OSS Pro plans got the coding agent. That predates the March 2026 plan change. — [changelog 2025-06-26](https://github.blog/changelog/2025-06-26-github-copilot-coding-agent-is-available-for-copilot-pro-users-in-public-preview)
- Third-party agents (Claude, Codex via Agent HQ): the Plans table says Student "Excludes third-party agents". Third-party agents are billed in AI credits on plans that have them. — [Plans](https://docs.github.com/en/copilot/get-started/plans)
- Code review: since 2026-06-01 it "consumes GitHub Actions minutes, in addition to GitHub AI Credits". Default is a standard GitHub-hosted runner; "Self-hosted runners do not consume GitHub Actions minutes". The Plans table shows only "Review selection" in VS Code for some plan column(s) (cell marks lost in extraction). Automatic PR review for Student is not confirmed. — [changelog 2026-06-01](https://github.blog/changelog/2026-06-01-updates-to-github-copilot-billing-and-plans/); [Code review](https://docs.github.com/en/copilot/concepts/agents/code-review); [Plans](https://docs.github.com/en/copilot/get-started/plans)
- GitHub Agentic Workflows (`gh-aw`): a `gh` extension that compiles Markdown workflows into Actions. Built-in engines are "GitHub Copilot, Claude Code, OpenAI Codex, Google Gemini, and Pi". Agent jobs are read-only and sandboxed by default. — [gh-aw README](https://raw.githubusercontent.com/github/gh-aw/main/README.md)

### Inferences
- Likely working path: a self-hosted runner or the always-on box runs `COPILOT_GITHUB_TOKEN=<fine-grained PAT> copilot -p "..." --allow-all-tools --no-ask-user -s --output-format json`. The cost is only credits and Copilot's own rate limits, and no Actions minutes are billed on a self-hosted runner. This is untested here.
- Student also cannot use the cloud agent, new cloud experience or Agent HQ per the Plans/troubleshooting pages (inference from "paid plans" wording; the 2025 changelog conflicts). Test by looking for Copilot in an issue's Assignees list.
- Copilot SDK: not researched (no fetch spent); treat as unknown.

### Gaps
- Whether `--model` is honored or rejected for a Student account (docs say auto only). A one-line test on the owner's machine settles it.
- Per-review credit cost of code review, and Student access to automatic review: not found.
- `gh aw` support/limits for Student's Copilot engine on a personal repo: not read beyond the README.
- The Copilot SDK, and whether a PAT type (fine-grained, "Copilot Requests" scope) is needed: not read.

## 3. Calling Copilot from Claude Code / Codex, and terms

### Takeaway
Nothing I found forbids scripting `copilot -p` from a shell step. I did not read the Copilot terms or acceptable-use text, so treat this as unverified.

### Cited Findings
- Programmatic mode exists and is documented for scripts and CI (see Section 2). The CLI also has `--output-format=json` for parsing by other tools. — [CLI programmatic reference](https://docs.github.com/en/copilot/reference/copilot-cli-reference/cli-programmatic-reference)
- Student Developer Pack terms: verified student only, "Student validation lasts for 2 years, after which you will need to revalidate"; offers may not be redeemed multiple times. — [Pack terms](https://docs.github.com/en/education/about-github-education/github-education-for-students/github-terms-and-conditions-for-the-student-developer-pack)
- Copilot usage limits page: Copilot has rate limits for capacity, fairness and abuse mitigation (exact numbers not quoted in the extract). — [Usage limits](https://docs.github.com/en/copilot/concepts/usage-limits)

### Inferences
- Because a Claude/Codex session can run `copilot -p` as a shell command, no MCP route is needed. A background cron/script is the same call.
- Risk: high-volume automated use could trip Copilot rate limits or abuse mitigation. Keep calls few and on a single account.

### Gaps
- No MCP or "Copilot as tool" documentation found. Copilot Product Specific Terms and acceptable-use text were not read.

## 4. GitHub Models

### Takeaway
Do not plan on it: GitHub Models is retired.

### Cited Findings
- "GitHub Models has been retired. As of July 30, 2026, GitHub Models has been fully retired. The playground, model catalog, inference API, and bring your own key (BYOK) are no longer available to any customer." GitHub points to Azure AI Foundry or Copilot instead. — [GitHub Models billing page](https://docs.github.com/en/billing/concepts/product-billing/github-models)
- Third-party pages (fast.io, activepieces) agree. Older search snippets about rate limits (e.g. 150/day) are obsolete.

### Inferences
- For log triage use `copilot -p --model claude-haiku-4.5` style calls (if honored), or a cheap non-GitHub API; Haiku 5.5 / GPT-5.4 nano / GPT-5.6 Luna are the cheapest per-token Copilot models listed.

### Gaps
- Whether the `models: read` permission still exists in Actions: not checked, presumably moot.

## 5. The rest of the pack

### Takeaway
Pro-level GitHub features and Actions/Codespaces allowances are the most useful parts for this repo. The partner list is volatile; the official list was not readable.

### Cited Findings
- GitHub Actions included compute: GitHub Pro "$18 USD" per month of compute, 1 GB artifact storage, 10 GB cache per repo (Free: $12). "$300 USD covers 50,000 minutes on a standard Linux runner at $0.006 USD per minute", so $18 is about 3,000 standard Linux minutes. Self-hosted runners are not metered for minutes (see code-review note above). — [Actions billing](https://docs.github.com/en/billing/concepts/product-billing/github-actions)
- Codespaces: "Verified students get free use of GitHub Codespaces, up to 180 core hours per month, for their personal accounts" (same as GitHub Pro). — [About GitHub Education for students](https://docs.github.com/en/education/about-github-education/github-education-for-students/about-github-education-for-students)
- Pack renewal: validation lasts 2 years, then revalidate. Copilot Student eligibility is re-checked monthly. — [Pack terms](https://docs.github.com/en/education/about-github-education/github-education-for-students/github-terms-and-conditions-for-the-student-developer-pack); [Set up for students](https://docs.github.com/en/copilot/how-tos/copilot-on-github/set-up-copilot/enable-copilot/set-up-for-students)
- Third-party summaries (not official): free GitHub Pro while a student; JetBrains all-products licence; DigitalOcean $200 credit reportedly left the pack after 2026-07-31; Azure credit offer exists (details cut off). — [perkstack guide](https://perkstack.co/blog/github-student-pack-guide); [getaiperks](https://www.getaiperks.com/en/ai/github-student-developer-pack)

### Inferences
- Pro on a private repo should provide auto-merge, protected branches/rulesets and required checks, but I did not fetch a page confirming them. With 20-40 minute CI on about 30 workflows, $18 (~3,000 min) runs out quickly, so the self-hosted runner is the right place for heavy jobs.

### Gaps
- education.github.com/pack was unreachable; the current partner list, Azure credit amount, and any AI-tool offers are unconfirmed.
- Rulesets/auto-merge on private repos for Pro: not verified in this pass.

## 6. Where 200 credits are best spent (evidence-based view)

### Takeaway
Use the credits only for tiny, high-frequency, small-model jobs via the CLI, such as classifying whether a CI result needs attention. Do not spend them on agent sessions, PR review, or cloud-agent tasks.

### Cited Findings
- Prices and credit definition as in Section 1. A Haiku 5.5 or nano-class call costs a fraction of a credit. Student sessions on larger models are reported to exhaust 200 credits in a few requests. — [Models and pricing](https://docs.github.com/en/copilot/reference/copilot-billing/models-and-pricing); [Community #197557](https://github.com/orgs/community/discussions/197557)

### Inferences
- Best: scripted `copilot -p` for CI-log triage and short summaries, on a small model if pinning works. At about 0.25-0.5 credit per 20K-token call, a month allows several hundred calls. Cap per run and log spend.
- Poor: automatic PR review (consumes credits and Actions minutes, Student access unconfirmed) and cloud-agent issues (likely unavailable). Anything needing the best model stays on Claude Max / Codex.
- Biggest value elsewhere in the pack: Pro features, Codespaces 180 core hours, and the Actions allowance. The credits are roughly $2 per month, so the pack's AI value is minor.
- Test first: `copilot -p "say ok" --model claude-haiku-4.5 -s` on the always-on machine, then check the usage dashboard to see the model used and credits charged.
