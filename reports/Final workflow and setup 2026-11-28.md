<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Final workflow and setup (owner's copy, not posted)

**For:** the owner, then the Claude Architect for review and implementation.
**Rests on:** the three reports in this folder, and the owner's decisions of 2026-11-28.
**Status:** proposal. Nothing here is a ruling until the Architect adopts it. It is not in the repository.

## 0. Decisions applied

| # | Decision | Owner's answer |
|---|---|---|
| 1 | Engine-neutral roles (`docs/roles/LEAD.md`, `BUILDER.md`), claim lock instead of "one lead at a time" | Yes |
| 2 | Short builders: lanes and "keep working" retired, a builder ends at push | Yes |
| 3 | Result = handoff note + script-added verdict line | Yes |
| 4 | `lab/verdict` required; script enables auto-merge for green `merge: lead` tasks | Yes |
| 5 | Review queue by label; inbox row written at ruling time; script applies `architect-ready` | Yes |
| 6 | Track W first; #843 and the promotion script before PROMO Random; one issue-rewrite run | Yes |
| 7 | Agents get their own GitHub identity | Yes: a **GitHub App** (§3.1) |
| 8 | Several green PRs | **Require branches to be up to date** (more CI, safest merges) |
| 9 | Cheap third-party engine | Skip for now |

New owner requirement (2026-11-28): **no agent is started by hand**, and the laptop needs no Python setup today.

## 1. What changes from the reports: the loop moves into GitHub Actions

The reports put the dispatcher (`tick.py`) on the laptop. To start agents automatically with no laptop setup, it runs instead **on GitHub-hosted runners**, which are free for a public repository. This is not the self-hosted runner the report rejected: nothing runs on your computer, and nothing on your computer is reachable.

| Piece | Runs where | Started by | Model |
|---|---|---|---|
| Verdict (`lab/verdict` per head) | GitHub Actions (`ci-digest.yml`) | every finished CI workflow | none |
| **Tick** (dispatcher) | GitHub Actions, `agent-tick.yml` | your `status/ready` label, a finished CI run, and a cron every 10 minutes as a safety net | none |
| **Builder** | GitHub Actions, `agent-build.yml`, one job per task | Tick, when a slot is free (start with 2) | `claude -p` with your Max plan's token |
| **Fixer** | GitHub Actions, `agent-fix.yml` | Tick, on a red verdict for a `task/*` PR; at most 2 rounds | `claude -p` |
| Lead exception run | Claude cloud session (or local Codex) | you, only when the board shows exceptions | Sonnet / Codex |
| Architect | GitHub Actions (`agent-architect.yml`) or a Claude cloud session | Tick, for reviews and `now` rulings only, plus one daily run (§8.4) | Opus |
| Codex fallback | Codex cloud (`@codex …` on a PR) or your local Codex | you or Tick (see §5) | Codex |

**Your routine job: none.** The Architect writes a long queue ahead of time. A script releases each task the moment its dependencies merge, and the Architect adjusts the queue inside runs that happen anyway (§8). You answer only owner-only decisions on the board.

**Stop switch:** put `agents/paused` on the pinned board issue. Tick checks it first on every run.

### 1.1 One task, end to end

1. Issue #N gets `status/ready` + `effort/standard`. Either the Architect wrote it ready, or the script released it when its last dependency merged (§8.2). Tick trusts it only on issues written by the owner's login.
2. Tick checks for a free slot, `agents/paused`, a cooldown, and that the task's paths don't include `.github/`. It writes a claim comment with an expiry and dispatches `agent-build.yml` for #N.
3. The builder job does the following:
   - checks out `main` **without** write credentials;
   - installs the build tools (same steps as Lab CI) and the `claude` CLI;
   - runs `claude -p` with the builder role file and the issue body, written by you. The model can read, edit, build, test and commit. It **cannot push, cannot call GitHub, and never sees the App token**.
4. Script steps, no model:
   - The path check compares the diff with the issue's allowed paths. If it fails, the script labels the issue `status/blocked`, names the file and ends, so no CI run is spent.
   - Otherwise it mints the App token, pushes `task/N-slug`, opens the PR as **ready** with `Closes #N`, and posts the model's handoff note.
   - It enables auto-merge if the issue says `merge: lead`, and writes a usage line (tokens by type) to the job summary.
5. CI runs. When Lab CI, Golden and M1 paired all finish, `lab/verdict` goes green or red.
6. Tick reacts to the verdict:
   - **Green:** it appends `Verdict: success at <sha>` to the handoff note, which makes the Result. If the PR is behind `main`, it updates the branch, **one PR at a time** (decision 8). Auto-merge then fires.
   - **Red:** it starts a fixer (round 1 or 2). After two failed rounds, the task goes to the board.
   - **Needs review:** it labels the PR `needs/architect`, then applies `architect-ready` once two reviews wait or one has waited 45 minutes, at most once an hour.
7. The PR merges and the issue closes. The ledger line stays in the PR's summary comment.

### 1.2 When a plan runs out

- **Claude limit:** the builder job ends without a push. Tick sees the limit text in the output, labels the issue `agents/cooldown` with the reset time, keeps `status/ready`, and starts no Claude jobs until the reset. It never retries the same engine in a loop. (Neither vendor documents the exit code at a limit, so the job matches the text: "You've hit your session limit" or "weekly limit".)
- **Codex fallback, cloud, no laptop:**
  - **Fix a red PR:** comment `@codex fix the CI failures, following docs/roles/BUILDER.md` on the PR. This starts a Codex cloud task on the PR, on your Plus allowance, which the cloud and the CLI share.
  - **Start a new task:** whether `@codex` in a plain issue comment starts a task is **not confirmed**. Until it is, start new tasks through your local Codex: open it in a clone and say `build: #N`.
- **Architect limit:** review tasks wait, and nothing else does (SR19).

### 1.3 What it costs

| | Trial | This design |
|---|---|---|
| Cache-read tokens for 23 PRs | 595M (measured) | 105–235M (estimate) |
| Per merged PR | 25.9M | 5–10M |
| Coordinator | 196M | 0 for Tick (a script); 1–2M per exception run |
| CI waiting and acknowledgements | 47–73% of heavy builder sessions | 0 |

Builders on Actions load no MCP connectors, so their fixed prefix is smaller than a cloud session's (the trial measured 55–76K, mostly tool schemas). Expect the upper half of the range until the issues are rewritten and Tick is tested.

- **Actions minutes:** free on standard runners for a public repository.
- **Up-to-date rule:** each merge forces a CI rerun on the next green PR. That costs free minutes, plus a fixer if a flaky check trips. This is why the flaky-check root causes move up (proposal §5.3).

**Acceptance test:** the first 10 merged PRs average under 10M cache read each, no session goes above 250K context, and no model turn is triggered by a CI event.

## 2. Today vs later

| When | What | Who |
|---|---|---|
| **Today** | GitHub setup in §3 (about 45–60 minutes) | You |
| **Today** | Claude and Codex settings in §4 (about 15 minutes) | You |
| **Today, optional** | Builders in cloud sessions end at push and don't subscribe to PRs (prompt change only) | You, in any builder prompt |
| **Next Architect run** | Review this file. Write the role files and the `build: #N` trigger. Write `agent-build.yml`, `agent-fix.yml` and a minimal `agent-tick.yml` (workflow files are the Architect's, SR4). Adjust track W (§6) | Architect |
| **After that** | Track W tasks run **through the new workflow itself**: you label them and they build | Automatic |
| **When W0-1 has reported on one real PR** | Add `lab/verdict` as a required check (§3.5) | You |
| **Later** | Laptop loop for local Codex, with `engines.py` and a PAT on the agent identity. Optional, not needed for automation | Later task |

## 3. GitHub setup (do now)

### 3.1 Create the agent's GitHub App (decision 7)

This App is the agents' identity. Its pushes trigger CI, which the default `GITHUB_TOKEN`'s pushes do not. Scripts can tell its comments from yours.

1. github.com → your avatar → **Settings** → **Developer settings** → **GitHub Apps** → **New GitHub App**.
2. **Name:** e.g. `wirescape-lab-agent` (must be unique on GitHub; add a suffix if taken). **Homepage URL:** the repository URL.
3. **Webhook:** untick **Active**. Tick talks to GitHub; GitHub never calls the App.
4. **Repository permissions** (everything else stays *No access*):

   | Permission | Level | Why |
   |---|---|---|
   | Contents | Read and write | push `task/*` branches |
   | Pull requests | Read and write | open PRs, auto-merge, update branch |
   | Issues | Read and write | claims, labels, board |
   | Commit statuses | Read and write | read the verdict; recompute a stuck one |
   | Checks | Read-only | read CI results |
   | Actions | Read and write | dispatch builder and fixer jobs |
   | Metadata | Read-only | required |
   | **Workflows** | **No access** | the agents can never change `.github/workflows/`; GitHub refuses such pushes |
   | **Administration** | **No access** | no settings or protection changes |

5. **Where can this GitHub App be installed?** → **Only on this account**. Click **Create GitHub App**.
6. On the App's page, note the **App ID**. Scroll down → **Generate a private key**. A `.pem` file downloads.
7. Left menu → **Install App** → your account → **Only select repositories** → `wirescape-lab` and `wirescape-test`. **Never `wirescape-pi`** or your other private projects.

### 3.2 Create the Claude token (needs the `claude` CLI once, not Python)

1. On your laptop, install Claude Code with the native installer from the Claude Code docs (`curl -fsSL https://claude.ai/install.sh | bash` on macOS/Linux, `irm https://claude.ai/install.ps1 | iex` in Windows PowerShell). This takes about 2 minutes. Or use any machine that already has it.
2. Run `claude setup-token`, approve in the browser, and copy the token it prints. It lasts **one year**, so set a reminder for 2027-11. It runs on your Max plan, not API billing, and draws on the same allowance as your cloud sessions.
3. Treat it like a password. If it ever leaks, generate a new one and replace the secret.

### 3.3 Store the secrets in a protected environment

1. `wirescape-lab` → **Settings** → **Environments** → **New environment**, named `agents`.
2. **Deployment branches and tags** → **Selected branches** → add `main` only. A workflow on any other branch then cannot read these secrets.
3. Under the `agents` environment, add:

   | Kind | Name | Value |
   |---|---|---|
   | Secret | `CLAUDE_CODE_OAUTH_TOKEN` | the token from §3.2 |
   | Secret | `AGENT_APP_PRIVATE_KEY` | the whole `.pem` file, including the BEGIN/END lines |
   | Variable | `AGENT_APP_ID` | the App ID |
   | Variable | `OWNER_LOGIN` | your GitHub login |

4. Delete the `.pem` from Downloads, or move it into a password manager.

### 3.4 Repository settings

**Settings → General → Pull Requests**
- ✅ Allow auto-merge
- ✅ Automatically delete head branches
- ✅ Always suggest updating pull request branches
- Leave the merge methods as they are today.

**Settings → Actions → General**
- **Fork pull request workflows from outside collaborators:** *Require approval for all external contributors*.
- **Workflow permissions:** *Read repository contents and packages permissions*. Workflows ask for more per job.
- ⬜ Leave **Allow GitHub Actions to create and approve pull requests** off. The App opens PRs, not `GITHUB_TOKEN`.

### 3.5 Branch protection on `main` (Settings → Branches, or Rules → Rulesets)

**Now:**
- ✅ **Require branches to be up to date before merging** (decision 8).
- **Check required approvals.** If the rule requires approving reviews, auto-merge never fires for `merge: lead` tasks. Either set it to 0 and rely on the Architect's label gate for review tasks, or tell the Architect so it designs around it.
- **Bypass list:** the agent App must **not** be on it. "Do not allow bypassing" is already on for administrators. Keep it.

**Not yet:**
- ⚠️ **Do not add `lab/verdict` as a required check today.** It doesn't exist until W0-1 merges, and a required check that never reports blocks **every** merge.
- Add it after it has reported on one real PR, next to the seven Lab CI jobs.

Repositories on personal accounts have no merge queue, so Tick updates one green PR at a time instead.

### 3.6 Labels (Issues → Labels; create those that are missing)

| Label | Meaning | Who applies it |
|---|---|---|
| `status/ready` (exists) | released; an agent may take it | Tick on merge (script), Architect, lead, you; never a builder |
| `status/queued` | written, waiting on `depends:` | Architect, lead |
| `needs/owner` | an owner-only decision | Tick, Architect, lead |
| `effort/light`, `effort/standard`, `effort/heavy` | tier → Haiku, Sonnet, Opus | you |
| `agents/paused` | stop switch, on the board issue | you |
| `agents/cooldown` | engine limit hit; the comment holds the reset time | Tick |
| `agent/claimed` | a builder holds it (the claim comment has the expiry) | Tick |
| `fix-round/1`, `fix-round/2` | fixer rounds used | Tick |
| `status/review`, `status/blocked`, `needs/architect`, `architect-ready`, `review-required` (exist) | unchanged | as today, plus Tick |

### 3.7 Board issue

1. Create an issue titled **Agent board**. Body: "Tick rewrites this body. Add `agents/paused` to stop all agents."
2. **Pin** it (issue page → *Pin issue*).
3. **Add `agents/paused` now.** It stays paused until the Architect's workflows are merged and you have read them. Removing the label is your "go".

## 4. Claude and Codex app settings

### Claude (claude.ai)
- **Settings → Connectors / GitHub:** the Claude GitHub App stays installed on **selected repositories only**: `wirescape-lab`, `wirescape-test`, and `wirescape-pi` for the Architect's merges there. The builders in Actions don't use it; they use your agent App.
- **Usage:** if your plan offers extra paid usage beyond the plan limit, leave it off, or set a monthly cap. Builder jobs should stop at the plan limit, not bill.
- **Cloud environments:** nothing to change today.
- **Repository change for the Architect:** remove `subscribe_pr_activity`, `unsubscribe_pr_activity` and `send_message` from `.claude/settings.json` (proposal §1).

### Codex (ChatGPT)
- **Connect GitHub:** ChatGPT → **Settings → Plugins** (some versions say *Apps*, or *Connectors*) → **GitHub** → install the **ChatGPT Codex Connector** → **Only select repositories** → `wirescape-lab` and `wirescape-test`. **Not `wirescape-pi`**, since GPT agents never write there.
- **Code review:** chatgpt.com/codex → Settings → Code review. Enable it for `wirescape-lab` so `@codex review` and `@codex <task>` work in PR comments. Turn **Automatic reviews off**: an automatic review of every PR drains the Plus pool you keep as fallback. Use `@codex review` only on PRs under contract review (advisory, never an approval).
- **Codex cloud environment for `wirescape-lab`:** **Agent internet access: Off.** No setup script today. Setup scripts run with full internet and are trusted code, so the Architect should review any later script.
- **Local Codex:** nothing to change. Its fallback use is to open it in a clone and say `build: #N` (once the role file exists), or `lead:run`.
- **Unconfirmed:** whether Codex cloud's PRs post as the connector bot or as your account. If they post as you, Tick cannot tell them from your actions. So Tick should only **read** Codex PRs as work, never trust labels on them. The Architect should check one real Codex PR.

## 5. Security rules the workflows must follow (for the Architect)

1. **Trust check.** Tick acts on `status/ready` only when `github.event.sender.login == vars.OWNER_LOGIN`, or, on cron, when the label's last `labeled` event in the issue timeline came from that login.
2. **Prompt input.** The prompt contains only the issue body, and the issue's author must be the owner. It never includes other people's comments. The fixer prompt is the digest (script output) plus the builder's handoff note.
3. **The model never holds a write credential.** Use `actions/checkout` with `persist-credentials: false`, and mint the App token in a step *after* `claude -p` ends. The model's tools are limited to read, edit, build, test and `git add`/`git commit`, with no network tools and no `gh`.
4. **Secrets only on `main` workflows** (environment `agents`). The App has no Workflows permission, so an agent cannot change the workflows that hold the secrets.
5. **Fixer trigger:** a `workflow_run` or verdict event only if the head repository is `wirescape-lab` itself, the branch matches `task/*`, and the PR was opened by the agent App. Fork PRs never start an agent.
6. **Public logs:** don't print model transcripts or the JSON output into logs. The job summary holds only the usage line and the handoff note.
7. **Devices off, headless builds only**, same as Lab CI.
8. **Caps:**
   - `--max-turns` per tier;
   - job `timeout-minutes: 90`;
   - 2 builder slots;
   - 2 fixer rounds;
   - Tick in a `concurrency` group so two ticks never act at once (this replaces the claim lock for Tick itself).

## 6. Track W, adjusted for Actions

| Task | Change from the proposal |
|---|---|
| W0-1 verdict | Unchanged. It is the first task to run through the new builder |
| W0-2 local gate | `paths_check.py` and `dev.py accept` reading the issue body. It runs **as a step of `agent-build.yml`**, before the push, not on the laptop |
| W0-3 role files | Unchanged, plus the `build: #N` trigger in `CLAUDE.md` and `AGENTS.md`. The builder role file must say: skip the Architect protocol, read only AGENTS, the role file and the issue |
| W0-4 / W0-5 tick | Same script, but run by `agent-tick.yml` with the App token instead of a laptop loop. The read side merges first and runs `--dry-run` into the board for a day |
| W0-6 engines | **Split.** v0: `agent-build.yml` / `agent-fix.yml` (Architect-written, since they are workflows). Later: `engines.py` for a laptop Codex lane. Optional |
| Bootstrap | The Architect writes the role files and the three workflows in one reviewed PR, with Tick v0 kept minimal. You read it, merge it, and remove `agents/paused`. After that, W0-1, W0-2 and W0-4 are labelled `status/ready` and build themselves |

## 8. Fully automatic queue (owner, 2026-11-28, revised)

Design rule, from the reports: **scripts handle facts, models handle judgement, and no model wakes for a fact.** Unblocking a task when its dependency merges is a fact. Choosing what to build next is judgement.

### 8.1 The queue is written ahead, by the Architect

- **Bootstrap run (now).** The Architect writes a **long queue**: every remaining task it can specify from the roadmap and proposal 0026, not only today's open tasks. This is the issue-rewrite run of decision 6, extended.
- **Each issue carries a fixed block:** `paths:`, `read first:`, `done when:` (commands), `effort:`, `merge: lead|architect`, `depends: #a #b` (or `none`), `release: auto|architect|owner`.
- **Labels:**
  - A task with all its dependencies closed gets `status/ready`.
  - Every other task gets **`status/queued`** (new label).
- **No wake for queue work.** Later runs only **check and adjust** the plan and the queue: they rewrite, split, reorder or add tasks. Whatever the run was for, it does this as one step.

### 8.2 Unblocking needs no model and no wake

**Can a merge remove a label without a wake? Yes.** The PR's `Closes #N` closes issue #N when it merges, and GitHub fires an `issues: closed` event. A workflow triggered by that event runs a script of a few seconds, with no model and 0 tokens:

1. Find open issues whose `depends:` line names #N.
2. For each one, if every listed dependency is closed **as completed**, and it says `release: auto`, swap `status/queued` → `status/ready`. Add the `effort/…` label from its block and leave a one-line comment ("Released: #N merged").
3. If it says `release: architect` or `release: owner`, put it on the board as "unblocked, waiting for release" instead.

This is part of Tick (`agent-tick.yml` also listens to `issues: closed`), so the next free builder slot picks the task up in the same run. A dependency closed as *not planned* never releases anything; it goes to the board for the Architect.

**Trust:** the script acts only on issues written by the owner's login, which includes Architect and lead sessions. Builders act as the agent App and cannot queue or release work.

### 8.3 Roadmap status is generated, not edited

- **Not recommended: agents editing ROADMAP.md on each review or merge.** Every status edit would be a docs PR, with its own CI run, merge and conflicts. That is the churn the trial paid for (about 15 docs-only PRs, D29). It also gives builders write access to a planning file.
- **Instead, Tick regenerates the status** from issue and PR state on every run and writes it into the pinned board issue. That costs no tokens and no PR. Per track it shows: merged, in flight (PR + verdict), ready, queued (waiting on #x), blocked, needs Architect, needs owner.
- **ROADMAP.md keeps only the plan:** order, gates and milestones. It is the Architect's file and changes only when the plan changes.
- **Every Architect and lead run reads the board first.** It is the up-to-date roadmap.

### 8.4 The inbox, and when the Architect runs

- **Tick only adds to the inbox. It never wakes the Architect for queue work.** The inbox is the `needs/architect` label search (decision 5), so adding to it is a label or one standing issue, not a docs PR.
- **Queue low.** When fewer than 3 tasks are `status/ready`, Tick opens (or updates) one issue, **"Queue low"**, labelled `needs/architect`, listing what is ready, queued and blocked. The next Architect run handles it as one of its steps. Tick closes the issue once the count is back to 3 or more.
- **What actually wakes the Architect:**
  - reviews waiting (two waiting, or one waiting 45 minutes; at most once an hour);
  - a `now` ruling;
  - one daily safety run.
- **Every Architect run, whatever the reason:**
  1. Read the board.
  2. Rule on reviews.
  3. Handle the inbox, including "Queue low".
  4. Check and adjust the queue.
  5. End.

  A queue-only run never happens. Because the queue is written long ahead, the daily run is enough to refill it.
- **Also checked each run:** the Architect knows which open PRs unblock which tasks (the board shows "queued, waiting on #x"). If a review it approves will release tasks that need adjusting, it adjusts them in the same run, before the merge releases them.

### 8.5 The lead's part

A lead exception run (Claude or Codex, owner-started or on its own schedule later) acts on board lines within the standing rules. It can:

- re-order ready tasks;
- release a `release: architect` task only where the contract already delegates that release;
- split a stuck task;
- fix an issue's block (paths, done-when);
- move a task down an effort tier after a failed round.

It cannot write new design or loosen gates. It uses the same board and labels, so a lead run and the scripts never disagree about state.

### 8.6 Cost

| Step | Who | Tokens |
|---|---|---|
| Unblock on merge | Tick (script) | 0 |
| Roadmap status | Tick (script) | 0 |
| "Queue low" inbox entry | Tick (script) | 0 |
| Queue adjustment | inside an Architect run that happens anyway | a share of its ~2M; no extra wake |
| Long-queue bootstrap | one Architect run, now | one heavy run, once |

### 8.7 What still needs the owner (only these)

- **Once:** the §3–§4 setup, reading and merging the bootstrap PR, and removing `agents/paused`.
- **Owner-only decisions:** "Fixed" items in CONSTRAINTS, the required-check list (SR3), lead changes (SR12), and `release: owner` tasks. Each appears on the board with `needs/owner`; other work continues.
- **Devices:** any `--confirm-audio` / `--confirm-midi` run and real Pi hardware tests.
- **Renewals:** the Claude token in 2027-11.
- **Optional:** glance at the board; pause with `agents/paused`.

## 9. How to hand this to the Architect

This folder is not on GitHub, so a fresh Architect session can't read it. In a new Claude session on `wirescape-lab`:

1. Attach this file and `Workflow plan change proposal.md`, or paste them.
2. Send:

   > `architect:run` — Review the attached final workflow and plan change proposal. Owner decisions 1–8 are made as stated in §0 (9 skipped). Transcribe into a numbered proposal, role files and TASKS; write the bootstrap PR from §6 (role files, `build: #N` trigger, `agent-build.yml`, `agent-fix.yml`, minimal `agent-tick.yml`) following §5. GitHub setup in §3 is done by the owner; `lab/verdict` is not yet required. Include §8: write the long queue now (every specifiable remaining task, with the §8.1 block, `status/queued` or `status/ready`); Tick releases on `issues: closed` with no model; Tick writes roadmap status into the board and a "Queue low" `needs/architect` issue, and never wakes you for queue work; `agent-architect.yml` wakes only for reviews, `now` rulings and one daily run. Leave `agents/paused` on until I merge.

3. Opus, high effort, one run.

Signed: claude (owner's research session), 2026-11-28
