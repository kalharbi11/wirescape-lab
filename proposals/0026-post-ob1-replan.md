<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0026 — Lab plan after OB1: fewer dependencies, track bundles

**Planner run 3 (owner request, 2026-11-28).** Scope: `wirescape-lab` only. The owner asked for a review
of everything left beyond OB1: what to revise, merge or cut, with fewer dependencies and less redundancy,
organised as bundles for three or four builders at a time. This note changes order, grouping and a few
dependencies. It changes no design in 0023–0025 except where a row below says so.

Sources: `ROADMAP.md`, `TASKS.md`, `CURRENT.md` (run 61), the contracts MM, SC, M3, M4, M7 and OB, the
parked contracts M5–M12, and the 19 open issues at `8e18968`. Three Sonnet scouts collected the
inventory. A separate Architect-role session then reviewed the draft against the code; its three High
and five Medium findings are applied below (§12 lists them).

## 0. Summary
1. **Nothing waits for the owner's tests.** OB1's owner items, the Pi rows and the listening list move
   to one owner list (§2). No bundle below depends on them.
2. **The remaining lab work is five independent tracks** (§3). Each track owns its paths, so three or
   four builders can work at once with no cross-track merge order. Order exists only inside a track.
3. **Seven dependencies are cut or shortened** (§4). The main ones: MM4 folds into MM3; SC6 no longer
   waits for the tool host; MM acceptance no longer waits for Pi numbers; the first module-intake task
   needs no owner dispatch; promotions stop sharing a hand-edited file.
4. **Redundant rows and trackers are merged or closed** (§5): one name per task, four tracker issues
   become one, three stale issues close, and the lane table is retired.
5. **Parked milestones are re-sorted** (§6): M6 is retired, M8 becomes need-driven, two M11 rows move
   to where they can run today, and four facts rows are released as fillers. M5, M9, M10's build rows
   and the rest of M11 stay parked.
6. **The Claude trial workflow (#781) is approved with eight changes** that cut usage (§11).
7. **More work goes through `wirescape-test`** (§13): GUTTR arrives by promotion, module-folder work
   starts there by rule, and a promotion no longer waits for an owner-requested T2 run. Six upgrades are
   proposed for that repo, the first being an automatic pin bump.
8. **Experiments run in `wirescape-test`** (§14): the proven panel-layout overlay is promoted now (UI-1);
   UI flexibility, a Daisy build and a patch-compiler prototype run there as bounded experiments that
   feed the parked milestones with evidence.

## 1. What is left (verified state, `8e18968`)
| Area | Left | Not left (merged; docs still say otherwise) |
|---|---|---|
| Macros and mapping (MM) | MM2, MM3, MM4, MM-f numbers, acceptance | MM1 |
| Transport (M3 rows) | TR1h #740, TR3 #741, RL "Reload engine" | TR2 (`modules/clock/dsp.h:8`), M3 accepted |
| Scripts (SC) | SC3, SC5 (design first), SC6, SC7 | SC1, SC2, SC4 |
| Player gates in the lab | P1-h OSC-worker half (unfiled) | P0a, P0b, RS, P1-e, e2, f, g, P1-h audio half |
| Modules | PROMO-n (Macro first), PROMO GUTTR #772 (§13.1), Groove stop #771 | MB1–MB3, SDK-1, CAT-1 |
| Tests and facts | X2 #760, X3 #776, #775 Windows cadence, OB-g7 L0 `config-edits` OSC drops (the A67 class; #494 and #497 history) | X1 |
| Betas | the Codex Windows telemetry defect from beta_02 (no PR yet), then the next beta pin | beta_02 pinned `157e017` |
| Cross-repo | `wirescape-test` `LAB_PIN` bump to `027db95` (gates the Macro T2 run) | — |
| Setup | T-SHARED #767 (Pi, then Windows), #734 VS18 and libremidi | — |
| Studio leftovers | OB-h2 Studio Host field (unfiled), the `session.cpp:1281` Groove fold (M4 follow-up) | OB-h1–h6 |
| Owner-only | OB-d listening, OB-a2 folder check, Pi 6a/6b, H-f1–f3, MM-f Pi rows, Pi bridge (#369, A31) | — |
| No row anywhere | Macro UI, "Lock structure" toggle, Player preview (ROADMAP "Studio bridge"; owner wants line 140–142) | — |

## 2. Owner items never gate (ruling R1)
The owner is still testing Windows, the Pi and soaks. So:
- **R1.1** OB1 acceptance stands as written (items 3 and 4 recorded, never waived) and gates nothing, as
  0023 already ruled. The Architect tags `owner-build-1` when the owner reports; no bundle waits.
- **R1.2** A defect the owner finds becomes an issue in the track that owns the path (§3). It enters
  that track's queue at the front if it is a crash, a stuck note, an audible defect or data loss, and at
  the back otherwise. It does not stop other tracks.
- **R1.3** Any contract row that needs owner hardware numbers is accepted with hosted numbers and an
  explicit "unmeasured (owner)" row. This applies now to **MM-f** (MM acceptance no longer waits for the
  Pi zip) and to H-f1–f3. The unmeasured rows stay listed in the facts index until measured.
- **R1.4** One page lists everything that waits for the owner: `OWNER_LOCAL_TESTS.md` gains an "Open
  owner items" table (OB-d, OB-a2, Pi 6a/6b, #578, MM-f Pi rows, H-f1–f3, the OB-h overnight run, PI-1
  token). Trackers and contracts link to it instead of repeating it.

## 3. Five tracks (ruling R2)
A track is a path owner with a short queue of bundles. A bundle is one session, at most three tasks, one
open PR at a time (TASKS rules 1–6 stand). Tracks never wait on each other except where §3.6 names it.

### 3.1 Track S — Studio mapping (`apps/studio/src/**` mapping, learn and OSC editors)
| Bundle | Tasks | Notes |
|---|---|---|
| **S0** | **UI-1:** promote the workshop panel overlay (LR-1; §14.2) | One task, first in the track. The patch exists (`wirescape-test` `tools/studio/lab.patch`, 610 lines). GUTTR's `panel.json` needs it |
| **S1** | MM2 Mappings panel → **MM3a** controller-stream client (no UI; lead) → **MM3b** map mode (Claude contract review). MM3 absorbs MM4 (§4 D1) | MM2 merges on the `FakeEngine` path; the `RealEngine` check is a short follow-up after the Macro promotion. MM3a may start as a draft beside MM2 |
| **S2** | OB-h2 Studio Host field → Macro UI (names, pages) if 0024 §3 leaves anything after MM2 → RL "Reload engine" | small; any order after S1's first merge. RL also writes `apps/desktop/` |
| **S3** | "Lock structure" toggle → Player preview | **design row first** (one page from the Architect; neither has a spec). Filed only after that |

### 3.2 Track T — transport and Groove (`host/sidecar/session.cpp`, `protocol.*`, `engine/control/app_engine.*`, spec and schema, Groove, Studio status bar)
| Bundle | Tasks | Notes |
|---|---|---|
| **T1** | TR1h #740 → TR3 #741 | as filed; TR3's TR2 dependency is met |
| **T2** | #771 part 1 (stop lag, Studio only; may start beside T1) → the `session.cpp` Groove fold (after TR1h) → #771 parts 2–3 (soft and hard stop, mappable stop) | The fold removes a module ID from core (`session.cpp:1281`; `:1278` has the same for `osc.out`). It also writes `host/document/groove_data_migration.h` and `runtime_module_config.h`. Its invariant: instance-keep decisions are unchanged, proven by the E3b tests (edits never restart the patch). Parts 2–3 need a short design note: what "end of run" means, and whether the stop is a parameter. A new Groove parameter changes the S0 catalogue, so that PR takes Track M's intake slot |

### 3.3 Track M — module intake (`modules/**`, catalogue files)
| Bundle | Tasks | Notes |
|---|---|---|
| **M1** | **PRES** per-module `presentation.json` and `panel.json`, with `tools/promote.py` (below) → **PROMO Macro** (MOD-5) → **PROMO GUTTR** (#772, re-scoped: §13.1) | Macro is the promotion every other repo waits for (MM2 `RealEngine`, MM-f, #711 H-14). GUTTR is built, merged (`3cc1b4b`) and owner-played in `wirescape-test`, so #772 is a promotion, not a second port; it is the module half of M11 C1 only. **Its `panel.json` uses overlay keys (`cells`, `rows`, `grow`, `band`, `slider`), so it follows UI-1.** All need the `wirescape-test` pin at or after `027db95` (test bundle K, #78) and the promotion gate of §13.2 |
| **M2** | New modules: Random → Clock Div/Mult → Rhythm Lanes | their private `beat_clock.h` copies are dropped at the pin bump (SDK-1 merged) |
| **M3** | Behaviour overrides: Function Envelope, ADSR → LFO | `wstest identical` at defaults is the evidence |
| **M4** | Flag-only override batches A and B (§13.2 R8): one PR per batch | 13 modules in two PRs |
`wirescape-test` holds **21 modules at T1** (its `modules/README.md`), none promoted. Track M is therefore
the longest queue in the plan, and PRES is what keeps it cheap.

**PRES (new task; needs an Architect ruling because it touches A122's overlay proof).** Today a promotion
rewrites five committed files. One is hand-edited: `apps/studio/public/catalogue-presentation.json`, an
unsorted array appended at the tail, so two open promotion PRs always conflict. PRES is one `tools/` PR that
makes the generator read `modules/<name>/presentation.json`, which `wirescape-test` modules already carry
(M3 r2.2), and the optional `modules/<name>/panel.json` beside it (today the lab keeps panels in
`apps/studio/public/panels/<id>.json`). Stock panels must stay pixel-identical (M12 Z4). This is the
useful core of M12 P1, done as tooling. A promotion then is a pure byte copy and the r2.2 exception goes. The other four files
(`wirescape_modules.json`, `known_module_ids.txt`, `descriptor_inventory.json`, `s0_catalogue.ndjson`) are
deterministic generator output.
**Intake rule after PRES:** promotion PRs may be open in parallel; merges are serial; the later one rebases
and reruns the generator. Until PRES merges, one intake PR is open at a time.

### 3.4 Track Q — robustness and facts (`host/net/**`, `engine/control/osc_host.*`, `bench/io/`, `facts/`, test harnesses)
| Bundle | Tasks | Notes |
|---|---|---|
| **Q1** | X3 #776 (ASan wake-only overruns) → #775 (Windows cadence 53 vs 56) → one shared conclusion | both are timing assertions on a loaded runner. Facts first; a harness change needs a ruling, and never a wider tolerance |
| **Q2** | OB-g7 L0 `config-edits` OSC `dropped` rises: fact row → fix or spec line → P1-h-osc (OSC-worker allocation and lock coverage) | **Highest Q priority:** "zero OSC drops" is a Player gate (PG10). Reuses #494 and the kept #497 branch. See the note below |
| **Q3** | X2 #760 probe notes mode → MM-f numbers with the real Macro (after PROMO Macro; new `facts/` files only) → fillers from §6 (M12 P0, M10 S1/S5/S6) | fillers only when Q1 and Q2 are done or waiting |

**Q2 note (Architect review).** The likely cause is a real loss, not a counter artefact. Route `dropped`
rises only from the 64-message poll budget (`host/net/osc_service.cpp:233-243`) or an enqueue refusal
(`:273-279`). `engine/control/osc_host.cpp:12-14` enqueues with the current engine generation, so a message
for an instance being replaced during a config edit is refused. Counters are never reset. This is the A67
class, and the reason OB holds `config-edits` at L0.
**The first fact row measures,** per route: budget drops against enqueue drops; sent against received; each
drop's time relative to `applyGraph` commit windows; and whether the dropped node's instance was replaced
or kept. The attribution stays as a permanent `bench/io` report column, so `config-edits` can climb the
ladder on evidence. The fact row runs in wave 1. A fix that touches the engine queue or `session.cpp`
waits for TR1h.

### 3.5 Track I — setup (`tools/pi/`, `tools/windows/`, dependency pins)
| Bundle | Tasks | Notes |
|---|---|---|
| **I1** | T-SHARED #767 Pi PR → Windows PR → #734 VS18 and libremidi pin | #734 needs the Architect's pin scope before it is claimed; it is last so the scope can be written meanwhile |

### 3.6 Later: Track C — scripts (opens when headless H-10 has merged)
| Bundle | Tasks | Notes |
|---|---|---|
| **C1** | SC3 runner vendored in desktop → SC6 auto-sync (link and "Sync now") → SC7 script controls | SC6 no longer waits for SC5 (§4 D2). SC3 writes `apps/desktop/` |
| **C2** | SC5: design note, then build | waits for M12 P0 facts and the panel sandbox decision (§6) |

### 3.7 First wave and the only cross-track rules
**Wave 1:** S0 then S1, T1, M1, Q2. With three slots, start S0, T1 and the Q2 fact row; M1 takes the
first free slot once PRES is ruled. **Wave 2:** S2, T2, M2, Q1 or I1. **Then:** S3, C1, Q3, later M bundles.

Cross-track rules, complete list:
1. **Shared Studio files.** `apps/studio/src/app/App.ts`, the engine client files (`EngineClient.ts`,
   `RealEngine.ts`, `FakeEngine.ts`), `apps/studio/tests/mock-bridge/bridge.ts` and `apps/desktop/main.ts`
   are written by S (MM3a, RL), T (TR1h's hello and status mock, TR3) and C (SC3, SC6). Each PR adds its
   own small hunk; the second to merge rebases (SR21). Feature code lives in the track's own files.
2. The `session.cpp` Groove fold (T2) and any Q2 fix in the engine queue or `session.cpp` start after
   TR1h merges. Until then T owns `host/sidecar/session.cpp` and `engine/control/app_engine.*`; Q owns
   `host/net/**` and `engine/control/osc_host.*`.
3. PROMO Macro (M1) releases the `RealEngine` follow-up in S1 and MM-f's real rows. Nothing else in S
   waits for it.
4. Track C waits for headless H-10. SC4's `python -m player check` stays a pinned-headless test.
5. A PR that changes a module's parameters or the S0 catalogue (for example #771 parts 2–3) takes
   Track M's intake slot for its merge.

## 4. Dependencies cut or shortened (ruling R3)
| # | Was | Now | Why it is safe |
|---|---|---|---|
| **D1** | MM3 builds OSC learn on a hidden Monitor; MM4 later moves it to the controller stream (after P1-e) | **MM4 folds into MM3.** Map mode's CC and OSC learn use the controller stream from the start. No hidden-Monitor learn path is written | P1-e and P1-e2 merged (#702, #708) before MM3 started, and the desktop engine ships with Studio and advertises the capability unconditionally. The stop-gap would be written and deleted. Conditions in §4.1 |
| **D2** | SC6 after SC3 **and SC5**; SC7 after SC6 | SC6 after SC3 only | Link and "Sync now" need only the runner's `--print-config` and `ui.scriptLinks` (0025 §4.3, §4.4). The third trigger, "on each script save in the editor", moves to SC5's row as one test. This reorders the owner's phase list in 0025 §4.5 (runner → editor → auto-sync): owner acknowledgement asked in §8 |
| **D3** | MM acceptance needs MM-f with Pi rows | Hosted rows plus "unmeasured (owner)" | R1.3; the cap stays 64 either way |
| **D4** | MM2 listed behind the held B1 lane queue; no bundle | Released now as S1 | The lane hold predates the bundle pool; MM1 has merged |
| **D5** | Each PROMO waits for an owner-requested T2 run. No T2 has ever been run | **The promotion PR is the full-suite run** (§13.2): T1 green at the named commit, the lab's CI on the promotion PR, and the demo sweep run on that PR | T2's largest part (every lab CTest on three platforms with the module registered) is exactly what the promotion PR's Lab CI runs again. Nothing is loosened: the same tests gate the same merge, once instead of twice |
| **D6** | TR1h listed behind bundle M, Gate P0, TR1e, SC2; TR3 behind SC1, SC2, TR2 | All met; the gate text is deleted | merged: `027db95`, `869e088`, `044490c`, `23f3fe2` |
| **D7** | M11 K1 (Logic, Math) waits for M8 H4a | K1 is built in `wirescape-test` on today's SDK | K1 is pure signal modules. **Only K1:** `ws2_host` has no output service (`sdk/include/wirescape/module2.h:64-67`), and today's I/O modules are wired by module ID in core (`engine/control/midi_host.cpp:32`, `osc_host.cpp:142`, `osc_out_host.cpp:56`). Building K5 MIDI Out now would add a fourth such file |
| **D8** | Each promotion hand-edits the shared presentation file | PRES (§3.3) | the file already exists per module in `wirescape-test` |

### 4.1 D1 conditions (from the Architect review)
- **Studio has no controller-stream client yet.** `FakeEngine.ts:99` advertises only `osc.out` and
  `applyGraph`; `RealEngine.ts:417-425` parses no such capability and `:451` handles only `status`,
  `telemetry` and `devices` pushes. So MM3 includes the client plumbing: `EngineClient.ts`, `RealEngine.ts`,
  a `FakeEngine` simulation, and the mock bridge capability and push. That is task **MM3a** (no UI, lead
  merge). **MM3b** is map mode itself, under the Claude contract review.
- **No fallback.** Without the capability (the web build), OSC learn is disabled with a reason.
- **CC learn stays on `midiLearn`** (0024 §3.7; it has the 30 s timeout and `midi-learn.spec.ts`). Only
  OSC learn moves to the stream. The contract-review diff to CC Learn stays the I6 range default.
- **Tests from 0025 §3.1:** re-subscribe after every `hello`; `oscUnmatched: true` only while armed;
  `kinds: []` on Esc.
- **OSC learn needs a bound OSC In on the port:** unmatched messages are reported only on a patch route.
  Map mode says so when there is none.

## 5. Redundancy removed (ruling R4)
1. **One name per task.** TR1h is `TR1h` (not also "P1-i", "R2.3 (i)", "bundle T task 1"). The P1-h
   remainder is `P1-h-osc`. The contracts keep their history; `TASKS.md` uses one id.
2. **"Studio bridge" row deleted from the roadmap.** Its parts are MM2, MM3, SC4 (merged) and the three
   S2/S3 rows.
3. **Trackers.** #198, #200, #201 and #202 overlap each other and `OB_PLAN.md`. Keep #198 as the single
   OB1 owner tracker, pointing at the R1.4 table; close #200, #201 and #202 with a link to it.
4. **Stale issues.** #451 (S7.6 evidence tooling; M7 batches merged) and #223 (six OB-c oracles) are
   closed or re-scoped by the Architect: #223's Groove start/stop case moves to #771; any other
   surviving case becomes one Q task. #265 stays (it is a wake inbox, not work).
5. **Stale rows.** `ROADMAP.md` rows for Gate P0, RS, MB, OB-h, CI speed and M3 acceptance are done and
   move to "Done". `BUILDERS.md` lanes B1–B5 are history: the page keeps its header and points at
   `TASKS.md`. `PATHS.md` (pre-S6 `native/` paths) gets a "historical" banner; current paths are in the
   task issues. The A105 exception is marked retired (#677 merged).
6. **One flake task, not two.** #775 and #776 share Q1 and one conclusion (§3.4).
7. **Pi items under one heading.** PI-1 #369, A31, OB-g4, acceptance item 7, Pi soaks and H-f3 are one
   row, "Pi bridge and soaks (owner)", in the R1.4 table.

## 6. Parked milestones, re-sorted (ruling R5)
| Milestone | Ruling | Reason |
|---|---|---|
| **M5** protocol v1 (PV2a–PV5) | Stays parked. PV2a is recorded as done (`facts/code/protocol_dispositions.md`) | v0 grows by capability (0023 R2.1); TR1h and P1-e did what PV3 was wanted for |
| **M6** module tools MT2–MT5 | **Retired in the lab.** Inbox A3 closes | `tools/module/` has `check.py`; its `matrix.py` and `render.py` are stubs (A124), and PRES builds the one sweep the lab needs; `wirescape-test` owns the harness. MT5's stock sweep becomes one optional facts filler |
| **M8** module format and SDK | Parked, but **need-driven**: H5 is done by MB2 and MB3; H4a's clock is SDK-1. H1 (header rename) and H2 are not started without a limitation issue that needs them. The reopen trigger (three promotions) stands | a rename with no consumer is churn; promotions will name the real gaps |
| **M9** rebuild without restart | Stays parked | `wirescape-test` gives the fast loop |
| **M10** portability | Build rows stay parked. **Facts S1, S5 and S6 are released as fillers** (no dependency) | the portability goal needs the numbers before any design is trusted |
| **M11** module classes | **Mostly parked; two rows move.** The module half of C1 (GUTTR) is #772; C1's host voice owner stays parked under M8 H3c. **K1** (Logic, Math) goes to the `wirescape-test` pool. Every other K row (K2–K9) and C2/C3 stay parked: each needs a host service or a panel row that does not exist. **File now, as limitation issues:** K5's missing output service, and the Groove and `osc.out` branches in `session.cpp`. They are the concrete M8 H2/H3a inputs | D7 |
| **M12** module panels | **P0 facts released as a filler.** P1 is unblocked by MB2 but is not needed for promotions (PRES does that job more cheaply). P3 (sandbox) is SC5's real prerequisite | SC5 is the only active row with a hidden large dependency; measuring first keeps it honest |
| **M3 V1** | Stays parked until the owner decides (CONSTRAINTS "Fixed") | — |

## 7. Order and priority
`PRIORITY.md` r5 replaces the lane tiers with:
1. **Always first:** a crash, stuck note, audible defect or data loss from owner testing (R1.2), in its
   track.
2. **Wave order** of §3.7 inside each track.
3. **Fillers** (§6) only for a session whose track is empty or waiting.
4. **Parked:** §6. Do not file.

What stands between now and a stable Player on the lab side: Q2 (OSC drops, P1-h-osc), the Macro
promotion (M1), TR1h (T1), and the owner's H-f numbers. Everything else is Studio authoring comfort.

## 8. Owner decisions: settled (owner, 2026-11-28)
The owner answered all of them with one rule: **the Planner and the Architect decide technical questions;
the owner decides or reviews anything a user sees, hears or does** (§15). So:
1. **D2** (auto-sync before the editor): technical order. Proceed.
2. **Promotion gate** (§13.2): technical. Proceed. A full T2 run stays available to the owner.
3. **Lock toggle and Player preview** (S3): user-facing. The Architect writes a one-page design row; the
   **owner decides** before any build.
4. **`BUILDERS.md`** is history. Done.
5. **Ledger rows** LR-2, LR-3, LR-4 and LR-6 are filed in the lab as `limitation found` issues (filing is
   not building). LR-3 presets and LR-4 accent colour are user-facing: their experiment XU1 ends in an
   owner review.
6. **Experiment order:** XU1 (UI flexibility), XD1 (Daisy build), XP1 (patch compiler), then XC1.

## 9. What would overturn this
- **D1:** a shipped configuration where Studio talks to an engine without the controller-stream
  capability. Then MM3 needs the fallback after all.
- **D2:** an auto-sync rule that turns out to need a tool-host grant. Then SC6 returns behind SC5's design.
- **Five tracks:** two tracks colliding on the same files more than once per wave. Merge them into one.
- **M11 dissolved:** a K module that cannot be written on today's SDK without host changes. It returns to
  the parked list with its limitation issue.
- **Q2 first:** the fact row shows drops only for replaced instances inside a commit window, and none
  for kept instances. Then Q2 becomes a spec line and a test, and Q1 goes first.
- **PRES:** the Architect finds that a per-module presentation file breaks A122's overlay proof. Then
  promotions stay serial with one open PR.

## 10. Edits for the Architect
1. Transcribe D1 and §4.1 into `MM.md` (MM3a, MM3b; MM4 removed; acceptance text) and D2, D3 into
   `SC.md` and `MM.md`. Rule on PRES against A122, then amend M3 r2.2.
2. File issues: MM2, MM3a, MM3b, OB-h2 Studio Host field, RL, PRES, PROMO Macro, the Q2 fact row,
   P1-h-osc, and the three limitation issues of §6 (M11 row). Each issue body is self-contained: paths,
   acceptance, the contract lines it needs, review type and model (§11).
3. Write the two short design rows: #771 parts 2–3 and S3 (lock toggle, Player preview).
4. Write the #734 pin scope. Decide #223 and #451 (§5.4). Close #200–#202 and inbox A3.
5. Add the R1.4 table to `OWNER_LOCAL_TESTS.md`.
6. This run updates `ROADMAP.md`, `PRIORITY.md`, `TASKS.md` and the `BUILDERS.md` header.

## 11. The Claude trial workflow (#781): approved with changes
`docs/workflow/CLAUDE_TRIAL.md` (PR #781) is sound: a board issue instead of docs PRs for live state,
builders that end their turn while CI runs, rotation at task boundaries, and a coordinator that cannot
plan or loosen. It fits §3: "paths overlap no live bundle" becomes **one live bundle per track**.

Usage is spent mainly in three places: Opus sessions replaying a long context on every wake; fresh
sessions re-reading the process docs; and Architect runs. The changes below aim at those. Items 1–5 are
tunables or wording, which the coordinator may change itself; they are also recorded in `TASKS.md`.

| # | Change | Why |
|---|---|---|
| 1 | **Model per task, set in `TASKS.md`.** Opus for tasks under contract review and for engine, sidecar or protocol code (MM3b, TR1h, PRES, a Q2 fix). Sonnet for facts rows, test-only tasks, setup scripts, byte-copy promotions and small Studio tasks. One correction round that fails on Sonnet moves the task to Opus | most of the remaining tasks are not design work |
| 2 | **Self-contained issues.** A builder reads `AGENTS.md` rules, the builder part of the trial file and its issue. It does not read TASKS, BUILDERS, CURRENT or the contract; the issue quotes the lines it needs (§10.2) | each fresh session otherwise spends its first turns on process docs |
| 3 | **Wake on fewer events.** A builder acts only on: exact-head checks finished, a review or correction comment, a coordinator message. It ends the turn at once on anything else. The coordinator checks only the slot an event names; the full board check runs on the heartbeat only | every wake replays the whole context |
| 4 | **Heartbeat 120 min,** and only a stall check (session status, no PR or CI reading unless a session failed) | it exists for limit recovery, not for supervision |
| 5 | **Architect wakes: batch wait 45 min, at most one per 60 min** unless a row is `now`. A no-work wake (nothing released) happens once; after that the coordinator ends the trial and tells the owner | the Architect run is the most expensive session type |
| 6 | **Architect quick run reads less.** In the trial it reads the board, the pinned PRs and the inbox Open rows. It skips the B1–B5 queue refresh of the run protocol (the board replaces it) and writes one short CURRENT entry | the protocol's lane refresh has no lanes to refresh |
| 7 | **Lead tasks merge by auto-merge at release** (already an owner rule). The coordinator reads the Result and the path list, not the diff | diff reading belongs to review tasks |
| 8 | **The trial records its own cost.** The final ledger comment gives, per merged PR: sessions used, rotations, correction rounds, Architect wakes, model. The owner adds the `/usage` reading at start and end | this is the number the trial exists to find |

**Start of the trial (three slots):** S0 (UI-1 #784), T1 (TR1h #740) and the Q2 fact row (#787). The next free slots take W1 (the `wirescape-test` pin, which gates every promotion) and M1 (PRES #786). The first free slot takes
the Q2 fact row. These three share no product file in their first tasks.
**Unchanged and kept:** test first; exact-head evidence; contract reviews by a separate session; never
loosen to pass; devices off; builders never merge.
**What would overturn the approval:** more than two rotations per merged PR on average, or Architect
wakes costing more than the builders. Then drop to two slots and move review tasks to one daily
Architect run.

## 12. Architect review applied (2026-11-28)
| Finding | Applied in |
|---|---|
| H1 K5 MIDI Out is not a drop-in; only K1 moves | §4 D7, §6 |
| H2 Studio has no controller-stream client; D1 conditions | §4.1, MM3a/MM3b in §3.1 |
| H3 wave-1 file collisions (`bridge.ts`, engine client files, OSC worker paths) | §3.2, §3.4, §3.7 |
| M1 sync-on-save moves to SC5 | §4 D2, §8 |
| M2 M12 P1 does not fix serial promotions; PRES does | §3.3, §6 |
| M3, M4 Groove parameter and fold scope | §3.2, §3.7 rule 5 |
| M5 Q2 likely cause and first fact row | §3.4 |
| L1–L4 missed items | §1, §3.1, §3.4, §3.6 |

## 13. `wirescape-test`: more work through it, and proposed upgrades (owner, 2026-11-28)
The owner reports that the test repo is quick and works well, that GUTTR was built and played there
today, and that no T2 run has happened yet. This run has no write access to `wirescape-test`, so §13.1 and
§13.2 are lab rulings and §13.3 is a list for a `wirescape-test` task bundle.

### 13.1 What moves (ruling R6)
**Rule: work that fits inside one `modules/<name>/` folder starts in `wirescape-test`.** That covers new
modules, new parameters and behaviour changes to existing lab modules (as overrides, with `wstest
identical` at defaults). The lab touches a module folder only by promotion. Two exceptions go straight to
the lab: a fix of about 20 lines or fewer that comes with its failing test, and anything that also needs
engine, host, SDK or Studio code (that part is a `limitation found` issue, as today).

| Task | Was | Now |
|---|---|---|
| **GUTTR #772** | build in-tree from `docs/context/future_modules/guttur/package/` | **PROMO GUTTR** from `wirescape-test` `3cc1b4b` or later. The promotion checks the module ID is `guttr` (owner ruling) and adds the Pi `guttur_benchmark` row as "unmeasured (owner)". After the merge, the package copy under `docs/context/` is deleted: one source |
| **Groove #771 parts 2–3** (soft and hard stop, mappable stop) | lab Groove bundle | a Groove **override** in `wirescape-test`, if the design note finds the stop fits in the module folder. Part 1 (Studio click lag) and the `session.cpp` fold stay in the lab |
| **M11 K1** Logic and Math | parked under M8 | `wirescape-test` pool (§4 D7) |
| **Owner-found module defects** (sound, CPU, parameter range) | lab issue in a lane | `wirescape-test` override with a demo that shows the defect, then promotion |
| **MOD-6 to MOD-9** (rhythm, LFO, batches) | `wirescape-test` | unchanged |

Not moved: X2 (the CPU probe is a lab tool that the test repo consumes), Studio, host and engine work.

### 13.2 The promotion gate (ruling R7; amends 0024 §2.7 and M3 r2.2)
T2 has four parts: (a) the full lab build and every lab CTest on three platforms with the module
registered; (b) every demo at three rates and five block sizes, finite, bounded and reproducible;
(c) callgrind counts, advisory; (d) the Cortex-M7 probe, advisory. Part (a) is the expensive one, and
the lab's CI runs it again on the promotion PR.

**A promotion now needs:**
1. T0 and T1 green at the named `wirescape-test` commit (already required to merge there);
2. the lab promotion PR's exact-head CI green (this is part (a), run once);
3. the demo sweep (b), run on the promotion PR with the lab's module tools (`tools/module/matrix.py`,
   built in PRES; A124, M3 r2.4). The sweep runs on linux-x64; arm64 and Windows sweep rows are
   "unmeasured" unless a T2 run exists;
4. the instruction gate within 1 % on existing rows, and goldens unchanged except new cases (unchanged).
(c) and (d) stay advisory and are recorded when a T2 run exists. A full T2 run is still welcome
evidence and the owner can ask for one at any time; it is no longer a precondition.
**If a promotion PR fails a lab test that T0 and T1 passed,** the fix goes to `wirescape-test` first and
the failing check is added to T1 (0024 §2.9, unchanged).
**Review:** one Architect review may cover all promotions of one bundle (up to three), each at its own
pinned head.
**R8 Flag-only batches.** An override whose only change is modulatable flags (0024 §4.6, MOD-7 and MOD-9)
is promoted with the rest of its batch in **one PR per batch** (A: eight modules; B: five). The evidence is
`wstest identical` per module and the S0 byte change listed per module. This amends M3's "one module per
PR" for these two batches only. A behaviour change or a new module stays one PR each.

### 13.3 Proposed `wirescape-test` upgrades (one bundle there; not rulings)
| # | Upgrade | Why |
|---|---|---|
| U1 | **Automatic pin bump.** A scheduled workflow (daily) compares `LAB_PIN` with lab `main` for changes under `modules/`, `sdk/`, `engine/`, `tools/module/` and the catalogue generators. On a change it runs T0 and T1 for every module at the new commit and, when green, lands the bump. When red it opens one issue with the failing module. (A PR opened by the default workflow token does not start PR workflows, so the bump workflow calls the tier workflows directly.) | CURRENT has carried "a test pin bump is due" in three runs. The pin is `74f4a3a`, behind MB2 (`027db95`); test bundle K (#78) is that bump and gates every promotion. A bump that changes an overlay base file still stops and names the file (`BASE.json`), as today |
| U2 | **Drop the pre-MB2 registration path** from `wstest build` (the three inserted lines and `module.json`) once the pin is at or after `027db95` | half the harness's registration code is for a lab that no longer exists |
| U3 | **Automatic demo sweep on `main`** for each changed module (T2 part (b) only), with the result in the module index | makes §13.2 item 3 a link instead of a run, and keeps the owner's "T2 never runs on its own" true for the expensive part |
| U4 | **`modules/README.md` gains a "promotable at" column** (the named commit and pin with T1 and the sweep green) | the lab coordinator reads one file to know what is promotable; today every row says only `T1` |
| U5 | **Send the open ledger rows to the lab once** (LR-2, LR-3, LR-4, LR-6), with the owner's standing yes | `LAB_REQUESTS.md` files nothing unless the owner asks. These rows are the real inputs for M8 and M12 (§14.4) |
| U6 | **An override freshness check:** T0 fails an override whose lab base folder changed at the current pin, with the diff | 0024 §2.7 item 3 is a manual step today |

A lab-side helper completes this: **`tools/promote.py --module <name> --commit <sha>`** (part of PRES) copies
the folder, runs the generator and writes the PR body with the file hashes. A small CI check on promotion
PRs verifies that the folder's bytes equal the named commit. A promotion then is a mechanical task for
a Sonnet session.

## 14. Experiments in `wirescape-test` (owner, 2026-11-28)
The owner asked to use `wirescape-test` for work that is too experimental for the lab: module
development, UI experiments and more UI flexibility, compiling and Daisy. Checked at `wirescape-test`
`dd605cc`: it already has three prototype loops (offline render, the real app, UI only with the fake
engine) and a **workshop Studio overlay** (`tools/studio/`) that adds panel layout features on top of the
pinned lab without touching it.

### 14.1 The rule (ruling R9)
**An experiment answers a question; it does not ship.** It runs in `wirescape-test`, under that repo's
loose rules, against the pinned lab. It reaches the lab only as (a) a module promotion, (b) one lab task
that carries its patch, or (c) a findings note that a lab design row cites. Four guards keep the long
goals safe:
1. **One module source.** An experiment compiles `modules/<name>/` unmodified. A change it needs in a
   module, the SDK or the engine is a `LAB_REQUESTS.md` row, never a private fork.
2. **No design authority.** 0013 (portability) and 0015 (panels) stay the designs. An experiment may
   show that a design is wrong; the Architect then changes the design.
3. **Never in the module tiers.** Experiments have their own path-filtered check and never gate T0 or T1.
4. **Kept rules:** devices off, no hardware flashing by agents or CI, third-party code pinned by commit and
   SHA-256 with a licence entry, renderer isolation never weakened.
Each experiment is one bundle of at most three tasks and ends with a short `FINDINGS.md`: what worked,
numbers, and the lab rows it needs. The owner then says continue, promote or stop.

### 14.2 UI flexibility: promote what is proven, experiment on the rest
| Item | Where | State and next step |
|---|---|---|
| **UI-1** panel layout: `cells`, `rows`, `grow`, `tone: "band"`, the `slider` widget, extra rail parameters (LR-1) | lab, track S, bundle S0 | **Proven in the workshop; promote now.** All additions are optional, so stock panels stay pixel-identical (the test for the PR). GUTTR's panel needs it |
| **UI-2** per-module accent colour (LR-4) and module-shipped presets (LR-3) | `wirescape-test` overlay, then one lab task each | experiment bundle XU1. Presets need a short design row first: where they live in the module folder and how Studio lists them |
| **UI-3** a panel gallery: `wstest ui --all` shows every module's card, light and dark, at the Pi screen size, and `shot --all` writes one contact sheet | `wirescape-test` tools | bundle O task. Makes every later panel experiment a one-look review |
| **UI-4** live readouts from a module (LR-2) | needs an engine telemetry path (M8 H3b) | **not an overlay experiment.** Stays a lab design question; the Monitor module is the workaround |
| **Custom HTML panels and the sandbox** (M12 P3) | lab only | stays in the lab: it is a security boundary (CONSTRAINTS, Fixed) |
**Overlay upkeep (proposal U7):** split `tools/studio/` into one folder and one patch per feature, each
with its own `BASE.json`, so features are promoted one at a time and a pin bump breaks only the feature
whose base file changed.

### 14.3 Compiling and Daisy: three experiments that need no lab change
The lab parks M10's build rows behind M8. As experiments they can start now, because they only read the
pinned module sources and SDK.
| Bundle | Tasks | Answers | Lab rows it feeds |
|---|---|---|---|
| **XD1** Daisy, build only (after the test pin is past MB2) | (1) the VCA **linked** against pinned libDaisy with an arena `ws2_host` (compile facts already exist: `facts/repo/cortex-m7`, 76/76 modules); (2) a VCO → VCF → VCA firmware image with a hand-written schedule; (3) `FINDINGS.md`: linked flash and RAM, the libm and soft-float code pulled in, what `ws2_host` must provide | can today's module source build for Daisy unchanged, and what stops it | M10 A2, M8 H8, M10 S5 |
| **XP1** patch compiler prototype | (1) a script turns three bundled patches into a static C++ schedule over the same module sources; (2) built for linux-x64 with the lab's own flags, on patches without feedback edges, its render equals `wirescape_render` byte for byte, or the note names the first differing frame and the engine behaviour that causes it (the engine sums modulation in double with ramps and gathers poly voices: `engine/render.cpp`); (3) the refusal list: what a patch may contain that the compiler cannot place | is the deterministic patch-to-firmware path real, and which engine behaviour it must copy | M10 PL1, CP1, CP2 |
| **XC1** CLAP, build only (later) | the VCA as an effect plugin against pinned CLAP headers | the plugin half of "one module source" | M10 A1 |
**Lab filler that helps them:** M10 S1 (dump the execution order of the bundled patches on three platforms)
is Q3's first filler. XP1 does not wait for it.
The owner flashes hardware; an unflashed build is "build only, unmeasured (owner)".

### 14.4 What this changes in the lab plan
- **M8, M10 and M12 reopen from evidence, not from a schedule.** Their inputs are the ledger rows (LR-2,
  LR-3, LR-4, LR-6), the limitation issues of §6 and the XD1 and XP1 findings.
- **M12 P1 is mostly done** by PRES (per-module panel files) and UI-1 (layout). What stays parked is the
  sandbox (P3) and the custom panels that need it.
- **Suggested experiment order:** XU1 (the owner sees it at once), XD1, XP1, then XC1. One experiment
  bundle at a time, beside the lab tracks, when a slot is free. They are good Sonnet tasks except XP1.

## 15. Who decides what (owner, 2026-11-28; ruling R10)
**Technical: the Planner and the Architect decide, and do not ask.** Module DSP and correctness, OSC and
MIDI stability, engine, host and protocol code, tests, CI, pins, promotion mechanics, task order.

**User-facing: the owner decides or reviews.** User experience, looks and layout, how other people will
use the app, musical workflow, and any creative choice. Two labels carry this, so automation never stalls:

| Label | Use it when | What happens |
|---|---|---|
| `owner-decides` | there is a real choice with no written answer (a new control's behaviour, a layout, a musical rule) | The Architect writes a short design row with the options and a recommendation. **Nothing is built until the owner answers.** The bundle moves on to its next task or the track takes its next bundle |
| `owner-reviews` | the design is already written (0024, 0025) or the change is small, but a user will see or hear it | **Build and merge as usual.** The PR carries screenshots (light, dark, Pi size) or a rendered WAV link and three lines on what changed for the user. The coordinator adds it to the board's "Owner review" list. The owner's notes become follow-up tasks at the front of that track |

**Current tags.**
- `owner-decides`: S3 (lock toggle, Player preview); #771 parts 2–3 (what a soft stop means, the armed
  state, the mappable stop); LR-3 module presets (where they appear); a new panel layout designed in
  `wirescape-test` beyond the generic panel (decided there, before promotion; promoting an existing
  panel is `owner-reviews`); XU1's accent colours.
- `owner-reviews`: MM2 Mappings panel; MM3b map mode; TR3 transport controls; #771 part 1; the OB-h2 Host
  field; Macro UI leftovers; RL; UI-1 (stock panels identical, so the review is GUTTR's panel in the lab);
  SC6 and SC7; each promoted module's sound and panel (GUTTR and Macro first), except the R8 flag
  batches; the `docs/INSTALL.md` change of I1.
- No tag (technical): TR1h, MM3a, PRES, Q1, Q2, `P1-h-osc`, X2, I1, the `session.cpp` fold, the flag
  batches, pin work, XD1, XP1, XC1 (their findings notes go to the owner as reading, not as a gate).
The owner may move any task between the three groups at any time.

## 16. Final Architect review applied (2026-11-28, both repos)
Approved with changes; all are applied.
| Finding | Applied in |
|---|---|
| H1 `wirescape-test` had no runner in the trial; track M would deadlock on the pin | lab TASKS row **W1**; trial file prompts; test TASKS (K after #85) |
| M1 owner tags contradicted each other for GUTTR's panel | §15 |
| M2 a byte-copy promotion could revert a lab fix | M3 r2.4 item 4; #786 |
| M3 sweep tool is a stub; sweep is linux-x64 only | §6, §13.2; M3 r2.4 item 3 |
| M4 UI-1's "pixel-identical" had no test | #784 |
| M5 S0 paths and shared files | TASKS; §3.7 rule 1 |
| M6, M7 slot order; first-start Architect wake | trial file; TASKS |
| M8, M9 XD1 and XP1 re-scoped to what is feasible | §14.3; test TASKS |
| L1–L8 | trial file, PRIORITY, test AGENTS and TASKS |

Signed: claude-planner, 2026-11-28
