# Third-party orchestrators for parallel AI coding agents (evidence as of 2026-11-28)

## Opus review (2026-11-28)
Checked through GitHub repository search metadata, release pages, and code.claude.com (agent-view, desktop, github-actions as `.md`). conductor.build stayed blocked.
**Corrections**
- Naming conflicts resolved: `superset-sh/superset` no longer exists as a repo name. The project is **ParadevAI/Paradev** (MIT, 16.9k stars, created 2025-10-21, pushed 2026-11-28, home paradev.com, "open-source Codex App and Conductor alternative"). `ComposioHQ/agent-orchestrator` likewise resolves to **OrchestratorInc/agent-orchestrator** (Apache-2.0, 15.3k stars, created 2026-02-13, pushed 2026-11-29, home orchestrator.inc). The "MIT, 6-7k stars" Composio figures are stale snapshots from before the move. Both read as transfer-plus-rename (GitHub redirects old URLs); the motive was not documented.
- Vibe Kanban is **not dormant**: BloopAI/vibe-kanban has 28.8k stars, Apache-2.0, a push on 2026-11-28, and latest release v0.1.46 (2026-11-15) after v0.1.44 (2026-04-24). The shutdown notice dates from v0.1.42 (2026-04-10). The releases page does not itself say "community maintained".
- Claude Squad licence is **AGPL-3.0** (not noted before); 8.9k stars; latest release v1.0.20 (2026-08-20), last push 2026-11-13.
- Claude desktop app: **Worktree is off by default** ("By default, Worktree is off and Claude works in the project folder itself"); the earlier "worktrees by default" is wrong for the current docs.
- Agent view: the idle stop applies to sessions "finished or waiting for your next message, and unattached for about an hour"; working sessions and sessions paused on a permission prompt keep running. Sessions survive sleep, stop at shutdown, and resume from disk.
**Additions**
- Agent view limitations (verbatim list): research preview; rate limits apply, "running ten agents in parallel uses quota roughly ten times as fast"; "Sessions are local"; Claude-created worktrees are deleted with the session. Sessions killed by shutdown show "failed" for up to 48 h and can be resumed; after 48 h they show as stopped.
- Desktop app: parallel sessions (+New, Cmd/Ctrl+N), split view, an optional per-session Worktree toggle, and cloud sessions on Anthropic infrastructure that continue when the app closes and support multiple repositories.
**Still unverified:** Conductor (closed source, site blocked: platform, price, Conductor Cloud); Paradev and agent-orchestrator feature claims beyond the repo descriptions.

Method note: about 28 searches/fetches. Several hosts were not reachable from this session (theregister.com, nimbalyst.com, conductor.build, vibekanban.com, rywalker.com), so facts about them come only from search-result snippets and are flagged. GitHub star counts come from page captures made on 2026-11-28 and no release dates were visible in any capture. Many comparison pages are vendor marketing (Superset, Nimbalyst, Conductor); treat them as vendor claims.

## 1. Landscape: which projects are alive, dead or renamed

### Takeaway
Active and backed: Conductor (YC-backed, Mac), Claude Code's own desktop app and `claude agents` view, the Codex app, Claude Squad (8.9k stars), the Superset desktop app and ComposioHQ agent-orchestrator (both showed large star counts but also showed rename/licence discrepancies that need a manual check), Beads (29k stars) and Backlog.md (about 3.7k). Vibe Kanban's company shut down in April 2026, yet the repo is still active (v0.1.46 on 2026-11-15). Superset is now ParadevAI/Paradev and ComposioHQ agent-orchestrator is now OrchestratorInc/agent-orchestrator (Opus review). Crystal was deprecated in favour of Nimbalyst. Sculptor is a small research preview. I found no evidence either way for several candidates (Omnara, Happy, ccpm, BMAD, spec-kit, claude-flow/ruflo, Goose, Amp, Warp, Zed, Kilo/Roo, Tembo, Terragon, Sweep, Factory); they were not checked and should be treated as unverified.

### Cited Findings
- Conductor is a Mac app from Melty Labs (YC-backed) running Claude Code and Codex (also Cursor, OpenCode per its docs), one git worktree per task, free, Apple Silicon only, Windows waitlist, no Linux. It uses your existing Claude login (API key, Pro or Max) or Codex credentials. Conductor Cloud exists (its site pages are titled "Introducing Conductor Cloud"). Mostly vendor/third-party listings, not independently verified [could not verify: conductor.build and docs.conductor.build blocked; no public source repo] — [Conductor workflows](https://www.conductor.build/workflows), [Morph review](https://www.morphllm.com/conductor-ai-coding), [Augment comparison](https://www.augmentcode.com/tools/intent-vs-conductor-macos-agent-orchestrators)
- Vibe Kanban: Bloop (the company) announced shutdown on 2026-04-10; the project continues as open source, community maintained. Release v0.1.44 (reported 2026-04-24) retired the project/kanban functionality in the app; a competitor's page says a community 0.1.45 shipped around September 2026 (not verified on GitHub) [Opus review, verified: https://github.com/BloopAI/vibe-kanban/releases — latest is v0.1.46 (15 Nov 2026), previous v0.1.44 (24 Apr), v0.1.43 (17 Apr); v0.1.42 (10 Apr) notes say "bloop, the company behind Vibe Kanban is shutting down"; repo 28.8k stars, Apache-2.0, pushed 2026-11-28. The project is active; who maintains it is not stated.] — [Vibe Kanban shutdown notice](https://vibekanban.com/blog/shutdown), [Nimbalyst write-up (competitor)](https://nimbalyst.com/blog/vibe-kanban-after-bloop-whats-next/), [releases](https://github.com/BloopAI/vibe-kanban/releases)
- Crystal was deprecated (2026-02-26 per one independent review) and succeeded by Nimbalyst; one review calls Orca "dormant" while Superset's roundup lists it as active (conflict) — [Superset vs Crystal](https://superset.sh/compare/superset-vs-crystal), [Rywalker review via search snippet](https://rywalker.com/research/mac-coding-agent-apps)
- Claude Squad (smtg-ai/claude-squad): 8.9k stars, 641 forks, tmux plus git worktrees terminal app; drives Claude Code (default), Codex, Gemini, Aider, also OpenCode and Amp; install via Homebrew or curl script, needs tmux and gh. No release date visible — [GitHub](https://github.com/smtg-ai/claude-squad) [verified: GitHub search metadata — 8,882 stars, AGPL-3.0, last push 2026-11-13; https://github.com/smtg-ai/claude-squad/releases — v1.0.20 (20 Aug 2026), v1.0.19 (17 Jun), v1.0.18 (23 May)]
- Sculptor (Imbue): MIT, 288 stars, "experimental research preview", Mac Apple Silicon and Linux (no Windows), built-in Claude Code and Imbue's Pi harness, bundles workflow skills (spec, mocks, fix-bug), not accepting many outside contributions — [GitHub](https://github.com/imbue-ai/sculptor)
- Superset: the URL superset-sh/superset returned a page titled "Paradev" (ParadevAI/Paradev), 16.9k stars, MIT, desktop macOS (Apple Silicon and Intel), Linux AppImage experimental, no Windows; worktree per agent; supports about 20 agent CLIs including Claude Code, Codex, Gemini, Cursor Agent, Copilot, Devin; free local tier, Pro adds automations, remote access, mobile; cloud workspaces on Team/Ultra; "does not proxy model calls". Conflict: Superset's own comparison page described it as source-available under ELv2. Possible rename or fetch artefact; verify before relying — [GitHub](https://github.com/superset-sh/superset), [Superset vs Sculptor](https://superset.sh/compare/superset-vs-sculptor) [Opus review, resolved: `repo:superset-sh/superset` no longer exists in GitHub search; ParadevAI/Paradev (MIT, 16,910 stars, created 2025-10-21, pushed 2026-11-28, homepage paradev.com, description "open-source Codex App and Conductor alternative. Orchestrate an army coding agents in parallel with your own subscriptions") is the same project under a new name. The ELv2 claim on superset.sh is stale or wrong for the current repo, which is MIT.]
- ComposioHQ/agent-orchestrator: search results show MIT, about 6.2k-7.3k stars, npm package `@composio/ao`, `ao` CLI, one worktree per agent, reacts to CI failures and review comments. Fetching the GitHub URL returned OrchestratorInc/agent-orchestrator (Apache-2.0, 15.3k stars, desktop apps for macOS/Windows/Linux, mobile push apps, "35+ agents", board lanes Working / Needs you / In review / Ready to merge; failed checks, review comments and merge conflicts are routed back to the owning worker; cloud agents; remote Linux hosts experimental; telemetry on by default). Looks like a rename or fork; the two sets of numbers conflict [Opus review, resolved: `repo:ComposioHQ/agent-orchestrator` no longer exists; OrchestratorInc/agent-orchestrator (Apache-2.0, 15,255 stars, created 2026-02-13, pushed 2026-11-29, homepage orchestrator.inc, "Plan, run and supervise fleets of agents from task to merged PR. Desktop (macOS, Windows, Linux) + iPhone & Android apps. Supports Claude Code, Codex & 35+ coding agents") is the current repo. The MIT/6-7k figures are older snapshots, and the licence changed to Apache-2.0.] — [GitHub](https://github.com/ComposioHQ/agent-orchestrator), [Composio blog](https://composio.dev/blog/the-self-improving-ai-system-that-built-itself), [search listing](https://meshkore-web.pages.dev/agent/composiohq-agent-orchestrator)
- Beads (Yegge): 29.2k stars, 2.0k forks, "distributed graph issue tracker for AI agents, powered by Dolt", runs on macOS/Linux/Windows/FreeBSD. Reached v1.0.0 alongside Gas Town in April 2026 (per search summary) — [GitHub](https://github.com/gastownhall/beads)
- Backlog.md (MrLesk): markdown files in git, MIT, about 3.7k stars (ecosyste.ms snapshot, possibly stale) — [GitHub](https://github.com/MrLesk/Backlog.md), [ecosyste.ms](https://awesome.ecosyste.ms/projects/github.com%2Fmrlesk%2Fbacklog.md)
- Cursor renamed background agents "Cloud Agents" (Cursor 3.5, 2026-05-20, per one blog); Google Jules GA 2026-05-19; Windsurf became "Devin Desktop" on 2026-06-02; OpenHands is MIT self-hosted; Devin Pro listed at $20/mo, Max $200 (Morph, Nov 2026) vs $20 + $2.25/ACU (older listing) — [dev.to June 2026 comparison](https://dev.to/jovan_chan_9500711396d4e6/all-7-major-ai-coding-agents-compared-in-june-2026-pricing-architecture-and-which-one-wins-by-1m0f), [Devin vs Cursor (Morph)](https://www.morphllm.com/comparisons/devin-vs-cursor), [ssojet cloud agents](https://ssojet.com/blog/best-cloud-coding-agents)

### Inferences
- The "app that wraps Claude Code in worktrees" category is crowded and churns monthly (rename, shutdown, deprecation within a year). Picking one that is open source and only a thin layer over git worktrees limits lock-in; the state that matters (issues, PRs, CI) should live in GitHub.
- Star counts alone are weak evidence; two top candidates showed name/licence mismatches in my fetches.

### Gaps
- Not checked: Omnara, Happy, CCManager, emdash (only seen as "20+ agents" in a Superset roundup), claude-flow/ruflo, ccpm, BMAD, spec-kit, Goose, Amp, Warp, Zed, Kilo/Roo, Tembo, Terragon, Sweep, Factory Droids, tmux orchestrators, Task Master stars.
- No last-release dates were visible for any GitHub capture.
- Gas Town current maintenance status beyond "v1.0 in April 2026" not verified from primary source.

## 2. Anthropic subscription policy for third-party tools (decisive for a Max plan)

### Takeaway
Anthropic's docs say OAuth (subscription) authentication is for Claude Code and native Anthropic apps; developers building products should use API keys, and third parties may not route requests through Free/Pro/Max credentials or collect Claude.ai tokens. The practical safe path for one person: run the unmodified `claude` binary (directly, via desktop app, or inside a tool that launches the real CLI in your own terminal/worktree) logged in with your own account. Tools that call the API with your OAuth token themselves are the risky category.

### Cited Findings
- Official docs: OAuth "is intended exclusively for purchasers of Claude Free, Pro, Max, Ultra, Team, and Enterprise" plans for "ordinary use of Claude Code and other native Anthropic applications"; developers building products, "including those using the Agent SDK", should use API keys; Anthropic does not permit third parties to offer Claude.ai login or "route requests through Free, Pro, Max, or Ultra plan credentials on behalf of their users"; an end user may sign in to the unmodified Claude Code binary with their own subscription, even where a platform hosts it. Advertised limits assume "ordinary, individual usage of Claude Code and the Agent SDK" — [Claude Code legal and compliance](https://code.claude.com/docs/en/legal-and-compliance)
- February 2026: Anthropic clarified the ban on third-party harnesses with subscriptions; an Anthropic staffer apologised that the docs change was confusing; personal/experimental use reportedly not targeted — [The Register, 2026-02-20 (search snippet)](https://www.theregister.com/2026/02/20/anthropic_clarifies_ban_third_party_claude_access), [The New Stack](https://thenewstack.io/anthropic-agent-sdk-confusion/)
- April 4, 2026: third-party harnesses such as OpenClaw stopped qualifying for subscription limits and draw from "extra usage" billing (secondary sources; The Register/VentureBeat reported a later reinstatement "with a catch") — [VentureBeat snippet](https://venturebeat.com/ai/anthropic-reinstates-openclaw-and-third-party-agent-usage-on-claude-subscriptions-with-a-catch/), [Hongkiat](https://www.hongkiat.com/blog/anthropic-closed-openclaw-loophole/)
- May 2026 plan to move Agent SDK, `claude -p`, GitHub Actions and third-party Agent SDK apps to a separate monthly credit pool (June 15) was paused. Official help page (updated 2026-10-07): signed in with a Claude plan, Agent SDK, `claude -p` and third-party app usage "still draw from your subscription limits"; the monthly API credits apply when running with a linked Console API key — [Anthropic help article 15036540](https://support.claude.com/en/articles/15036540-use-the-claude-agent-sdk-with-your-claude-plan)
- Claude Code GitHub Action: official docs support `CLAUDE_CODE_OAUTH_TOKEN` on Pro/Max/etc.; it consumes the subscription budget, runs on GitHub-hosted runners using Actions minutes; one third-party blog claiming subscriptions don't work is contradicted by the docs — [GitHub Actions docs](https://code.claude.com/docs/en/github-actions), [Blink article (contradicting)](https://blink.new/blog/claude-code-github-actions)

### Inferences
- Policy has flipped several times in 2026; any plan that depends on a third-party tool consuming Max quota should be re-checked against the help article above before each upgrade. The user's current cloud-session setup is first-party, so it is clearly allowed.
- Tools that spawn the real `claude` CLI in a terminal (Claude Squad, Conductor, worktree apps) sit on the permitted side by Anthropic's wording ("unmodified binary"); tools that extract and reuse the OAuth token do not.

### Gaps
- Did not read the Register May 2026 article or Anthropic's own statement on "harness" enforcement directly (host blocked).

## 3. First-party options (easiest, no new vendor)

### Takeaway
Anthropic and OpenAI now ship the core features themselves: parallel sessions with worktrees, background sessions, cloud sessions, scheduled routines (Claude) and worktrees plus automations (Codex app). For a Max plan these are the lowest-risk way to cut orchestration overhead.

### Cited Findings
- Claude Code `claude agents` (agent view, research preview): one screen for all background sessions; `claude --bg "<prompt>"` dispatches; sessions persist under a supervisor; each editing session is moved into its own git worktree under `.claude/worktrees/`; commits, pushes and opens a draft PR, "never pushes to main or master, force-pushes, or merges"; `claude agents --json --all` for scripting; notifications on needs-input/finish/fail; sessions waiting on permission prompts stay blocked; idle unattached sessions may stop after about an hour unless pinned; reboot stops sessions; each session uses quota independently — [Agent view docs](https://code.claude.com/docs/en/agent-view) [verified: https://code.claude.com/docs/en/agent-view.md — "Agent view is in research preview"; worktree under `.claude/worktrees/` before editing (skipped if already in a linked worktree or not a git repo; `worktree.bgIsolation: "none"` turns it off); "Commit and push: Claude commits without asking, and pushes the branch when the repository has a remote" / "Never: pushing to `main` or `master`, force-pushing, and merging"; `claude --bg` cannot be combined with `-p`; `--agent`, `--name`, `--resume <id> --bg`, `--exec` exist; the one-hour stop applies only to finished or waiting sessions, and the process restarts on attach; sessions survive sleep but "stop if the machine shuts down"; failed sessions are resumable within 48 h. Limitations: research preview, quota scales with session count, sessions are local, worktrees are deleted with the session.]
- Desktop app rebuilt 2026-04-14 around parallel sessions [Opus review correction: current docs say "By default, **Worktree** is off and Claude works in the project folder itself"; turn it on per session. Parallel sessions via +New / Cmd/Ctrl+N, split view, side chats, cloud sessions that "continue even if you close the app" and support multiple repositories. verified: https://code.claude.com/docs/en/desktop.md]: worktrees (optional), cloud sessions (continue when the app is closed; Pro/Max/Team; share rate limits with other usage), Routines (scheduled cloud automations with daily run caps by plan) — [Anthropic blog](https://claude.com/blog/claude-code-desktop-redesign), [MacRumors](https://macrumors.com/2026/04/15/anthropic-rebuilds-claude-code-desktop-app), [desktop docs](https://code.claude.com/docs/en/desktop)
- Codex app: macOS, and Windows since 2026-03-04 with a native sandbox; built-in worktrees; automations run in dedicated background worktrees; usage included in ChatGPT plans (launch promo of doubled limits was temporary; current status not shown) — [OpenAI announcement](https://openai.com/index/introducing-the-codex-app/), [Codex app docs](https://developers.openai.com/codex/app)
- Cloud-agent products (Devin, Cursor Cloud Agents, Jules, Copilot-style) run agents in vendor sandboxes and open PRs; pricing is separate from Claude Max / ChatGPT plan (except Codex) — [ssojet](https://ssojet.com/blog/best-cloud-coding-agents), [Morph](https://www.morphllm.com/comparisons/devin-vs-cursor)

### Inferences
- A reasonable no-new-vendor baseline: `claude agents`/`--bg` for local fan-out, cloud sessions plus GitHub Actions for unattended runs, Codex for a second quota pool. Local sessions need the machine awake; cloud sessions do not.

### Gaps
- Plan tiers and rate-cap numbers for agent view, Routines and cloud sessions were not captured (page truncated). Whether C++ builds fit cloud-session containers was not researched.

## 4. Token efficiency: what tools actually do

### Takeaway
None of the orchestrator apps I examined publish token measurements or cost per merged PR. Their efficiency story is structural: one fresh session per task in its own worktree, state in git/PR/issue systems, and push or notify the human instead of polling. The big saving available to this owner is architectural (no long-lived coordinator; event-driven wakes by cheap scripts), not a specific product.

### Cited Findings
- No published cost-per-merged-PR benchmark found; blogs offer heuristics only: subagents about 2-3x, agent teams about 7x token cost versus single session; parallel sessions scale roughly linearly with count; prompt caching reads at about 10% of input price; a 400-line CLAUDE.md adds about 3,000 tokens per session — [MindStudio](https://www.mindstudio.ai/blog/claude-code-subagents-cost-tokens), [CloudZero](https://cloudzero.com/blog/claude-code-agents/), [handbook benchmarks](https://joeyyu23.github.io/claude-code-handbook/en/book3-architect/benchmarks), [DEV post](https://dev.to/onlineeric/claude-code-sub-agents-burn-out-your-tokens-4cd8)
- Agent SDK docs: with subagents the top-level usage undercounts; use per-model usage for whole-tree cost accounting — [cost tracking docs](https://code.claude.com/docs/en/agent-sdk/cost-tracking)
- Superset page: worktrees do not sandbox processes; runs agents on your own subscriptions; does not proxy model calls — [GitHub](https://github.com/superset-sh/superset)
- Orchestrator-style tools (OrchestratorInc/agent-orchestrator) route CI failures, review comments and merge conflicts to the owning worker session rather than a coordinator, and use a board and mobile push so the human is the notification target; no token numbers given — [GitHub](https://github.com/ComposioHQ/agent-orchestrator)
- Claude Code agent view reads session state as JSON without opening transcripts, which allows cheap script-driven triage — [Agent view docs](https://code.claude.com/docs/en/agent-view)
- Cheap-model triage: commonly recommended (run subagents on Sonnet, clear/compact context, one task per session) but only in blogs — [Betterstack cost guide](https://betterstack.com/community/guides/ai/claude-code-token-costs/), [playbook](https://ao92265.github.io/claude-code-playbook/docs/cost-guide/)
- Claude Code GitHub Action CI-fix loops can retrigger on every CI failure or review comment; recommended guards: exclude Claude's own branches in the `if:` condition and cap `--max-turns` (about 10) — [botmonster guide](https://botmonster.com/ai/claude-code-ci-cd-automate-pr-reviews-github-actions/), [Medium (unverified)](https://levelup.gitconnected.com/anthropic-code-review-auto-fix-pr-911571780aa3)

### Inferences
- The owner's 660K-token coordinator problem is solved by design in every tool above (no coordinator session that accumulates context): a thin non-LLM dispatcher reads PR/CI state and only wakes a worker on its own branch.
- Per-event waking is the likely biggest hidden cost; tools that route events to the owning branch's session (agent-orchestrator style) still re-read that worker's context, so keep task sessions short and small.

### Gaps
- No vendor or user measurement of tokens per merged PR for any orchestrator. The owner's own measurement (15% of weekly allowance for 23 PRs) is the only comparable datum and should be logged per session going forward.

## 5. Task and memory layers

### Takeaway
Beads is the most popular and most discussed state layer, with real praise and real reliability complaints; Backlog.md is a simpler markdown alternative. No source measured token overhead versus benefit. For this repo, which already uses GitHub issues, labels and docs-based state, an extra tracker is optional.

### Cited Findings
- Beads claims context savings by letting agents query the next ready task rather than load a task file; "semantic memory decay" summarizes old closed tasks; `bd prime` and `bd remember` inject workflow context and memories. README does not quantify token savings — [GitHub](https://github.com/gastownhall/beads), [Better Stack guide](https://betterstack.com/community/guides/ai/beads-issue-tracker-ai-agents/)
- Thoughtworks Radar entry: agents retain plans and newly discovered tasks across sessions and compaction (single-source assessment) — [Thoughtworks Radar](https://www.thoughtworks.com/en-us/radar/tools/beads)
- Mixed user reports on HN: one user said Beads "fell apart for me after a couple weeks of moderate use on two different projects", another that it "keeps breaking often with each release", another uses it "but not as Steve intended" — [HN thread](https://hn.nuxt.dev/item/46624883), [HN item](https://alt-hn.vercel.app/item/46688101)
- Backlog.md: tasks as markdown files in a git repo with a CLI, MCP/CLI support for Claude Code, Codex, Gemini, Kiro — [GitHub](https://github.com/MrLesk/Backlog.md)
- Searches found nothing usable on Task Master, ccpm, BMAD, spec-kit or MCP memory servers' overhead.

### Inferences
- Anecdotes suggest a structured tracker pays off when many agents run in parallel with real dependencies; overhead (setup, epics, dependency modelling, version churn) is real. With a GitHub-issue workflow already in place, a markdown/Git-native layer is lower risk than a Dolt-based one.

### Gaps
- No controlled comparison of with/without any memory or task layer; Task Master, spec-kit, BMAD, MCP memory servers not researched.

## 6. Cost and unattended-operation evidence (Gas Town and others)

### Takeaway
The most ambitious orchestrator (Gas Town) is openly expensive and aimed at API-scale spend, not a $20-$200 plan.

### Cited Findings
- User report: "50+ specs at my Gastown cost nearly $800"; an analysis piece says running about 20 concurrent instances needs multiple accounts to dodge rate limits and can burn hundreds of dollars in a weekend; an unverified Korean summary claims $2,000-5,000 per month for Yegge himself; HN commenters split on whether cost beats an engineer — [HN thread](https://hn.nuxt.dev/item/46624883), [Substack](https://trilogyai.substack.com/p/the-prius-of-gastown), [GeekNews](https://news.hada.io/topic?id=26091)
- Gas Town has a separate meme token ($GAS) community-launched, and controversy about it clouds reporting — [HTX news (low quality)](https://www.htx.com/news/behind-gass-80-plunge-why-focusing-on-work-became-a-reason-t-mz4g7PrQ/)
- Third-party blog: cost for parallel agents scales roughly linearly; a "$150 in 3 hours" agent-teams anecdote exists — [Towards AI](https://pub.towardsai.net/i-burned-150-in-3-hours-using-claude-code-agent-teams-232811baaa24), [Autonomous.ai](https://www.autonomous.ai/en-FI/ourblog/how-much-does-claude-code-cost-to-run-in-parallel)

### Gaps
- No hard data for hours-long unattended runs on a Max plan other than the owner's own run.

## 7. Failure modes and mitigations (2026 reports)

### Takeaway
Reported failures: conflicts from mis-declared independence, duplicated work, false "done" reports, runaway spawning/cost, and permission-bypass security. Mitigations are consistent: worktree per task, single owner of final merge state, verify rather than trust, budget caps, containers.

### Cited Findings
- Worktrees do not sandbox processes and merges can still conflict — [Superset/Paradev page](https://github.com/superset-sh/superset)
- Merge-conflict spikes come from decomposition errors (dependent tasks treated as independent); 21 agents on one codebase produced duplicate work and conflicting PRs without coordination structure; orchestrators report success on work that breaks at runtime; one run cost about 10x expectation or never finished from endless spawning; fixes: per-agent worktree, structured handoffs, run budgets, permission gates, one agent owning final state — [dev.to postmortem](https://dev.to/dibi8/multi-agent-pipeline-postmortem-5-ways-subagent-orchestration-goes-wrong-2026-i0e), [21-agents report](https://dev.to/seakai/the-3-failure-modes-we-hit-running-21-ai-agents-on-one-codebase-p09), [Splunk](https://www.splunk.com/en_us/blog/artificial-intelligence/multi-agent-system-failures.html). The "$47K in eleven days" LangChain figure is second-hand and unverified.
- Security: Docker reports at least ten public incidents (to Feb 2026) of agents acting with excessive autonomy across six tools; Nx malware attempted `claude --dangerously-skip-permissions` to harvest files; Vercel and Simon Willison advise containers/VMs for unattended agents since permission flags alone are insufficient — [Docker](https://www.docker.com/blog/coding-agent-horror-stories-the-security-crisis-threatening-developer-infrastructure/), [Vercel](https://vercel.com/i/claude-code-dangerously-skip-permissions), [Simon Willison](https://simonwillison.net/2025/Oct/22/living-dangerously-with-claude/)
- Claude agent view: never merges or force-pushes by default; permission prompts block background sessions until attended — [Agent view docs](https://code.claude.com/docs/en/agent-view)

### Inferences
- Merge queue plus required CI checks plus branch protection (GitHub features, not tool features) is the strongest generic mitigation [Opus review: merge queue is organization-only, so it is unavailable on this personal account; branch protection, rulesets and auto-merge on a private repo need GitHub Pro]; the owner's existing lead-merges-after-Architect-review process already is a "single owner of final state".

### Gaps
- No rigorous 2026 failure-rate study found; evidence is practitioner blogs. No specific merge-queue-with-agents write-up fetched.

## 8. Recommendation by stage (my synthesis; evidence-based but a judgement)

### Takeaway
Stage 1 stays first-party; Stage 2 adds a thin local dispatcher or desktop worktree app; Stage 3 adds a full orchestrator with a state layer and sandboxes only if Stage 2 proves the token problem is fixed.

### Inferences
1. This weekend (easiest): stay with Anthropic and OpenAI first-party tools. Use `claude agents` / `claude --bg` plus cloud sessions for builders, GitHub Actions for CI, a small script or Routine instead of an LLM coordinator that watches PR/CI state via `gh` and wakes only the owning session; use the Codex app (worktrees, automations) on the $20 plan as a second quota pool. Cost: nothing new. Trade-off: agent view is research preview; local sessions stop on reboot and block on permission prompts; limits are shared.
2. After a week: add a worktree-per-task desktop or terminal tool that launches the real `claude`/`codex` CLIs: Conductor (Mac, free, YC-backed) if on Apple Silicon; Claude Squad (tmux, 8.9k stars) for terminal/Linux; Paradev (formerly Superset, MIT) or OrchestratorInc agent-orchestrator (formerly ComposioHQ, Apache-2.0) if you need Windows/Linux and CI-feedback routing (names resolved in the Opus review). Keep task state in GitHub issues (optionally Backlog.md). Treat Vibe Kanban with caution: its company shut down, though releases continue (v0.1.46, 2026-11-15). Trade-off: more quota burn from parallel sessions; most are young.
3. Most capable: an event-driven orchestrator that routes CI/review feedback to the owning worker (agent-orchestrator class), per-task containers or VMs, budgets and kill switches, and a structured task store (Beads or GitHub-issue-backed); consider API keys (billed per token) for unattended fleets since Anthropic's terms steer products and automation to API keys. Gas Town is the extreme end and is expensive per user reports. Trade-off: DevOps burden, per-token cost, tool churn.

### Gaps
- None of the recommended tools was tested here; claims about CI-feedback routing are vendor README claims. Pricing for Conductor Cloud, Superset Pro and Cursor/Devin tiers was not captured. Hosts blocked in this session: theregister.com, nimbalyst.com, conductor.build, vibekanban.com, rywalker.com.
