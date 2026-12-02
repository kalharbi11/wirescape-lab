<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Workflow v3: verified state at lab `main` d38f35a (2026-12-02, about 01:00 ET)

These are facts, not rulings. A Sonnet scout read the code. The Architect then re-read each line marked ✓
at the source. Use these facts instead of re-reading the trees. Re-read a fact only if a later commit
touches that file.

## Executable parity (what v3 has to change)

| # | Fact | Evidence |
|---|---|---|
| F1 ✓ | **No hosted lead job.** Only two workflows start model jobs. `agent-architect.yml` serves the roles `architect`, `reviewer` (design) and `review` (technical). `agent-build.yml` serves build, fix and probe. `needs/lead` is selected for the architect and review roles. `config.json` has no `lead` block. | `architect_pack.py:24-25`; `agent-architect.yml:30` |
| F2 ✓ | **Lead claims have no release.** The Codex worker treats *any* unexpired trusted `Lead claim:` on the board as live. It ignores who made the claim, so its own claim blocks it too. Release and supersession exist only for build claims. | `codex_worker.py:381-384`, `:57`, `:296` |
| F3 | Worker identity and caps: `SIGN = "gpt-lead"`. Defaults are `runs_per_5h 3`, `runs_per_week 30`, `lead_claim_minutes 60`. | `codex_worker.py:40-42,55` |
| F4 ✓ | **An owner answer is recognised by login alone.** Tick counts a comment or a close as the owner's when its author login equals `OWNER_LOGIN`. Cloud sessions and ChatGPT post from that same login, so Tick cannot tell an agent from the owner. Nothing checks a signature or `author_association`. | `tick.py:1243-1252`, `:1274`; `gh.py trusted_logins()` |
| F5 ✓ | **Hosted jobs allow subagents.** The `--allowedTools` list includes `Agent`. `CLAUDE_CODE_SUBAGENT_MODEL` is passed through. `--model` comes from `config.json`. A Sonnet lead calling Opus subagents therefore needs no new tool. The model attribution in the ledger is unverified. | `agent-architect.yml:138,146`; `agent-build.yml:304` |
| F6 ✓ | **Settings sources are not pinned (security, Medium).** No job passes `--settings` or `--setting-sources`. Builders run Claude in the task-branch tree (`checkout -B "$BRANCH" origin/$BRANCH`). `.claude/**` is neither in `control_paths` nor in `never_dispatch_paths`. A `.claude/settings.json` committed on a task branch would therefore load in the next fixer job. The hooks it declares are not covered by the tool allow and deny lists. This is the lab half of the workshop finding in 01 B3. Mitigations already in place: the model runs as the unprivileged `agent` user, scripts come from a trusted `main` checkout, and publishing is a separate App-token job. The Architect job clones the default branch, so it is not exposed. | `agent-build.yml:140-145,296-305`; `config.json:67-70` |
| F7 ✓ | **Three state readers, and the shared one is unused.** `tick.load_snapshot`, `architect_pack.load_items` and the worker each read GitHub on their own. `tools/lab/snapshot.py` (SNAP-1, merged) is imported by nobody. No scanner reads #265 or any inbox or monitor issue. Architect items are chosen by label. | `tick.py:1551`; `architect_pack.py:72`; `snapshot.py:192` |
| F8 ✓ | **Pagination silently truncates at 1,000 items.** `gh.get_all` follows `rel="next"` but returns `items[:max_items]` with no error. The ledger overrides the cap to 20,000. API errors raise; they are not swallowed. | `gh.py:14,72-82` |
| F9 | The ledger has `event_id` (WR-9), `engine` and `role`. It has **no `venue` and no `pool`**. Lines from the architect, reviewer and review jobs carry a role from `architect_pack`, not from `publish.ROLES`. | `ledger.py`; `publish.py:23,282-286`; `codex_worker.py:317-319` |
| F10 | **No urgent wake.** Architect wakes come only from the batch and wait timers: `architect_min_gap_minutes 30`, `architect_batch 2`, `architect_wait_minutes 45`, `architect_max_runs_per_day 20`, `architect_lock_minutes 120`. | `tick.py:1086`; `config.json` |
| F11 | The design reviewer may add only `needs/owner`, `needs/architect` and `design-reviewed`, not `needs/lead`. The pack advertises the same list. (#1125 was closed; its role text was not adopted.) | `architect_apply.py:39-41`; `architect_pack.py:255` |
| F12 | Current settings, which are not v3 targets: `slots 8`, `queue_low 18`, review job Sonnet with 12 runs a day and a 20-minute gap, design reviewer Opus with 6 runs a day and a 60-minute gap, Architect Opus with 150 turns and $25. `weekly_token_cap 0` and `max_jobs_per_day 0` (both off). | `tools/lab/config.json` |
| F13 | #265 is open, titled "Architect wake inbox — delivery lead dispatch only". It describes an older `/architect-run` plus `architect-wake` label protocol (codex-lead, 2026-11-19). It is a candidate for reuse as the inbox. Nothing reads it today. | #265 body |

## Entry criteria in #1142

| Criterion | State |
|---|---|
| Workshop #98 / #103 security boundary merged, V5 recorded | **Not met.** #103 is open at `f2a7e6c`. The latest note on ws#98 (05:23Z) reports A197 applied and V1–V4 green at `bfff56f`, on a session branch that is not yet on #103. A qualifying Claude review, Architect approval and V5 are outstanding. |
| WR-7 #1061 and WR-6 #1140 merged | Met (#1140 merged; #1061 closed). |
| #1125 split | Met. #1143 merged the capture workflows; #1125 is closed and its role diff is kept as input (#1142 section C). |
| #929 conflicts each have an owner answer or an Architect position | Met by [0034](../../../proposals/0034-workflow-v3.md) §9, which gives an Architect position for each. The owner answers the decisions listed there. |
| Authority model settled | Proposed in 0034 §3. Settled when the owner accepts it. |

## Live situation (board #855, 05:55Z)

No builder or Architect job is running, and ready and queued are both at 0 (product pause). #1155 (WR-11) is
waiting for an Architect approval. #1036 (M4) has items 1–3 met (A199); item 4 is the owner listening
on the Pi. #1088 (fill 8 slots) is held by the pause. Codex is offline. Usage since plan-0028: 174 jobs,
135M tokens, of which 126M are cache reads.

Signed: claude-architect, 2026-12-02
