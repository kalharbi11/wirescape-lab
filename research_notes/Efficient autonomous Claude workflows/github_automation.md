# GitHub-native coordination for multi-agent coding workflows (as of 2026-11-28)

Research constraints: docs.github.com, github.blog, resources.github.com, developers.openai.com and github.github.io were blocked in this session (network allowlist). GitHub docs text was read via raw.githubusercontent.com/github/docs where possible; other facts come from search snippets. Items marked [uncited] are background knowledge not verified this session.

## 1. Events and gating: a reliable "all required checks on this SHA finished" signal

### Takeaway
No single built-in event means "all checks finished". The reliable patterns are (a) a final aggregator job in the CI workflow (`needs: [...]`, `if: always()`) that is the one required check, plus a script step that wakes the model only once, or (b) polling with `gh pr checks --watch --required`. `check_run`/`check_suite` events are noisy and have recursion guards.

### Cited Findings
- `workflow_run` types are `completed`, `requested`, `in_progress`; it fires regardless of the prior run's result, so gate on `github.event.workflow_run.conclusion`; it runs the workflow file from the default branch. — [GitHub docs, events that trigger workflows](https://raw.githubusercontent.com/github/docs/main/content/actions/reference/workflows-and-actions/events-that-trigger-workflows.md)
- "You can't use `workflow_run` to chain together more than three levels of workflows." — same source.
- `workflow_run` `requested` does not occur on re-runs. — same source.
- `check_suite`: only type `completed`; does not trigger workflows if the check suite was created by Actions. `check_run`: types `created`, `rerequested`, `completed`, `requested_action`; does not trigger when its suite was created by Actions or the head SHA is associated with Actions. So for Actions-produced checks these events never fire a workflow (only external apps' checks). — same source.
- `status`: no activity types; fires on commit status change (`error`, `failure`, `pending`, `success`), gate with `github.event.state`. — same source.
- `merge_group`: type `checks_requested`; fires when a PR enters the merge queue. — same source.
- `repository_dispatch`: custom `event_type` (max 100 chars); `client_payload` max 10 top-level properties and 65,535 characters. — same source.
- `workflow_dispatch`: manual/API/CLI run; the workflow file must exist on the default branch for the button. — same source.
- `issue_comment` types `created/edited/deleted`; distinguish PR comments via `github.event.issue.pull_request`. `pull_request_review` types `submitted/edited/dismissed`; check `github.event.review.state`. — same source.
- Events caused by `GITHUB_TOKEN` do not create workflow runs, except `workflow_dispatch` and `repository_dispatch`; a GitHub App installation token or PAT is the documented workaround. — same source; [search summary of GITHUB_TOKEN docs](https://docs.github.com/en/actions/automating-your-workflow-with-github-actions/authenticating-with-the-github_token)
- claude-code-action FAQ confirms: the `github-actions` user cannot trigger subsequent workflows (anti-loop); use a PAT or separate app token. — [claude-code-action faq.md](https://raw.githubusercontent.com/anthropics/claude-code-action/main/docs/faq.md)
- `gh pr checks`: exit code 8 = "checks pending", 1 = failure/error, 0 = success; `--watch` blocks until done, `--fail-fast` (only with `--watch`) exits on first failure, `--required` limits to required checks. — [gh pr checks man page](https://man.archlinux.org/man/gh-pr-checks.1.en.txt), [manual](https://cli.github.com/manual/gh_pr_checks)
- Actions limits: workflow runs queued 500 per 10 s; trigger events 1,500 per 10 s per repo; re-runs 50 per workflow run; job matrix 256; `queue: max` concurrency group holds up to 100 runs. — [GitHub docs, Actions limits](https://raw.githubusercontent.com/github/docs/main/content/actions/reference/limits.md)

### Inferences
- Recommended gate: add a final job `ci-done` with `needs: [all jobs]`, `if: always()`, computing pass/fail from `needs.*.result` (advisory jobs excluded from `needs` or tolerated). Make only `ci-done` the required check. A `workflow_run: completed` workflow (or a step in `ci-done`) then runs a plain script: post one digest comment and, on a decision, call `repository_dispatch`/`workflow_dispatch` or the Claude routine API. This gives one wake per head SHA.
- Because Actions-created check suites never fire `check_suite`/`check_run` workflows, the `check_run.completed` flood the builders saw came from webhook subscription (the session's PR subscription), not from workflows. A workflow-side gate avoids it only if the model subscription is replaced by a digest message.
- Debounce: `concurrency: { group: digest-${{ github.event.workflow_run.head_sha }}, cancel-in-progress: true }` keeps one digest run per SHA [uncited, standard Actions feature].

### Gaps
- Not verified this session: GraphQL `statusCheckRollup` semantics (state field values EXPECTED/PENDING/SUCCESS/FAILURE/ERROR) and the commit check-suites REST endpoint `GET /repos/{o}/{r}/commits/{ref}/check-suites`; both exist [uncited].
- `gh run watch` flags and exit codes not fetched. Behaviour of `gh pr checks --watch --fail-fast` exit code when failure stops the watch is not documented in sources; test with the installed `gh`.
- The Actions docs page on `workflow_run` and the limits page do not state a concurrency rate for `workflow_run` beyond the three-level chain limit.

## 2. Auto-merge, merge queue, rulesets, CODEOWNERS, labels as a state machine

### Takeaway
Auto-merge works on private repos only with Pro/Team/Enterprise (not Free). With required checks and a single aggregator check, GitHub can merge with no model: the dispatching lead only needs to run `gh pr merge --auto --squash`. Merge queue needs `merge_group` triggers in CI; its plan availability for a personal private repo was not confirmed.

### Cited Findings
- Auto-merge: available in public repos on Free; in public and private repos with GitHub Pro, Team, Enterprise Cloud and Enterprise Server. A private repo on Free cannot use it. — [GitHub docs, automatically merging a PR](https://docs.github.com/en/pull-requests/how-tos/merge-and-close-pull-requests/automatically-merging-a-pull-request) (via search summary)
- Auto-merge must be enabled at repo level ("Allow auto-merge"); the option appears when branch protection requires reviews or status checks not yet met; pushes by someone without write access disable auto-merge on the PR. — [managing auto-merge](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/configuring-pull-request-merges/managing-auto-merge-for-pull-requests-in-your-repository) (via search summary)
- Merge queue: admin permission needed; CI must trigger on `merge_group` alongside `pull_request`; required checks must report for merge-group events or the queue waits indefinitely; settings: merge method, build concurrency 1-100, "only merge non-failing PRs", status-check timeout, min/max group size (1-100), wait time; queue branches are prefixed `gh-readonly-queue/{base_branch}`; no wildcard in the protected branch pattern. — [GitHub docs, managing a merge queue](https://raw.githubusercontent.com/github/docs/main/content/repositories/configuring-branches-and-merges-in-your-repository/configuring-pull-request-merges/managing-a-merge-queue.md)
- MCP tools `enable_pr_auto_merge` / `disable_pr_auto_merge` exist in this session's GitHub MCP server (tool list), so an agent can arm auto-merge without custom code.

### Inferences
- State machine with no model: label `merge:auto` (or lead action) -> `gh pr merge --auto` -> required check `ci-done` green -> GitHub merges -> a `pull_request: closed` (merged) workflow dispatches the next task (issue labelled/assigned via App token or `workflow_dispatch`).
- Advisory failing jobs must not be in the required set; flaky required checks need auto-rerun (section 8) or they block auto-merge.

### Gaps
- Plan requirement for merge queue on a personal-account private repo: the docs page read does not say; historically it was limited to organization-owned repos [uncited]. Verify before designing around it.
- Rulesets/CODEOWNERS specifics (required reviewers by path, bypass actors for a solo owner) not fetched.
- Whether a solo owner's own PRs can satisfy "require approval" (self-approval not allowed) not verified; avoid requiring reviews.

## 3. Running Claude in Actions (`anthropics/claude-code-action`)

### Takeaway
Current major is `@v1` (examples use `actions/checkout@v6`). It has an automation mode (`prompt`) that runs on any event and reads CI via `actions: read`; auth by API key, `CLAUDE_CODE_OAUTH_TOKEN`, Bedrock/Vertex/Foundry, or OIDC federation. Each run is a fresh session, so no accumulated context.

### Cited Findings
- Version/mode: `@v1`; mode auto-detected: no `prompt` => interactive (waits for `@claude` trigger phrase); with `prompt` => automation mode, runs on any event, output in run log unless prompt directs posting. — [Claude Code docs, GitHub Actions](https://code.claude.com/docs/en/github-actions)
- Inputs (exact names): `prompt`, `claude_args`, `anthropic_api_key`, `claude_code_oauth_token`, `github_token`, `plugin_marketplaces`, `plugins`, `settings`, `trigger_phrase` (default `@claude`), `use_bedrock`, `use_vertex`, `use_foundry`, `track_progress` (default false), `use_sticky_comment` (default false; only for `pull_request` workflows), `additional_permissions` (supports `actions: read`), `allowed_bots`, `allowed_non_write_users`, `label_trigger`, `assignee_trigger`, `branch_prefix` (default `claude/`), `allow_fork_prs`, `restrict_untrusted_prs` (default true). — [usage.md](https://github.com/anthropics/claude-code-action/blob/main/docs/usage.md)
- Deprecated inputs moved into `claude_args`: `max_turns`, `model`, `allowed_tools`, `mcp_config` etc. Example: `claude_args: "--max-turns 5 --model claude-sonnet-5"`; `--allowedTools "mcp__github__list_commits,..."`. Plain-text prompts have no shell or GitHub API until tools are granted via `--allowedTools` or a `settings` permissions.allow rule. — [Claude Code docs](https://code.claude.com/docs/en/github-actions)
- Structured result: pass `--json-schema '{...}'` inside `claude_args`; the action output `structured_output` (JSON string; empty when skipped) can gate later steps, e.g. `fromJSON(steps.analyze.outputs.structured_output || '{}').is_flaky == true`. Pass outputs through `env:` to avoid shell injection. — [usage.md](https://github.com/anthropics/claude-code-action/blob/main/docs/usage.md)
- Reading CI: needs `actions: read` permission plus `additional_permissions: actions: read`; Claude can then read workflow runs, job logs and test results on the PR. — [faq.md](https://raw.githubusercontent.com/anthropics/claude-code-action/main/docs/faq.md); [Claude Code docs](https://code.claude.com/docs/en/github-actions)
- Auth: `ANTHROPIC_API_KEY`; `CLAUDE_CODE_OAUTH_TOKEN` from `claude setup-token`, "available on Pro, Max, Ultra, Team, and Enterprise plans"; token is tied to the subscription of the person who ran it; with an OAuth token "runs use your Claude subscription instead of API billing". Workload identity federation inputs: `anthropic_federation_rule_id`, `anthropic_organization_id`, `anthropic_service_account_id`, `anthropic_workspace_id` (needs `id-token: write`). Bedrock/Vertex/Foundry via OIDC, `use_bedrock: "true"` etc. — [Claude Code docs](https://code.claude.com/docs/en/github-actions)
- Who can trigger: actor needs write access and must be human unless listed in `allowed_bots`; scheduled runs are attributed to the user who last edited the cron. — same.
- Cost controls: `--max-turns`, workflow timeouts, concurrency; runs also consume Actions minutes. Concise CLAUDE.md since it is read each run. — same.
- Commits made with the default `GITHUB_TOKEN` do not trigger CI; omit `github_token` so the action authenticates as the Claude GitHub App. — same.
- App permissions are broad (Actions r/w, Checks r/w, Workflows r/w, Merge queues read, etc.). — same.
- Code Review also exists as a product without a workflow. — [Claude Code docs](https://code.claude.com/docs/en/github-actions)

### Inferences
- A fresh Actions run avoids the 200-400K re-read problem: it starts with CLAUDE.md plus a short prompt and pulls only the failed logs it needs. Context size of a fresh run was not published; it is whatever the prompt, CLAUDE.md and tool reads add.
- `claude -p` directly in a step is the cheapest path for triage (same CLI, no action overhead) [uncited; consistent with the action being built on the SDK per docs].

### Gaps
- Subscription use in Actions: the official docs list `CLAUDE_CODE_OAUTH_TOKEN` as supported setup, but I found no official statement on scheduled/automated-use terms; a GitHub issue asks exactly this ([claude-code-action #1281](https://github.com/anthropics/claude-code-action/issues/1281), [claudeissues.com 27125](https://claudeissues.com/issue/27125-question-oauth-setup-token-policy-for-scheduled-ci-cd-automation-github-actions)); a third-party blog claims a Feb 2026 ToS clarification ([activepieces](https://www.activepieces.com/blog/claude-max-automation-what-it-covers-and-costs-2026)) but I could not confirm it. Treat as unresolved; check Anthropic's terms. Subscription usage limits apply and an `ANTHROPIC_API_KEY` in the env overrides to per-token billing.
- Exact model IDs in docs examples (`claude-sonnet-5`, `claude-opus-5-5`) are as shown in the docs; not independently verified.
- `claude -p` flag details not fetched.

## 4. Waking a Claude cloud session or routine from Actions

### Takeaway
Scheduled tasks (formerly routines) have an API trigger: POST to the task's `/fire` endpoint with a bearer token and a freeform `text` field, so an Actions job can send one digest. Research preview; 30 fires/hour per task, 100/hour per account.

### Cited Findings
- Triggers: Schedule, API, GitHub. Available on Pro, Max, Ultra, Team, Enterprise; created at claude.ai/code/routines or `/schedule`; research preview, behavior and limits may change. — [Claude Code docs, scheduled tasks](https://code.claude.com/docs/en/routines)
- API trigger: add on the web only (not CLI); per-task bearer token shown once; POST `https://api.anthropic.com/v1/claude_code/routines/trig_.../fire` with headers `Authorization: Bearer ...`, `anthropic-beta: experimental-cc-routine-2026-04-01`; body `{"text": "..."}`; returns a session URL; `/fire` is for claude.ai users only, not part of the Platform API. — same.
- `text` is freeform, not parsed, wrapped in a `<routine-fire-payload>` block labelled untrusted; the saved prompt must explicitly reference the payload to act on it. — same.
- Limits: API fires 30/hour per task (shared with Run now), 100/hour per account; scheduled runs 100/hour per account; no overage on these hourly limits; subscription usage still draws down; each run is a new session. — same.
- GitHub trigger: events Pull request, Release, Issue only (no `check_run`, `workflow_run` or comment events listed); each event starts an independent new session; per-task and per-account hourly caps, excess dropped; requires Claude GitHub App; PR filters (author, title, body, base/head branch, labels, is draft, is merged). — same.
- Scheduled tasks belong to the individual account; actions appear as you; default environment has limited network access. — same.
- Header versions: two most recent previous beta headers keep working. — same.

### Inferences
- Pattern: `ci-done` job -> `curl` POST `/fire` with `text="PR #N head abc1234: required checks green, advisory X failed"`. Store the token as an Actions secret. A routine session starts fresh, so the saved prompt carries standing instructions; it cannot resume an existing builder session (not documented).
- The GitHub trigger on `pull_request` `labeled` could fire on a label that a script sets, giving a script-gated wake (the label is the gate).

### Gaps
- No documented way to inject a message into an existing running cloud session from Actions (only new sessions are created by `/fire`).
- Per-run token or turn limits not found beyond subscription usage.

## 5. OpenAI Codex in Actions

### Takeaway
`openai/codex-action@v1` runs `codex exec` and officially authenticates with an API key; ChatGPT-plan auth in CI is an advanced, trusted/self-hosted-runner option.

### Cited Findings
- Inputs: `openai-api-key`, `prompt` / `prompt-file`, `sandbox` (legacy), `permission-profile` (needs Codex CLI >= 0.138.0), `safety-strategy` (`drop-sudo` default, `unprivileged-user`, `read-only`, `unsafe`; Windows needs `unsafe`), `codex-version`, `codex-args`, `model`, `effort`, `output-schema`, `allow-users`, `allow-bots`; example posts the `final-message` output as a PR comment. — [openai/codex-action README](https://github.com/openai/codex-action)
- OpenAI docs recommend API key (`CODEX_API_KEY`) for CI; ChatGPT `auth.json` auth is for trusted persistent runners such as self-hosted, treated like a password, not for public repos; API-key use is billed at API prices rather than plan credits. — [Codex non-interactive](https://developers.openai.com/codex/noninteractive), [CI/CD auth](https://developers.openai.com/codex/auth/ci-cd-auth) (search snippets; pages blocked)

### Inferences
- With a ChatGPT plan only, the self-hosted home runner plus `auth.json` is the route; hosted runners should use an API key.

### Gaps
- `@codex` comment cloud tasks and Codex automatic PR review (plan requirements, limits, setting names): developers.openai.com was blocked and no snippet covered them. Not answered.

## 6. GitHub's own agent features

### Takeaway
Copilot coding agent, Agent HQ third-party agents (Claude, Codex) and gh-aw all exist; they cost Copilot premium requests and/or Actions minutes. gh-aw compiles markdown workflows to Actions and supports Claude and Codex engines.

### Cited Findings
- Copilot coding agent: available on Copilot Pro, Pro+, Business, Enterprise; uses both Actions minutes and premium requests; one premium request per session; overage billed if payment method set, otherwise blocked. — [GitHub docs/blog via search](https://docs.github.com/copilot/concepts/coding-agent/about-copilot-coding-agent), [changelog 2025-07-10](https://github.blog/changelog/2025-07-10-github-copilot-coding-agent-now-uses-one-premium-request-per-session/)
- Agent HQ: Claude and Codex became coding agents in public preview on 2026-02-04 for Pro+ and Enterprise, extended to Business and Pro on 2026-02-26; must be enabled in settings; each agent session consumes premium requests. — [changelog 2026-02-04](https://github.blog/changelog/2026-02-04-claude-and-codex-are-now-available-in-public-preview-on-github/), [changelog 2026-02-26](https://github.blog/changelog/2026-02-26-claude-and-codex-now-available-for-copilot-business-pro-users/)
- All Copilot plans move to usage-based billing on 2026-06-01; a legacy premium-request page applies only to remaining annual Pro/Pro+ subscribers. — [GitHub blog](https://github.blog/news-insights/enterprise-news/github-copilot-is-moving-to-usage-based-billing/) (search snippet)
- Copilot code review starts consuming Actions minutes on 2026-06-01. — [changelog 2026-04-27](https://github.blog/changelog/2026-04-27-github-copilot-code-review-will-start-consuming-github-actions-minutes-on-june-1-2026/)
- gh-aw: GitHub CLI extension (`gh extension install github/gh-aw`); workflows in Markdown with YAML frontmatter; `gh aw compile` generates a `.lock.yml`; engines Copilot, Claude Code, OpenAI Codex, Google Gemini, Pi; agent jobs read-only and sandboxed by default; writes via buffered, validated `safe-outputs` jobs; warns to use with caution; a security advisory retired versions >= 0.83.3 and < 0.85.4. — [github/gh-aw](https://github.com/github/gh-aw)
- GitHub Models: all accounts get rate-limited free access (limits vary by model: requests/min, requests/day, tokens/request, concurrent); in Actions needs `permissions: models: read` and the `GITHUB_TOKEN` against `models.github.ai`. Specific free-tier numbers conflict across third-party sources (about 15 RPM/150 RPD low tier, 5 RPM/50 RPD high tier in one). — [GitHub docs, prototyping with AI models](https://docs.github.com/en/github-models/use-github-models/prototyping-with-ai-models), [GitHub changelog 2025-09-05](https://github.blog/changelog/2025-09-05-github-actions-ai-labeler-and-moderator-with-the-github-models-inference-api)

### Gaps
- Copilot plan prices and what a Pro (personal) plan includes after 2026-06-01 not confirmed; gh-aw trigger syntax, status label and per-engine secrets not retrieved (github.github.io blocked; its Codex engine page exists at https://github.github.com/gh-aw/engines/codex/).
- Whether Claude/Codex in Agent HQ use the user's own Claude/ChatGPT subscription vs Copilot premium requests: sources say premium requests.

## 7. Actions cost and limits (private repo, personal account)

### Takeaway
Hosted Linux is $0.006/min list; included usage is a dollar allowance by plan; the announced $0.002/min charge on self-hosted runners was postponed and, per the latest sources, self-hosted remains free. A home runner avoids minute cost and allows 5-day jobs.

### Cited Findings
- Standard Linux $0.006/min, Windows $0.010/min; included compute is a monetary amount ("$300 covers 50,000 Linux minutes"); repo owner is charged; artifacts+packages share one allowance, cache 10 GB per repo; storage overage $0.25/GB-month shared artifacts, $0.07 cache. The per-plan minute table did not render. — [GitHub docs, Actions billing](https://raw.githubusercontent.com/github/docs/main/content/billing/concepts/product-billing/github-actions.md)
- GitHub announced a $0.002/min cloud-platform charge for self-hosted runners from 2026-03-01 with hosted-rate cuts of up to 39% from 2026-01-01; the self-hosted charge was postponed for re-evaluation; hosted cuts proceeded. A third-party write-up says docs as of 2026-11-12 still list self-hosted as free. — [GitHub changelog 2025-12-16](https://github.blog/changelog/2025-12-16-coming-soon-simpler-pricing-and-a-better-experience-for-github-actions/), [heise](https://heise.de/-11118027), [dev.to summary](https://dev.to/kalemi/github-actions-pricing-changes-in-2026-4g0j) (secondary)
- Concurrency (hosted): Free 20, Pro 40, Team 60, Enterprise 500 jobs; macOS 5 (Free/Pro/Team). Job limit 6 h hosted, 5 days self-hosted; self-hosted queue 24 h; run total 35 days; re-runs 50 per run. — [GitHub docs, Actions limits](https://raw.githubusercontent.com/github/docs/main/content/actions/reference/limits.md)

### Gaps
- Included minutes for Free (commonly 2,000) and Pro (3,000) were not verified in 2026 [uncited]; the docs page variable did not render. After the Jan 2026 change the allowance is expressed in dollars.
- Artifact download by agents: `gh run download` / REST artifacts API [uncited]; not verified.

## 8. Cheap CI-log triage patterns

### Takeaway
Source verification was thin here; the mechanisms below are standard but largely uncited.

### Cited Findings
- `ci-digest.yml`, `/dev-run` already exist in the repo (task statement), not external sources.
- Claude action can read job logs when `actions: read` is granted; `--json-schema` yields machine-readable verdicts such as `is_flaky`. — [faq.md](https://raw.githubusercontent.com/anthropics/claude-code-action/main/docs/faq.md), [usage.md](https://github.com/anthropics/claude-code-action/blob/main/docs/usage.md)
- A GitHub MCP server in this session exposes `get_job_logs`, `get_check_run`, `actions_run_trigger`, so agents can fetch only failed-job logs. (tool list)
- Actions limit: 50 re-runs per workflow run, so auto-rerun needs a cap. — [limits](https://raw.githubusercontent.com/github/docs/main/content/actions/reference/limits.md)

### Inferences
- Script triage (no model): `gh run view <id> --log-failed | tail -n 200`, the check-runs annotations API, and a known-flaky test list; call `gh run rerun <id> --failed` up to 1-2 times before waking a model [uncited commands; exist in gh].
- Advisory jobs: `continue-on-error: true` on a job leaves the check green, so it neither blocks nor fails the aggregator; moving advisory jobs to a separate workflow keeps them out of `ci-done` and required checks [uncited, standard Actions behaviour; verify the notification effect for the repo].
- Use a GitHub Models call (free tier) for a tiny classify-the-failure prompt only if a script cannot decide; keep fallback to no-op on rate limit.

### Gaps
- No source fetched on notification suppression for failing advisory jobs or neutral conclusions; verify empirically.
