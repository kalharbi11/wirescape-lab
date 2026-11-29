# Claude trial review: problems, limits and token usage

**Trial:** 2026-11-28, 09:43–16:05 ET (6.3 h). Coordinator `claude-lead` (author), board [#803](https://github.com/kalharbi11/wirescape-lab/issues/803).
**Scope:** problems found and token analysis only. No solutions are proposed; that is for the next workflow design (Fable review).
**Structure:**
- Part A: the setup phase and how each setup problem was resolved.
- Part B: the trial after setup was fixed (the analysis that matters).
- Part C: deep dives into the four heaviest sessions.
- Part D: the problem list.

---

## 0. How to read the numbers

- **Units are tokens.** The owner's membership is metered in tokens. The `cost_usd` field in session records is an API list-price equivalent and is not used.
- **Token categories:**
  - **Cache read (CR):** the context re-read on every model call. This is the dominant term.
  - **Cache write (CW):** new context written to the prompt cache, with a 5-minute or 1-hour lifetime.
  - **Output (OUT):** tokens the model writes.
  - **Uncached input:** negligible and not tabulated.
- **Sources:**
  - Session totals come from each session's `usage` record.
  - Part C comes from four Sonnet subagents that read every event of four transcripts (per-call usage, per-turn result events, turn triggers, tool-result sizes).
  - Six Architect wakes have no usage record and are estimated (§B.3).
- **Excluded:** the owner's own `WLAB-Architect` scheduled runs, and the morning planning sessions.
- **Times:** ET.

---

## Part A: Setup phase (09:31–~10:35 ET), acknowledged and resolved

The workflow ran in default permission mode for its first hour. These problems were fixed during that hour and did not recur in the form below.

| # | Setup problem | What happened | How it was resolved | Resolved at |
|---|---|---|---|---|
| S1 | Permission prompts in new chats | Builders 1–3 (UI-1, TR1h, Q2 fact row) asked the owner to approve `add_repo` and `send_message` | Owner approved those prompts; later sessions started with `permission_mode: auto` | ~10:06 ET (W1 builder, the first Auto session) |
| S2 | `send_message` blocked in Auto mode | Standby 1 and the W1 builder couldn't message the coordinator | The owner authorized the tool by name in chat; every builder prompt then carried "The owner authorizes this tool for trial messages: `mcp__claude-code-remote__send_message`" | ~10:33 ET; every builder messaged reliably afterwards |
| S3 | The allow list couldn't be committed by the coordinator | Auto mode's safety check blocked the coordinator's own commit of `.claude/settings.json` | The owner approved it explicitly; merged as lab #806 and test #92 | ~10:18 ET |
| S4 | Fallback capacity unknown | The owner opened four standby chats as a backup in case authorization failed | The fallback was tested (rename, message, reply) and kept in reserve. Authorization worked, so standby chats were **not** needed for permission prompts | ~10:22 ET |
| S5 | Heartbeat interval | A 30-minute heartbeat was rejected (hourly minimum) | Set to hourly, then 2 h once messaging worked | ~10:16 ET |

**Setup-phase token footprint:** small.
- The coordinator's context was ≈133K at 10:00 ET and ≈236K at 11:00 ET, so setup-hour turns were among the cheapest of the day.
- The three builders started before the fix completed their tasks normally; their usage is in Part B.

**One limit outlived the setup fixes; it is listed in Part D as D1.** A session the coordinator created at 12:47 ET was still denied `add_repo` for the *second* repo. The denial was Auto mode's safety check ("Unauthorized Access"), not a prompt. That is the only reason the owner's two-repo chats were used later, for the two promotions (Macro, GUTTR).

---

## Part B: The trial after setup (the main analysis)

### B.1 Totals

| Group | Sessions | Cache read | Cache write | Output | CR share | Avg CR / session | Avg OUT / session |
|---|---|---|---|---|---|---|---|
| Coordinator (Opus 5.5, ended at high effort) | 1 | **196.1M** | 550K | 167.1K | **32.9%** | — | — |
| Opus builders | 5 | 147.3M | 2.04M | 343.1K | 24.7% | **29.5M** | 68.6K |
| Sonnet builders | 16 | 147.0M | 2.81M | 346.1K | 24.7% | **9.2M** | 21.6K |
| Sonnet high-effort, two-repo (promotions in standby chats) | 2 | 89.4M | 1.34M | 131.2K | 15.0% | **44.7M** | 65.6K |
| Architect wakes (1 measured plus 6 estimated) | 7 | ~15.2M | ~0.62M | ~62.8K | 2.6% | ~2.2M | ~9K |
| Fallback test pings | 2 | 0.3M | 58K | 1.2K | <0.1% | — | — |
| **Total** | 33 | **≈ 595M** | **≈ 7.4M** | **≈ 1.05M** | 100% | — | — |

- **Cache reads are 98.6% of all tokens processed** (≈ 604M in total).
- **Output:** 21 lab task PRs and 2 wirescape-test PRs merged.
  - Per merged PR, all-in: **≈ 25.9M CR and ≈ 46K output**.
  - Per merged PR, builders only: ≈ 16.7M CR.
- **Ratios:**
  - Opus builder vs Sonnet builder: **3.2×** the CR and 3.2× the output.
  - Two-repo, high-effort standby vs Sonnet builder: **4.9×** the CR.

### B.2 Per builder session (measured)

Sorted by cache read. Times are ET.

| Session (task, PR) | Model | CR | CW | OUT | Final ctx | Lifetime | Result |
|---|---|---|---|---|---|---|---|
| b11b PROMO Macro #832 *(standby chat)* | Sonnet-high | **47.8M** | 1,027K | 80.6K | 412K | 13:17–14:41 | merged |
| b21 Q2-e #848 | Opus | **43.7M** | 245K | 69.9K | 302K | 15:06–16:03 | merged |
| b19 GUTTR #846 *(standby chat)* | Sonnet-high | **41.6M** | 317K | 50.6K | 346K | 14:43–15:55 | merged |
| b9 Groove fold #823 | Opus | **41.4M** | 994K | 74.0K | 322K | 12:23–13:11 | merged |
| b13 Q2-c #829 | Sonnet | 23.9M | 629K | 45.2K | 229K | 13:03–13:42 | merged |
| b10 MM3b #824 | Opus | 21.2M | 228K | 64.9K | 285K | 12:26–13:10 | merged |
| b4 PRES #812 | Opus | 21.1M | 241K | 73.0K | 298K | 10:37–11:45 | merged |
| b7 Q2-b #820 | Sonnet | 20.9M | 354K | 43.8K | 248K | 11:46–12:23 | merged |
| b2 TR1h #807 | Opus | 19.9M | 329K | 61.3K | 259K | 09:43–10:39 | merged |
| b1 UI-1 #808 | Sonnet | 18.6M | 216K | 29.8K | 229K | 09:43–11:27 | merged (1 correction) |
| b6 MM2 #815 | Sonnet | 11.2M | 140K | 35.9K | 198K | 11:28–12:13 | merged (1 correction) |
| b3′ W1 test#88 + test#90 | Sonnet | 10.7M | 206K | 27.2K | 194K | 10:06–12:46 | merged ×2 |
| b15 OB-h2 #837 | Sonnet | 10.0M | 321K | 22.1K | 221K | 13:42–15:39 | merged |
| b12 #771 part 1 #828 | Sonnet | 9.6M | 155K | 23.7K | 212K | 12:57–13:22 | merged |
| b5 TR3 #814 | Sonnet | 8.5M | 135K | 29.7K | 193K | 11:13–11:46 | merged |
| b3 Q2 fact row #805 | Sonnet | 7.2M | 123K | 17.9K | 179K | 09:43–10:06 | merged |
| b18 X3 #839 | Sonnet | 5.9M | 85K | 10.6K | 142K | 14:38–14:56 | merged (1 correction) |
| b16 DR-art #836 | Sonnet | 5.8M | 93K | 13.8K | 151K | 13:43–14:03 | merged |
| b17 TR3b #838 | Sonnet | 4.3M | 82K | 12.6K | 139K | 14:03–14:37 | merged |
| b8 MM3a #822 | Sonnet | 4.1M | 88K | 14.7K | 145K | 12:13–12:26 | merged |
| b14 MM2-u #835 | Sonnet | 3.8M | 76K | 10.4K | 133K | 13:22–13:43 | merged |
| b20 Q2-s #847 | Sonnet | 2.2M | 69K | 6.2K | 127K | 14:56–15:39 | merged |
| b11 PROMO Macro *(blocked on `add_repo`, see D1)* | Sonnet | 0.6M | 39K | 2.5K | 96K | 12:46–13:17 | abandoned |

### B.3 Architect wakes

| Wake | Purpose | Final ctx | CR | CW | OUT | Basis |
|---|---|---|---|---|---|---|
| 1 | TR1h #807 | 79.7K | 1.85M | 72K | ~1K | measured from events (17 calls) |
| 2 | PRES #812 + TR3 #814, filed 4 tasks | 176.0K | ~2.55M | ~95K | ~10K | est. from owner screenshot |
| 3 | Q2 observation, rulings, MM2 I7 | 133.6K | ~1.93M | ~85K | ~9K | est. |
| 4 | MM3b #824 (`now`) + Groove fold #823 | 145.4K | ~2.10M | ~90K | ~10K | est. |
| 5 | PROMO path gap #832 (`now`, plus a follow-up) | 149.7K | ~2.17M | ~95K | ~11K | est. |
| 6 | PROMO review + Q2 decision, filed 5 tasks | 171.3K | ~2.48M | ~95K | ~12K | est. |
| 7 (final, run 65) | GUTTR #846 | 145.8K | 2.11M | 89K | 9.7K | measured |

**How the estimates were made:** CR is about 14.5× final context (wake 7's measured ratio).

**Tool schemas loaded per session differ:** 86 MCP tools (54.6K) vs 137 (75.6K) per the screenshots.

---

## Part C: Deep dives, where the above-average tokens went

Four sessions, about **328M of the 595M cache reads (55%)**.

### C.1 Q2-e #848 (builder21, Opus): 43.7M CR, 2nd-highest builder

**Shape of the session:**
- 40 turns and 172 visible model calls.
- 37 turns were started by PR activity or notifications, 3 by messages.
- No subagents were used, although the prompt asked for them.

**Where the CR went:**

| Phase | CR | Share |
|---|---|---|
| Scouting, reading (first 29 calls) | 3.59M | 8.2% |
| Reproduction test, fix, CTest, PR (calls 30–55) | 4.49M | 10.3% |
| **CI waiting and event handling (turns 2–35, 20:18–20:56 UTC)** | **29.17M** | **66.8%** |
| Result and messaging | 6.40M | 14.7% |

**Why it was high:**
- **The real work was one turn (8.1M).** It brought the context from 80K to about 190K.
- **38 wake turns followed, each re-reading 190–300K (≈ 0.75M per wake).**
  - **19 of them ended with no repo action** (read notifications and reply): **12.15M, 27.8% of the session**.
  - One no-tool turn read 0.57M to write 8 tokens.
- **Hidden calls:** **6.9M (15.8%) of CR sits in calls with no visible assistant event.** That's roughly one extra full-context read per turn.
- **Large file reads stayed in context:**
  - a 27K-character `cat` of the OSC Out host source, re-read by 163 later calls;
  - the trial doc (13K), re-read by 171;
  - `soak.py` (10K), re-read by 165.
- **Caching worked as intended:** every write was the 1-hour tier, the longest idle gap was 220 s, and there was no re-caching. The cost is re-reading, not cache misses.

### C.2 Groove fold #823 (builder9, Opus): 41.4M CR, 994K CW (highest builder write)

**Shape of the session:**
- 32 turns and 191 model calls: 155 Opus, plus 36 calls from 5 Sonnet subagents.
- Opus: 38.07M CR. Sonnet subagents: 3.66M CR.

**Where the Opus CR went:**

| Phase | CR | Share |
|---|---|---|
| Scouting | 2.48M | 6.5% |
| Implementation, red test, fix, PR | 3.44M | 9.0% |
| **CI waiting and event handling (turns 1–29)** | **27.64M** | **72.6%** |
| Result and merge notice | 4.04M | 10.6% |

**Why it was high:**
- **The wake-ups were mostly advisory failures.** Of 29 notification reads:
  - 27 were `check_run.completed` with `failure`, mostly the advisory OB-g7 soak jobs, which fail on `main` too;
  - 5 were comment edits.
- **21 of 32 turns did no repo work: 17.2M (45% of Opus CR).** The 19 pure acknowledgement turns were 13.8M.
- **A 48.3K-character `actions_list` (CI job list) was pulled into the main thread** and re-read by **90 later calls** (about 12K tokens each time).
- **Where the 994K cache writes came from:**
  - **73% (729.5K) are the 5 Sonnet subagents.** Each started from an empty cache (≈ 65K written up front, 5-minute tier), then loaded 38–53K-character CI job lists and logs.
  - The main thread wrote only 265K, incrementally, all 1-hour tier.
  - No cache misses. A 799 s gap wrote only 635 tokens.
- **Hidden calls:** about 6.24M of CR, one extra full-context read per turn.
- **Stayed alive after its Result:** it waited 13 minutes for the merge webhook (one more turn, 1.28M).

### C.3 PROMO Macro #832 (standby chat sonnet-builder1, Sonnet high effort, two repos): 47.8M CR, highest builder

**Shape of the session:**
- Promotion period: 35 turns, 205 calls (186 visible and 18 hidden).
- Triggers, with CR in parentheses:
  - 18 `check_run.completed` (26.3M);
  - 5 coordinator messages (9.1M);
  - 9 comment created or edited (8.0M);
  - 3 other.

**Where the CR went:**

| Bucket | CR | Share |
|---|---|---|
| Earlier messaging test | 0.74M | 1.5% |
| **Base promotion work** (clone, `promote.py`, PR, subscribe) | **2.39M** | **5.0%** |
| Path gap 1 (A135: `module_sets.json`, `test_ui_catalogue.py`) | 4.75M | 9.9% |
| Path gap 2 (A136: stock-cards compare) | 3.20M | 6.7% |
| Self-found S0 fixture change | 4.05M | 8.5% |
| Path gap 3 (three bench tests) | 6.07M | 12.7% |
| **CI wait and triage on the final head** (18 turns) | **22.57M** | **47.2%** |
| Result after the nudge, merge notice | 4.03M | 8.4% |

**Why it was high:**
- **Base work was 5%.** The four stop-ruling-push cycles were **38% (18.1M)**, and waiting on the final head's CI was 47%.
- **21 of 35 turns did no repo work: 16.86M (36%).** Six near-identical 2-call `check_run` wakes ran within **36 seconds** and cost **5.29M**.
- **The context grew from 89K to 412K.** Mean main-call context was 251K, and 56 calls ran above 300K (19.9M).
- **Fixed prefix of 56.8K tokens** (two repos' instructions plus a large tool list) is re-read on every call: **≈ 11.7M, 24% of all CR**.
- **Large results kept in context:**
  - `issue_read` of #832's comments (29K characters), re-read by 117 calls;
  - `actions_list` (22K), re-read by 153;
  - the trial doc (14K), re-read by 156;
  - CI log tails (17–30K).
- **Where the 1.03M cache writes came from:**
  - 62% (641K, 5-minute tier) is 5 subagents' cold starts plus CI-log loads.
  - One re-cache after a 2.9 h idle gap, past the 1-hour lifetime: 32K.
  - Everything else is incremental.
- **Hidden calls:** 18, totalling 4.8M of CR.

### C.4 Coordinator (claude-lead, Opus): 196M CR (172.7M within the trial window), 33% of everything

**Shape of the session:**
- 110 turns and 461 model calls.
- **Mean CR per call: 375K.** Median 3 calls per turn, maximum 15.

**Turns by trigger:**

| Trigger | Turns | Calls | CR | No-action turns |
|---|---|---|---|---|
| Builder or Architect `send_message` | 89 | 335 | **138.1M** | 38 |
| Heartbeat (scheduled) | 13 | 74 | 26.1M | 2 |
| Owner | 7 | 37 | 7.0M | 0 |
| Start-up | 1 | 15 | 1.5M | 0 |

- **40 turns did nothing outward (33.6M, 19.5%).** 38 were 2-call "opened PR / done / signing off" acknowledgements, 31.8M in total.

**Context growth:** never compacted, about **+85K per hour**, rising steadily all day:

| ET | Context |
|---|---|
| 10:00 | 133K |
| 11:00 | 236K |
| 12:00 | 316K |
| 13:00 | 399K |
| 14:00 | 509K |
| 15:00 | 599K |
| 16:03 | 647K |

**CR by activity:**

| Activity | CR | Share |
|---|---|---|
| **Session management** (create, archive, message, title, list, schedule, writing builder prompts) | **64.8M** | **37.5%** |
| Verification of builder claims (PR, CI, diff reads) | 38.9M | 22.5% |
| Acknowledgement-only turns | 33.6M | 19.5% |
| Merges, comments, board and ledger | 28.4M | 16.4% |
| Owner conversation | 7.0M | 4.0% |

- **Session management is 12% of calls but 37.5% of CR**, because it happened late, in large-context turns.

**Tool-result sizes:**
- Session-tool results totalled 224K characters: `archive_session` ≈ 3K per call ×28, `list_sessions` 39K, `list_events` 35K, `create_session` 22K.
- `ReadNotifications` results total **349K characters** over 102 reads, mostly the same boilerplate repeated.
- All tool results together (790K characters, ≈ 0.2M tokens) explain only part of the 514K context growth. The rest is the coordinator's own reasoning and replies, notification wrappers and system reminders.

**Caching:** all 1-hour tier, no re-caching. 26 turns began after a gap of more than 5 minutes, all within the 1-hour lifetime.

---

## Part D: Problems after setup (the list for the workflow redesign)

### D-Platform

| # | Problem | Evidence | Token / time effect |
|---|---|---|---|
| D1 | **`add_repo` is denied for coordinator-created Auto sessions** (safety check, "Unauthorized Access"), even with the allow list | PROMO Macro builder blocked 12:47–13:17; it correctly refused to treat a coordinator message as owner authorization | 0.6M wasted; every cross-repo task needed an owner-opened two-repo chat (C.3: 56.8K prefix, high effort, 4.9× tokens) |
| D2 | **Builders don't wake when CI finishes** (no "all checks done" event) | Idle with every check green: W1 67 min, PROMO 41 min, OB-h2 37 min, Q2-e at wind-down | Slot time lost; the coordinator nudged by hand |
| D3 | **Every individual PR event wakes the builder** (`check_run.completed`, comment edits, `subscription.created`) | Q2-e 37 of 40 turns; Groove fold 29 notification reads, 27 of them failure check runs; PROMO 18 check-run wakes | See D-Token T1 |
| D4 | Artifact downloads blocked in the sandbox | Builders and the coordinator couldn't download artifacts | X3 misreported "unmeasured"; review screenshots impossible before DR-art; builders can't open artifacts to verify them |
| D5 | GitHub tool connection dropped repeatedly | Many `ToolSearch` reloads | Small overhead |
| D6 | Missing usage records | Architect wakes 1–6 have no `usage`, even after unarchiving | ≈ 2.6% of CR only estimated |
| D7 | **Hidden per-turn model calls** | Q2-e 6.9M (15.8%), Groove fold 6.24M, PROMO 4.8M (18 calls) of CR in calls with no visible assistant event, about one full-context read per turn | ≈ 10–16% of CR in wake-heavy sessions can't be attributed |
| D8 | Hourly minimum on scheduled tasks | A 30-minute heartbeat was rejected | Slower stall detection |

### D-Builder behaviour

| # | Problem | Evidence | Effect |
|---|---|---|---|
| D9 | Reporting before every check finished | MM2 reported "all green" with Lab CI still running | Coordinator verification turns (C.4: 22.5% of its CR) |
| D10 | Inaccurate Result claims | "S0 unchanged" (it changed by +2,175 B); two commit-ID typos; X3 "unmeasured"; a wrong slot label | Same as D9 |
| D11 | PR left as a draft at "ready" | X3 #839 | Merge blocked; one more CI cycle |
| D12 | A defect passed tests and lead review | MM2 #815 broke I7; found by the MM3b builder | One extra task (MM2-u) |
| D13 | Review evidence missing | UI-1, TR3, MM2 and MM3b merged before DR-art; no screenshots added later | Owner review incomplete for 4 PRs |
| D14 | **Subagent use is inconsistent** | Q2-e used none despite the instruction; Groove fold and PROMO each used 5 | With none, large reads land in the expensive main context; each subagent cold-starts with ≈ 65K of writes and then loads 38–53K-character logs (73% and 62% of those sessions' CW) |
| D15 | **Large raw reads kept in the main context** | Groove fold 48K-character CI job list (re-read ×90); PROMO comments 29K (×117) and `actions_list` 22K (×153); Q2-e 27K source `cat` (×163) | Re-read on every later call (see T3) |
| D16 | Sessions stay subscribed until the merge event | Groove fold stayed 13 min after its Result; merge-notice turns 1.0–1.3M each | Extra wakes after the work was done |
| D17 | Messages sent after a session was archived | About 10 "done / safe to archive" messages after the coordinator had already archived | Coordinator acknowledgement turns |

### D-Contracts, checks and gates

| # | Problem | Evidence | Effect |
|---|---|---|---|
| D18 | **Allowed paths didn't anticipate first-of-kind work** | 10 stops (UI-1 workflow, Q2-b matrix, PROMO ×5, GUTTR ×2, DR-art timing) | Each stop → ruling → push → CI. PROMO's 4 cycles = **38% of its tokens (18.1M)** vs 5% for base work |
| D19 | Provisional lead rulings on test assertions and paths | 5 lead rulings, confirmed by the Architect afterwards (A137, A140) | Governance risk |
| D20 | **Advisory jobs failing on every PR** | The OB-g7 soak is red on `main` and on almost every PR (6–8 jobs); its failure lines were often unread | Each failure is a webhook that wakes a full-context builder turn (D3, T1); noise for reviewers |
| D21 | Flaky required checks | Stock-cards `osc.in` noise (blocked #828 twice; forced an early wake); arm64 HTTPError (#837) | Extra CI cycles and wakes |
| D22 | The soak stops on the first fault | Q2 needed 5 sequential PRs to reach an answer | Long chain (it did end in a real fix) |
| D23 | `/dev-run` runs the default-branch tool | DR-art could prove its acceptance only after merge | Acceptance timing |

### D-Coordination

| # | Problem | Evidence | Effect |
|---|---|---|---|
| D24 | One Architect wake per 60 min | PRES waited 30 min for review | Review latency |
| D25 | Seven Architect wakes, briefed by the coordinator | 2 blocker wakes, plus one follow-up to a finished wake | ≈ 15M CR for the wakes, plus briefing turns |
| D26 | **Two Architects ran at once** | The owner's `WLAB-Architect` reviewed #847, ruled A139 and merged during the trial; the coordinator couldn't see that session | Risk of duplicate reviews; one wake cancelled, another started anyway |
| D27 | Stale reminder | The original 13:48 wake reminder fired after that wake had already run early | One turn |
| D28 | **Slots held during CI waits** | 20–40-minute CI cycles; 3 working slots; cap of 5 sessions | Slots occupied by sessions waking repeatedly on events (see T1) |
| D29 | Docs-PR overhead | About 15 docs-only PRs (inbox rows, CURRENT, allow list, Architect TASKS PRs) | Merge noise |
| D30 | Model and effort didn't match the plan | Standby chats at the owner's settings (Sonnet high); coordinator at high, not medium | Higher tokens per call |
| D31 | Uneven lead review depth | 13 `lead` merges on spot checks; D12 got through | Quality risk |
| D32 | Task table and issue labels lag the live state | Missing labels (#740); TASKS out of date | Coordinator re-reads to confirm gates |

### D-Token: what drives token use

| # | Finding | Numbers |
|---|---|---|
| T1 | **Event-driven wakes dominate builder usage.** Each PR or check event starts a turn that re-reads the full context, usually to do nothing | CI-wait phase share: Q2-e **66.8%**, Groove fold **72.6%**, PROMO **47%**. No-action turns: Q2-e 12.15M (27.8%), Groove fold 17.2M (45%), PROMO 16.86M (36%). Burst: 6 wakes in 36 s = 5.29M |
| T2 | **The coordinator spends a fifth of its tokens acknowledging messages** | 40 of 110 turns had no outward action (33.6M, 19.5%); 89 of 110 turns were triggered by builder or Architect messages (138M) |
| T3 | **Re-reading, not cache misses, is the cost.** The 1-hour cache held in every session; the only re-cache was after a 2.9 h idle gap (32K) | 98.6% of tokens are cache reads |
| T4 | **No context compaction anywhere** | Coordinator +85K per hour to 660K (mean 375K per call); builders end at 300–412K, so each late wake re-reads 0.5–0.8M |
| T5 | **Fixed per-session prefix** | 56.8K (two repos plus 137 tools) ≈ 24% of PROMO's CR; single-repo sessions 54.6K vs 75.6K depending on tools loaded |
| T6 | **Large single tool results** re-read by every later call (D15) | One 48K-character result × 90 calls ≈ 1.1M tokens in one session |
| T7 | **Session-management responses are large and frequent** | 224K characters of session JSON in the coordinator; `archive_session` ≈ 3K each ×28; session management is 37.5% of coordinator CR |
| T8 | **Hidden per-turn calls** (D7) | 4.8–6.9M per wake-heavy session |
| T9 | **Opus on long-lived, event-driven sessions** multiplies T1–T4 | Opus builders 29.5M CR vs Sonnet 9.2M; the costliest Opus tasks were mostly CI-wait (C.1, C.2) |
| T10 | **Subagent cold starts** | ≈ 65K cache write per subagent (5-minute tier); 5 subagents = 73% of the Groove fold's CW |
| T11 | **Real work is a small fraction** | Implementation and real work: Q2-e ≈ 18.5%, Groove fold ≈ 15.5%, PROMO base ≈ 5% of CR |

---

## Appendix: outcome, for context

**Merged in the lab (21):**

| Area | PRs |
|---|---|
| Q2 OSC reliability | #805, #820, #829, #847, #848 |
| Transport | #807, #814 |
| Studio | #808, #815, #822, #824, #835, #837 |
| Promotions | #812 (PRES), #832 (Macro), #846 (GUTTR) |
| Groove (T2) | #823, #828, #838 |
| Tooling and facts | #836 (DR-art), #839 (X3) |

**Merged in wirescape-test (2):** #90 (tools fix), #88 (pin bump).

**Rulings:** Architect A125–A140, plus 5 provisional lead rulings, later confirmed.

**Open at the end:**
- #796;
- #843 and #844;
- `--e5-merged` for the `config-edits-apply` rows (A139);
- the bench tests should read `module_sets.json`;
- the `CODEX_RUNBOOK.md` Pi benchmark path;
- LR-7 stereo evidence;
- W1 P;
- the owner-review list (9 PRs).

Signed: claude-lead, 2026-11-28

---

## Part E (speculative): would running every agent inside one coordinator chat have been better?

This part is speculation, labelled as such. It combines this trial's measured numbers (Parts B–C, plus the coordinator's own post-trial usage) with the Claude Code documentation as read on 2026-11-28:
- [sub-agents](https://code.claude.com/docs/en/sub-agents.md)
- [prompt-caching](https://code.claude.com/docs/en/prompt-caching.md)
- [context-window](https://code.claude.com/docs/en/context-window.md)
- [agent-teams](https://code.claude.com/docs/en/agent-teams.md)
- [worktrees](https://code.claude.com/docs/en/worktrees.md)
- [tools-reference](https://code.claude.com/docs/en/tools-reference.md)
- [claude-code-on-the-web](https://code.claude.com/docs/en/claude-code-on-the-web.md)
- [costs](https://code.claude.com/docs/en/costs.md)

The estimates are order-of-magnitude, not measurements.

### E.1 Documented facts that matter

| Topic | What the documentation says (or doesn't) |
|---|---|
| Re-reading | Every request re-sends the full context; the cached prefix is *read from cache* (cheaper), and only the new exchange is processed. A "noted" reply in a 700K chat still reads 700K |
| Cache lifetime (TTL) | **Main chat on a subscription: 1 hour. Subagents, teammates, forks and compaction: 5 minutes by default, even on a subscription** (configurable: `subagentPromptCacheTtl` / `CLAUDE_CODE_SUBAGENT_PROMPT_CACHE_TTL`). After the TTL, the next request recomputes and rewrites the whole prefix |
| Subagent context | **Fresh and isolated**: the subagent sees only its prompt, not the parent conversation (forks are the exception). Its first request doesn't read the parent's cache (matches the measured ≈ 65K cold write per subagent). Only its summary returns to the parent; the transcript stays outside |
| Subagent concurrency | Background subagents are the default; **up to 20 concurrent**; results arrive "as a completion notification in a later turn". Nesting is allowed up to 3 levels. Model per subagent: sonnet / opus / haiku / fable / inherit |
| Worktree isolation | `isolation: worktree` gives each subagent its own git worktree. Note: a subagent in a default-location worktree **doesn't load the root CLAUDE.md or `.claude/rules` from the worktree branch** |
| Agent teams | **Experimental, off by default, needs an interactive session** (not `-p` / SDK). Each teammate has its own context and messages others by name; documented as higher token cost than subagents. Availability inside a cloud session is not confirmed |
| Auto-compaction | 1M-context models compact at about **967K** by default (configurable). The coordinator peaked at 777K, so **it never compacted**; compaction played no part in this trial |
| Waiting on long work | **Background Bash** (`run_in_background`) runs detached; per this harness's tool description it **wakes the session once when the command exits** (up to 2 h); the fetched docs pages don't state the wake-up either way. The **Monitor** tool streams each output line back, with a 30-minute deadline at most; whether each line costs a turn is not documented |
| PR activity | Cloud sessions "receive GitHub events for the PR … For each event, Claude investigates". Batching and filtering are **not documented**. The trial measured one turn per event, including bursts (6 wakes in 36 s) |
| Plan usage | Subagent requests count toward plan usage like any other. How cache read vs write vs output are weighted against plan limits is not documented |

### E.2 Measured behaviour of this coordinator chat

| | Trial window | Post-trial (reporting only) | Total |
|---|---|---|---|
| Cache read | 172.7M | ≈ 67.5M | 240.2M |
| Cache write | 0.55M | **≈ 1.28M** | 1.83M |
| Output | 166K | ≈ 169K | 335K |
| Context | 133K → 660K | 660K → 777K | — |

- **During the trial, no gap exceeded 21 minutes,** so the 1-hour cache never expired and cache writes stayed low.
- **After the trial, the owner's messages came more than an hour apart,** so the cache expired, and each return rewrote the full 660–777K context. That's why post-trial cache writes are 2.3× the whole trial day's.
- **Each subagent hand-back cost two turns** (the hand-back message, then a separate completion notification), each re-reading about 770K. Four forensics subagents meant 8 coordinator turns, ≈ 6M cache read.
- **Delegation worked as intended for raw data.** About 0.6M tokens of raw transcript went to the four subagents; only 60–70-line summaries entered the coordinator's context.

### E.3 Three architectures compared (speculative)

**Architectures:**
- **A, as run:** separate cloud builder sessions, coordinated by messages, woken by PR webhooks.
- **B, in-chat:** builders as background subagents of the coordinator, each in its own worktree, with CI waits as background Bash commands that end when the checks finish.
- **C, agent teams:** teammates that message each other directly.

| Factor | A (as run) | B (in-chat subagents) | C (agent teams) |
|---|---|---|---|
| Builder starting context | 57–89K fixed prefix (system, CLAUDE.md, ~137 tools, trial doc) | Only the brief the coordinator writes, plus tools; smaller | Loads CLAUDE.md, MCP and skills plus the spawn prompt; similar to A |
| **CI-wait wakes** (47–73% of heavy builders' cache reads) | One turn per webhook, each re-reading 200–400K | **One wake when the background command exits** (if used); but the 5-minute subagent cache lifetime means a 20–40-minute wait ends in a **full rewrite** of the subagent's context (≈ 0.15–0.3M write, not reads) | Same webhook or wait problem as A or B, depending on how waiting is done |
| Coordinator wakes | 89 message turns + 13 heartbeats | About 2 per hand-back (message + completion notice) × about 2 hand-backs per task (result, then after CI or correction) ≈ **90 turns**, **not fewer** than A | Teammates can message each other without the lead; the lead's wakes depend on design |
| Coordinator per-turn size | Grows with session-JSON (224K characters) and acknowledgements | No session-management JSON (37.5% of trial cache reads in A); hand-back summaries still accumulate (≈ 2–5K × ~90) | Lead context similar to A minus the session tools |
| Cross-repo access (D1) | Blocked for created sessions; needed owner chats (4.9× tokens) | **Inherited** from the coordinator chat (both repos already attached) | Teammates load the session's sources; untested here |
| Independence (builder vs lead vs Architect) | Separate sessions | Same session, permissions and framing; weaker separation | Separate contexts, same session |
| Compute | One machine per builder | **One container** for all builds and tests (3 parallel C++ builds, Playwright, soak runs) | One container |
| Failure blast radius | One builder | **Every task** stalls if the coordinator chat stalls, hits a limit or compacts | Whole team; no resumption of in-process teammates |
| Worktree caveat | — | Subagents in worktrees don't load the branch's root CLAUDE.md; rules must come through the brief | — |

### E.4 Rough token estimate for B against the measured A

These are assumptions, not measurements.

- **Builders (A measured ≈ 384M cache read).**
  - Removing CI-wait and acknowledgement wakes removes ≈ 50–70% in heavy sessions and less in light ones. The real work and path-gap cycles remain.
  - B estimate: **≈ 150–230M**.
  - The 5-minute subagent cache adds some rewrites: ≈ 23 tasks × 1–2 resumes × 0.15–0.3M ≈ **+3–14M of writes**.
- **Coordinator (A measured 172.7M in the window).**
  - Session-management JSON and cross-session acknowledgements go away.
  - Hand-back and completion-notice turns replace them in about equal number.
  - Hand-back summaries grow the context at a similar rate.
  - B estimate: **≈ 110–150M**, i.e. a 15–35% saving, not the 57% the categories suggest, because the turn count stays about the same.
  - It would cross 967K and compact within one long day. Compaction is itself a 5-minute-tier operation, and it drops detail from the coordinator.
- **Promotions:** no owner two-repo chats needed. Promotion sessions shrink to normal builder size: ≈ 89M → ≈ 20–30M.
- **Net speculative total:** **≈ 300–420M cache read, versus ≈ 595M measured (−30% to −50%).**
  - Most of the saving comes from **not waking a large context on every CI event**.
  - Less comes from in-chat versus separate sessions as such.
  - The largest remaining cost driver in B would be the coordinator's own context size times its turn count.

### E.5 What B would not fix, and what it adds

**Unchanged:**
- path-gap stops (D18);
- flaky and advisory checks (D20, D21);
- inaccurate Results (D9, D10);
- the single-context growth pattern (T4).

**New:**
- one container's CPU and disk for every build;
- one point of failure;
- 5-minute subagent cache expiry on long waits;
- weaker reviewer independence;
- a coordinator that reaches compaction within a day;
- the worktree CLAUDE.md caveat.

**Unknown until tested:**
- whether agent teams run in cloud sessions;
- whether Monitor lines cost a turn each;
- how plan quota weights cache reads against writes and output.

Signed: claude-lead, 2026-11-28
