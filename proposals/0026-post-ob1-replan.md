<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0026 — Lab plan after OB1: fewer dependencies, track bundles

**Planner run 3 (owner request, 2026-11-28).** Scope: `wirescape-lab` only. The owner asked for a review
of everything left beyond OB1: what to revise, merge or cut, with fewer dependencies and less redundancy,
organised as bundles for three or four builders at a time. This note changes order, grouping and a few
dependencies. It changes no design in 0023–0025 except where a row below says so.

Sources: `ROADMAP.md`, `TASKS.md`, `CURRENT.md` (run 61), the contracts MM, SC, M3, M4, M7 and OB, the
parked contracts M5–M12, and the 19 open issues at `8e18968`. Three Sonnet scouts collected the
inventory; the rulings here were checked at the source lines they cite.

## 0. Summary
1. **Nothing waits for the owner's tests.** OB1's owner items, the Pi rows and the listening list move
   to one owner list (§2). No bundle below depends on them.
2. **The remaining lab work is five independent tracks** (§3). Each track owns its paths, so three or
   four builders can work at once with no cross-track merge order. Order exists only inside a track.
3. **Seven dependencies are cut or shortened** (§4). The main ones: MM4 folds into MM3; SC6 no longer
   waits for the tool host; MM acceptance no longer waits for Pi numbers; the first module-intake task
   needs no owner dispatch.
4. **Redundant rows and trackers are merged or closed** (§5): one name per task, four tracker issues
   become one, three stale issues close, and the lane table is retired.
5. **Parked milestones are re-sorted** (§6): M6 is retired, M11 is dissolved into rows that can run
   today, M8 becomes need-driven, and three facts rows are released as fillers. M5, M9 and M10's build
   rows stay parked.

## 1. What is left (verified state, `8e18968`)
| Area | Left | Not left (merged; docs still say otherwise) |
|---|---|---|
| Macros and mapping (MM) | MM2, MM3, MM4, MM-f numbers, acceptance | MM1 |
| Transport (M3 rows) | TR1h #740, TR3 #741, RL "Reload engine" | TR2 (`modules/clock/dsp.h:8`), M3 accepted |
| Scripts (SC) | SC3, SC5 (design first), SC6, SC7 | SC1, SC2, SC4 |
| Player gates in the lab | P1-h OSC-worker half (unfiled) | P0a, P0b, RS, P1-e, e2, f, g, P1-h audio half |
| Modules | PROMO-n (Macro first), GUTTR in-tree #772, Groove stop #771 | MB1–MB3, SDK-1, CAT-1 |
| Tests and facts | X2 #760, X3 #776, #775 Windows cadence, OB-g7 L0 `config-edits` OSC drops (unfiled) | X1 |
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
| **S1** | MM2 Mappings panel → **MM3** map mode on the controller stream (absorbs MM4, §4 D1) | MM2 merges on the `FakeEngine` path; the `RealEngine` check is a short follow-up after the Macro promotion |
| **S2** | OB-h2 Studio Host field → Macro UI (names, pages) if 0024 §3 leaves anything after MM2 → RL "Reload engine" | small; any order after S1's first merge |
| **S3** | "Lock structure" toggle → Player preview | **design row first** (one page from the Architect; neither has a spec). Filed only after that |

### 3.2 Track T — transport and Groove (`host/sidecar/`, `engine/control/`, Groove, Studio status bar)
| Bundle | Tasks | Notes |
|---|---|---|
| **T1** | TR1h #740 → TR3 #741 | as filed; TR3's TR2 dependency is met |
| **T2** | #771 part 1 (stop lag, Studio only; may start beside T1) → the `session.cpp` Groove fold (after TR1h) → #771 parts 2–3 (soft and hard stop, mappable stop) | parts 2–3 need a short design note: what "end of run" means, and whether the stop is a parameter (then it maps through MM with no new code) |

### 3.3 Track M — module intake (`modules/**`, catalogue files)
| Bundle | Tasks | Notes |
|---|---|---|
| **M1** | GUTTR in-tree #772 → **PROMO Macro** (MOD-5) → MM-f numbers with the real Macro | GUTTR needs no owner dispatch, so the track starts at once. Macro is the promotion every other repo waits for (MM2 `RealEngine`, MM-f, #711 H-14) |
| **M2** | PROMO batch A: the envelopes (MOD-1, MOD-2) and Random (MOD-3), one PR each | each needs a green T2 at a named commit (§4 D5) |
| **M3…** | Later promotions, three per bundle | as modules reach T2 |
One intake PR is open at a time: every promotion rewrites the same generated catalogue files.

### 3.4 Track Q — robustness and facts (tests, `facts/`, `bench/`, `host/osc` tests)
| Bundle | Tasks | Notes |
|---|---|---|
| **Q1** | X3 #776 (ASan wake-only overruns) → #775 (Windows cadence 53 vs 56) → one shared conclusion | both are timing assertions on a loaded runner. Facts first; a harness change needs a ruling, and never a wider tolerance |
| **Q2** | OB-g7 L0 `config-edits` OSC `dropped` rises: fact row, then cause → P1-h OSC-worker half | same thread and files. **Highest Q priority:** "zero OSC drops" is a Player gate (PG10) |
| **Q3** | X2 #760 probe notes mode → fillers from §6 (M12 P0, M10 S1/S5/S6) | fillers only when Q1 and Q2 are done or waiting |

### 3.5 Track I — setup (`tools/pi/`, `tools/windows/`, dependency pins)
| Bundle | Tasks | Notes |
|---|---|---|
| **I1** | T-SHARED #767 Pi PR → Windows PR → #734 VS18 and libremidi pin | #734 needs the Architect's pin scope before it is claimed; it is last so the scope can be written meanwhile |

### 3.6 Later: Track C — scripts (opens when headless H-10 has merged)
| Bundle | Tasks | Notes |
|---|---|---|
| **C1** | SC3 runner vendored in desktop → SC6 auto-sync → SC7 script controls | SC6 no longer waits for SC5 (§4 D2) |
| **C2** | SC5: design note, then build | waits for M12 P0 facts and the panel sandbox decision (§6) |

### 3.7 First wave and the only cross-track rules
**Wave 1 (four sessions):** S1, T1, M1, Q2. A fifth slot, if any, takes Q1 or I1.
**Wave 2:** S2, T2, M2, Q1 or I1. **Then:** S3, C1, Q3, later M bundles.

Cross-track rules, complete list:
1. `apps/studio/src/app/App.ts` is shared wiring for S, T (TR3, #771) and C. Each PR adds its own hunk;
   the second to merge rebases (SR21). Feature code lives in the track's own files.
2. The `session.cpp` Groove fold (T2) starts after TR1h merges (same file).
3. PROMO Macro (M1) releases the `RealEngine` follow-up in S1 and MM-f's real rows. Nothing else in S
   waits for it.
4. Track C waits for headless H-10. SC4's `python -m player check` stays a pinned-headless test.

## 4. Dependencies cut or shortened (ruling R3)
| # | Was | Now | Why it is safe |
|---|---|---|---|
| **D1** | MM3 builds OSC learn on a hidden Monitor; MM4 later moves it to the controller stream (after P1-e) | **MM4 folds into MM3.** Map mode's CC and OSC learn use the controller stream from the start. No hidden-Monitor learn path is written | P1-e and P1-e2 merged (#702, #708) before MM3 started. Studio and the engine ship together, so no old engine lacks the capability; `FakeEngine` advertises it. The stop-gap would be written and deleted. MM3 keeps its Claude contract review |
| **D2** | SC6 after SC3 **and SC5**; SC7 after SC6 | SC6 after SC3 only | Auto-sync needs the runner's `--print-config` and `ui.scriptLinks` (0025 §4.4). It needs nothing from the tool host or the Python editor. SC acceptance already excludes SC5 |
| **D3** | MM acceptance needs MM-f with Pi rows | Hosted rows plus "unmeasured (owner)" | R1.3; the cap stays 64 either way |
| **D4** | MM2 listed behind the held B1 lane queue; no bundle | Released now as S1 | The lane hold predates the bundle pool; MM1 has merged |
| **D5** | Each PROMO waits for the owner to request a T2 run | **Owner decision asked (§8):** let the lead dispatch T2 for a module once its `wirescape-test` PR has merged. Until answered, M1 starts with GUTTR | T2 is device-free CI; only its Actions minutes are the owner's |
| **D6** | TR1h listed behind bundle M, Gate P0, TR1e, SC2; TR3 behind SC1, SC2, TR2 | All met; the gate text is deleted | merged: `027db95`, `869e088`, `044490c`, `23f3fe2` |
| **D7** | M11 capability modules wait for M8 (new header) and M12 (panels) | Built in `wirescape-test` on today's SDK where they need no new host service (§6) | MB2 and MB3 made drop-in real; a module that cannot be built names its gap as a limitation issue, which is the M8 input the plan wants |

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
| **M6** module tools MT2–MT5 | **Retired in the lab.** Inbox A3 closes | `tools/module/` already has `matrix.py`, `render.py`, `check.py`; `wirescape-test` owns the harness. MT5's stock sweep becomes one optional facts filler |
| **M8** module format and SDK | Parked, but **need-driven**: H5 is done by MB2 and MB3; H4a's clock is SDK-1. H1 (header rename) and H2 are not started without a limitation issue that needs them. The reopen trigger (three promotions) stands | a rename with no consumer is churn; promotions will name the real gaps |
| **M9** rebuild without restart | Stays parked | `wirescape-test` gives the fast loop |
| **M10** portability | Build rows stay parked. **Facts S1, S5 and S6 are released as fillers** (no dependency) | the portability goal needs the numbers before any design is trusted |
| **M11** module classes | **Dissolved.** C1 (GUTTR) is #772 now. K1 Logic and Math, K5 MIDI Out and other K rows that need no new host service go to the `wirescape-test` pool. K rows that need a host service (K2 buses, K7 assets, K8 recorder, K9 bridge) and C2/C3 stay parked under M8 | D7 |
| **M12** module panels | **P0 facts released as a filler.** P1 (`panel.json` in the module folder) is unblocked by MB2 and is the candidate fix for §3.3's serial catalogue writes; the Architect decides whether to file it after P0. P3 (sandbox) is SC5's real prerequisite | SC5 is the only active row with a hidden large dependency; measuring first keeps it honest |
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

## 8. Owner decisions asked (none blocks wave 1)
1. **T2 dispatch (D5):** may the lead dispatch a `wirescape-test` T2 run for a merged module without
   asking each time? Default until answered: no; M1 starts with GUTTR.
2. **Lock toggle and Player preview (S3):** still wanted for Studio? Default: keep, design row first,
   after S1 and S2.
3. **Lane table:** confirm `BUILDERS.md` becomes history under the new Claude workflow. Default: yes
   (this run marks it so; the owner's workflow doc replaces it).

## 9. What would overturn this
- **D1:** a shipped configuration where Studio talks to an engine without the controller-stream
  capability. Then MM3 needs the fallback after all.
- **D2:** an auto-sync rule that turns out to need a tool-host grant. Then SC6 returns behind SC5's design.
- **Five tracks:** two tracks colliding on the same files more than once per wave. Merge them into one.
- **M11 dissolved:** a K module that cannot be written on today's SDK without host changes. It returns to
  the parked list with its limitation issue.
- **Q2 first:** the fact row shows the `dropped` rises are a counter artefact of config edits (routes
  rebuilt), not lost packets. Then Q2 becomes a spec line and a test, and Q1 goes first.

## 10. Edits for the Architect
1. Transcribe D1 into `MM.md` (MM3 row absorbs MM4; acceptance text) and D2, D3 into `SC.md`, `MM.md`.
2. File issues: MM2, MM3, OB-h2 Studio Host field, RL, P1-h-osc, the OB-g7 L0 fact row, PROMO Macro.
3. Write the two short design rows: #771 parts 2–3 and S3 (lock toggle, Player preview).
4. Write the #734 pin scope. Decide #223 and #451 (§5.4). Close #200–#202 and inbox A3.
5. Add the R1.4 table to `OWNER_LOCAL_TESTS.md`.
6. This run updates `ROADMAP.md`, `PRIORITY.md`, `TASKS.md` and the `BUILDERS.md` header.

Signed: claude-planner, 2026-11-28
