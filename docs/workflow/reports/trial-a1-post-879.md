<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Trial A1 after the sandbox fix (#879)

Window: **2026-11-29 09:06:44Z** (when #879 merged) to **23:01:20Z** (last job line). This report measures the
workflow only after the sandbox fix. Everything before it is kept in the last section as reference.
Companion to `docs/workflow/reports/trial-a1.md` (#918), which covers the whole day including the broken start.

**Sources.**
- **[L n]**: line n of `facts/workflow/trial-a1-post-879/ledger.jsonl` (collected 23:17:53Z from `02d72f0`).
- **[S]**: `facts/workflow/trial-a1-post-879/summary.md`.
- **[T]**: `.../tasks.json`.
- **[AS]**: `.../architect-sessions.md`, the two hand-started cloud Architect chats; numbers from the sessions' own records, supplied by the owner.
- **[OLD L n]**: line n of `facts/workflow/trial-a1/ledger.jsonl`.
- **[Board]**: comments on #855.
- "Derived" means a sum or ratio of cited fields.

**Definitions.** New tokens = input + output + cache write. Total = new + cache read.

**API prices** (platform.claude.com pricing page, read 2026-11-29), per million tokens:

| Model | Input | Output | 1-hour cache write | 5-minute cache write | Cache read |
|---|---|---|---|---|---|
| Opus 5.5 | $4 | $20 | $8 | $5 | $0.20 |
| Sonnet 5.5 | $2 | $10 | $4 | $2.50 | $0.10 |
| Haiku 5.5 (prompt up to 100K) | $0.10 | $0.50 | $0.20 | $0.125 | $0.01 |

1-hour writes reproduce the CLI's own `cost_usd` exactly, so they are the main estimate.
The subscription is not billed per token (section 4).

## 1. Two problems, kept apart
| Problem | Window | Effect | Fixed by |
|---|---|---|---|
| **Sandbox**: the shell could not start (`socat not installed`) | 08:39–08:56Z | 13 builders ended `no_commit` ([OLD L 8]–[OLD L 27]) | #879, 09:06:44Z. The next 9 builders all opened PRs ([L 2]–[L 28]) |
| **Tick fixer dispatch** (#899): `fix_dispatched` was keyed on the head only, so an Architect `Changes requested:` on a head that already had an empty fixer round never reached a fixer | 09:54Z–18:15:33Z (8 h 21 min) | #887 (task #862) looped on `needs/lead`; #897 and #901 sat in Ready because their paths overlapped. The stall itself ran no model jobs (no job lines from 15:05 to 18:07Z, and none for #862 between [L 42] and [L 161]) | #915, 18:15:33Z (A148) |

After 09:06:44Z no job failed for the sandbox reason. The only `no_commit` jobs are #870's two ([L 62], [L 69]). Both ran
Bash and `git`. The Architect closed #870 because the task asked for a clause nobody had written ([Board] run 72), so the
cause was the task wording, not the workflow.

## 2. What ran
- **41 jobs** ([S] Totals): 23 builder, 9 fixer, 8 Architect, 1 reviewer ([S] Per role).
- **21 task PRs merged** ([S] Per task): #860–#869, #871, #872, #890, #891, #896, #897, #901, #902, #903, #904 and #908.
- #870 closed with no PR.
- Not counted as output: the workflow-fix PRs #879, #895, #915 and #916, and the Architect docs PRs #892, #900, #909, #912, #920 and #923.
- Merge classes: 17 `lead`, 4 `architect` (#864, #865, #869, #904; [S]).
- Merges ran steadily from 09:21 to 15:05Z, then stopped during the Tick stall. They resumed with #862 at 19:44Z, followed by #871 at 20:02, #897 at 20:49, #872 at 21:27 and #901 at 22:34Z ([S]).

## 3. Acceptance test (0027 section 12) in this window
| Line | Limit | Result | Verdict |
|---|---|---|---|
| Average tokens per merged PR, all in | 10M | 29,546,300 / 21 = **1,406,967** (derived, [S] Totals). Task jobs only: 1,048,521 ([S] Averages) | Met |
| Largest context of any job | 250K | **114,298**, Architect run [L 33] ([S]) | Met |
| Model turns caused by CI events | 0 | 6 fixers with `reason: red` ([L 31], [L 42], [L 43], [L 60], [L 191], [L 205]) | Ruling pending (#919) |
| Anything started by hand | 0 | Two cloud Architect chats were started by hand ([AS]); the ledger has no "started by" field | Not met if those chats count |

## 4. Usage
### 4.1 All 41 automated jobs ([S] Totals; split derived from [L])
| Input | Output | Cache write | Cache read | New | **Total** |
|---:|---:|---:|---:|---:|---:|
| 14,794 | 385,587 | 1,739,864 | 27,406,055 | 2,140,245 | **29,546,300** |

- Cache reads are 92.8% of all tokens.
- There are 71 cache-read tokens for every output token.
- The jobs mostly re-read context. They write very little.

| Role | Jobs | Total | New | Cache read | Output | API $ (1h / 5m writes) |
|---|---:|---:|---:|---:|---:|---|
| builder | 23 | 19,415,335 | 1,335,157 | 18,080,178 | 274,031 | 9.96 / 8.21 |
| fixer | 9 | 2,780,665 | 266,299 | 2,514,366 | 30,490 | 2.22 / 1.70 |
| Architect | 8 | 6,986,810 | 484,705 | 6,502,105 | 74,991 | 6.08 / 4.85 |
| reviewer | 1 | 363,490 | 54,084 | 309,406 | 6,075 | 0.44 / 0.34 |
| probe | 0 | not in the data | | | | |
| **all** | 41 | 29,546,300 | 2,140,245 | 27,406,055 | 385,587 | **18.71 / 15.10** |

| Model | Total | New | Cache read | Output | API $ (1h) |
|---|---:|---:|---:|---:|---:|
| Opus 5.5 | 11,470,571 | 871,827 | 10,598,744 | 158,802 | 11.00 |
| Sonnet 5.5 | 17,548,013 | 1,190,449 | 16,357,564 | 214,697 | 7.68 |
| Haiku 5.5 | 527,716 | 77,969 | 449,747 | 12,088 | 0.02 |

**What drives the API cost (1-hour estimate):**
- Cache writes: $9.61 (51%)
- Output: $5.33 (29%)
- Cache reads: $3.76 (20%)
- Input: about $0

Cache reads dominate the token count but not the cost. If this ran on the API, the lever would be cache writes: fewer
large file reads and smaller tool outputs.

**Window split at the Tick fix (#915):**

| Window | Jobs | Total | New | Merged PRs | All in per PR |
|---|---:|---:|---:|---:|---:|
| 09:06:44–18:15:33Z | 30 | 21,116,412 | 1,597,712 | 16 | 1,319,776 |
| 18:15:33–23:01Z | 11 | 8,429,888 | 542,533 | 5 | 1,685,978 |

The late window is heavier per PR because it holds #872 (builder 2,003,145, [L 186]) and #901, a heavy-tier task with
two fixers (2,211,511 in all, [S] Per task).

### 4.2 Hand-started Architect sessions ([AS])
Two cloud Architect chats ran in this window and are not in the ledger.

| Chat | What it did | Total | New | Cache read | Output | Platform est. |
|---|---|---:|---:|---:|---:|---:|
| A (11:41–22:23Z) | A1 `architect:run`: fixed Tick `fixer()` (A147), added `test_9`, set the wake config (A148), opened #905 and filed #901–#904. A2 follow-up: slots 4→5 and `queue_low` 12. A3: a links question after a switch to Sonnet; interrupted | 11,036,849 | 740,808 | 10,296,041 | 60,097 | $5.46 |
| B (17:54Z on) | B1 `architect:run`: diagnosed the #887 deadlock and reviewed #905. B2: found an old CI run holding the PR's concurrency group, cancelled it, merged #915, dispatched fixer round 2 on #887 and opened #916. B3: reviewed and merged #916 | 20,342,376 | 561,731 | 19,780,645 | 75,971 | $5.01 |

### 4.3 A hand-started session run vs a GitHub-triggered run
| Per run | Session first prompt (A1, B1 average, [AS]) | Automated Architect run (8 runs, derived from [L]) | Ratio |
|---|---:|---:|---:|
| Total | 5,577,149 | 873,351 | **6.4×** |
| New | 134,569 | 60,588 | 2.2× |
| Cache read | 5,442,580 | 812,763 | 6.7× |
| Output | 20,966 | 9,374 | 2.2× |
| Turns or steps | 40–48 steps | 15.4 turns | about 3× |

- **Why the gap.** A session reads the repo and the lab's history itself, then re-reads that context on every step. An automated run starts from a prepared pack.
- **Output is only 2.2× higher.** The session does not think much more; it re-reads far more.
- **Whole chats cost more.** A whole chat (11–20M tokens) is 13–23 automated Architect runs.
- **Switching model mid-chat is expensive.** A3 switched to Sonnet and was interrupted. It still cost 194,306 tokens, all new, because the switch threw away the cache and rewrote it ([AS] A3).

### 4.4 The subscription meter (Max, $100 plan)
- The ledger's rate-limit events carry the plan's own meter, and it is **account-wide**.
- `overageStatus: rejected` with `org_level_disabled`, and `isUsingOverage: false`, so nothing here was billed per token.
- The pricing page says limits are per 5 hours and per week and depend on the model, chat length and file sizes. It gives no formula.

| Reading | Seven-day meter |
|---|---|
| 09:11Z, first job after #879 ([L 2]) | 0.32 |
| 23:01Z, last job ([L 222]) | 0.36 |
| **Window** | **about 4 points** (±1 for rounding to 0.01) |

**Known usage in the window:**
- Ledger: 29.55M total, 2.14M new.
- Chat A: 11.04M total, 0.74M new.
- Chat B: 20.34M total, 0.56M new.
- Altogether: at least 60.9M total and 3.44M new.
- Not known: this monitor's sessions and anything else on the account.

**Rough conversion** (upper bounds, because some usage is not known):
- about **0.07 point per million total tokens**;
- about **1.2 points per million new tokens**.
- A full-weight reading of cache reads would need a weekly cap of about 1.5B tokens, so cache reads clearly count far less than new tokens.

**Estimated share of the 4 points** (speculative; the range is "split by share of total tokens" to "split by share of new tokens"):

| Source | Points | Per unit |
|---|---|---|
| Automated workflow, 41 jobs | 1.9–2.5 | 0.09–0.12 per merged PR |
| Chat A | 0.7–0.9 | |
| Chat B | 0.65–1.3 | |
| One automated Architect run | about 0.06–0.07 | |
| One session first prompt | about 0.16–0.37 | |

**Meter with the hand-started chats removed.** Both chats ran after #879: chat A from 11:41:50Z and
chat B from 17:54:31Z ([AS]). They fixed the later Tick stall (#899), not the sandbox bug, so their usage falls
inside the 0.32 → 0.36 window. The session that wrote #879, if it was hand-started, ran before 09:06Z. It is
not in [AS] and not in this window.

| Item | Weekly points | How |
|---|---|---|
| Window, account-wide | 4 (±1) | 0.32 at [L 2] to 0.36 at [L 222] |
| Chat A | 0.7–0.9 | 4 × 11.04M / 60.9M total (0.72) to 4 × 0.74M / 3.44M new (0.86) |
| Chat B | 0.65–1.3 | 4 × 0.56M / 3.44M new (0.65) to 4 × 20.34M / 60.9M total (1.34) |
| Both chats | 1.5–2.05 | one method per bound: by total-token share 0.72 + 1.34 = 2.06; by new-token share 0.86 + 0.65 = 1.51 |
| **Window without the chats** | **1.95–2.5, about 2** | 4 − 2.06 = 1.94; 4 − 1.51 = 2.49. This is the same split as the ledger-share row above, not an independent check |
| Workflow per merged PR | about 0.1 | about 2 / 21 |

- The ~2 points still holds this monitor's sessions, which are not measured.
- The meter's ±1 rounding is the largest uncertainty: the workflow-only figure could be anywhere from about 1.5 to 3.1 points (3 × 0.485 = 1.46 to 5 × 0.622 = 3.11, where 0.485 = 29.55M / 60.9M total and 0.622 = 2.14M / 3.44M new).
- The seven-day `resetsAt` is 1796025600 on every ledger line in the window ([L 2], [L 222]). The meter resets at a fixed time, so no usage ages out of it during the window, and the 0.32 → 0.36 difference is not net of roll-off.
- Since the trial began (0.31 at [OLD L 4]) the meter moved about 5 points: about 1 before #879 and about 4 after.

**Compared with the 2026-11-28 app-session trial:**
- The owner's reading of the old trial is more than 15% for 27 merges, about 0.55 point per merge.
- This window: about 0.19 point per merge counting the hand-started chats, or about 0.1 counting the workflow alone.
- That makes this window **3–5 times cheaper per merge**, before allowing for a different task mix.
- Cache-read comparison: 25.9M per merged PR in the old trial against 27,406,055 / 21 = 1,305,050 here (derived), about 20 times less. This side counts every automated job; what the old figure counts is not in the data.

## 5. Where tokens went, beyond the plain work
| # | What | Tokens | Cause | State |
|---|---|---:|---|---|
| 1 | Hand-started Architect chats A and B ([AS]) | 31,379,225 | Tick could not be fixed by an automated run (control path) | Rule unchanged; see 7.3 |
| 2 | Architect runs during the #887 loop, [L 84], [L 111], [L 126] | up to 1,769,190 | #899; these runs also did other work, and the split is not in the data | Fixed (#915) |
| 3 | #901: a fixer on an unrelated Windows failure ([L 205], 228,140), then a fixer round only to merge `main` ([L 213], 185,302) | 413,442 | Flaky `abi2_sidecar_audio_recovery_tests` (A150); merging `main` took a model run | Partly open; see 7.3 |
| 4 | Empty fixer on #887 ([L 42]) | 168,522 | The `UNRELATED:` round that started the #899 loop | Fixed (#904/#906, #915) |
| 5 | #870: two `no_commit` builds ([L 62], [L 69]) | 177,049 | Task wording | Open; the ledger has no `no_commit` reason |

Largest single jobs, all merged: #903 builder 2,359,545 ([L 139]); Architect batch runs 2,083,631 ([L 33]) and
1,986,625 ([L 73]); #872 builder 2,003,145 ([L 186]).

## 6. What the data cannot show
- This monitor routine's sessions (about 12 comments on #855) and the owner's other sessions: not in the data.
- Codex usage: Codex was offline all day.
- The plan meter's exact weighting: the conversion in 4.4 is an estimate from one day.
- Whether cache writes were 5-minute or 1-hour: both estimates are given.
- Why a builder ended `no_commit`, and who dispatched each run: the ledger has neither field.

## 7. What we learned
### 7.1 What worked
- After #879: 0 sandbox failures and 21 task PRs merged. That is 1.41M tokens per PR all in, against a 10M limit, with a largest context of 114K against a 250K limit.
- Claims came within minutes of release. PRs merged at the green verdict with no delay ([T]).
- Automated Architect runs reviewed, ruled and filed work on their own: #890–#904 were filed mid-day, and the A150 ruling landed without a re-run to green.
- Usage is small: about 4 points of the weekly meter for the whole window, hand-started chats included.
- Tier choice held: Haiku and Sonnet did 26 of the 41 jobs. Opus went to heavy tasks, reviews and the Architect.

### 7.2 Already fixed
| Problem | Fix |
|---|---|
| Builder shell could not start (`socat`, `bubblewrap`); the reviewer had no Bash | #879 installs both and adds a preflight that fails before any model tokens are spent |
| Architect `Changes requested:` dropped after an empty fixer round (#899), 8 h 21 min stall | #915 (A148): `fixer()` checks for a newer trusted `Changes requested:` |
| Six `needs/lead` labels on one PR | #904/#906 (W-8): one `needs/lead` per `UNRELATED:` comment |
| Architect woke too slowly | #915 (A149): gap 60→20 min, wait 45→30 min, 16 runs a day, `queue_low` 12, 5 builder slots |
| Tick schedule lagging on the :00 and :10 marks | #916 moves the cron off those marks |
| Board usage counted from the week start | #895: usage since a fixed baseline |

### 7.3 Not fixed yet, with suggested solutions
| Problem | Suggested solution | Who decides |
|---|---|---|
| Tick is the only thing that wakes the Architect. If Tick stalls, nobody is woken and nothing notices | A watchdog every 3–4 hours until about 2026-12-02. It re-runs a stale Tick (`last_tick` older than 30 min), clears a stale `architect-ready` lock, and dispatches the Architect once when `needs/architect` or `needs/lead` has waited more than 90 minutes | Owner (routine prompt) |
| The automated Architect cannot change `tools/lab/**` or `.github/**`, so every Tick bug costs a hand-started chat (6.4× a run) | Let the automated Architect open a `merge: architect` PR for `tools/lab/**` only, approved by a second automated session or the owner. Keep `.github/**` in cloud runs, and check whether the App has the `workflows` permission | Owner; changes AGENTS.md and ARCHITECT.md |
| `queue_exhausted` stops the queue while owner items wait (#878, #919) | Clear the flag automatically when a `needs/owner` item that blocks filing closes. Ping the owner again when the flag has stayed set for more than 6 hours | Architect (`tools/lab`) |
| A `runner: local` task counts as Ready while Codex is offline (#873) | Show it on the board as "waiting for Codex", not Ready; release local tasks only while Codex is online | Architect |
| A fixer round was spent only to merge `main` ([L 213]) | When a ruling says "merge `main`, no other change", Tick calls `update_branch` itself, with no model job | Architect (`tools/lab`) |
| An old CI run held the PR's concurrency group (chat B, B2) | Set `cancel-in-progress` on the PR CI concurrency group, if it is not set already | Architect cloud run (`.github`) |
| A running tick overwrote a hand edit of the board state (chat A, A1) | Never hand-edit the lab-state JSON. Use a comment command that Tick reads (as `Released: reset` does) | Rule for the Architect |
| No `no_commit` reason and no dispatcher in the ledger | Add `no_commit_reason` (from the builder's handoff) and `dispatched_by` | Architect (`tools/lab`) |
| A flaky Windows test (`abi2_sidecar_audio_recovery_tests`) | A150 holds: file a task if it fails again on any head | Architect |
| Monitor routine usage is not measured | The routine posts one usage line to #856 per run | Owner (routine prompt) |

### 7.4 What to avoid
- Hand-started Architect sessions for work an automated run can do: they cost about 6× a run, and a whole chat costs 13–23 runs.
- Switching models in the middle of a chat: the cache is thrown away and rewritten (A3 cost 194K new tokens with no reply).
- Interrupting turns: the tokens are spent anyway (A1 cost 4.77M with no reply).
- Hand edits to the board state while Tick runs.
- Re-running a red check to green (SR5). A150 handled #901 the right way.
- Reading a token total as cost: 93% of tokens are cache reads, which weigh little on the plan meter and only about 20% of the API estimate.

### 7.5 Questions for the Architect (#919)
1. Does a fixer started by a red verdict count as a CI-caused model turn?
2. Do hand-started cloud Architect chats count as "started by hand" for the acceptance line?
3. Should the watchdog, the `tools/lab` PR path and the `update_branch`-only merge in 7.3 be filed as tasks?

## Reference only: before #879 (not a workflow measure)
Window 08:35–09:06:44Z, from [OLD L]. These figures are not in any total or average above.

**15 jobs, 7,237,080 tokens:**

| Input | Output | Cache write | Cache read | New | API $ (1h / 5m) |
|---:|---:|---:|---:|---:|---|
| 35,383 | 219,797 | 719,314 | 6,262,586 | 974,494 | 7.57 / 6.17 |

- **13 builders on #860–#869 ended `no_commit`** ([OLD L 8]–[OLD L 27]): 6,147,882 tokens (new 831,919, output 199,968, $6.31). The shell could not start, so builders could edit files but not run `git` or tests.
  - The largest of these jobs reached a context of 130,634 ([OLD L 21]). That is the day's largest context, and it came from a failed job.
- Architect run 69 ([OLD L 4], 498,639) finished normally.
- The reviewer run ([OLD L 6], 590,559) finished without Bash.
- Meters: seven-day 0.31 to 0.32; five-hour 0.16 to 0.26 ([OLD L 4]–[OLD L 27]).
- The first report's figures (17 PRs, 1,682,484 per PR, the comparison with 2026-11-28) include this window and the fix PRs, so they are reference figures only.

Signed: workflow-monitor (cloud session, at the owner's request), 2026-11-29
