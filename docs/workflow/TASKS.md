<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Lab tasks

Since 2026-11-28 tasks run by the automatic workflow ([0027](../../proposals/0027-automatic-workflow.md);
owner's guide [AUTOMATION](AUTOMATION.md)). **Live state is on the board
([#855](https://github.com/kalharbi11/wirescape-lab/issues/855)) and in the issue labels, not in this file.** This file holds the plan: what is filed,
in what order, and what comes next.

## Rules
> Rule 4 as written here is effective at Workflow v3 Stage 3; until then the version in `main` applies.


1. **A task is an issue with a task block** (0027 §3): `paths`, `read first`, `must pass`, `done when`,
   `effort`, `merge`, `depends`, `release`, `runner`, and optionally `order`, `review`, `inputs`.
2. **Nobody claims by hand.** Tick releases a task when its `depends` are merged, starts the job and
   writes the claim. One issue, one branch `task/<n>-<slug>`, one PR.
3. **Order** is the block's `order`, then the issue number. Tick does not start a task whose `paths`
   overlap a task in flight (SR16), so tracks still run side by side and never collide.
4. **Merge class.** `merge: lead`: Tick merges the exact green head. `merge: architect`: the Lead or the Architect
   approves that head first (STANDING "Who decides what"). Control paths are always `merge: architect`.
5. **Tier** (`effort`): light = Haiku, standard = Sonnet, heavy = Opus. A failed attempt or fixer round
   moves one tier up.
6. **Design review.** A task whose result a player sees, touches or hears carries `review: design`;
   the Claude reviewer looks and prepares anything the owner should decide.
7. **Never loosen to pass.** Contracts, CI gates and SR rules are unchanged.

## Trial A1 (filed 2026-11-28; 4 builder slots)
| Order | Task | What | Tier | Merge | Depends |
|---|---|---|---|---|---|
| 10 | [#860](https://github.com/kalharbi11/wirescape-lab/issues/860) A1-01 | PROMO-h: promotions stop editing three bench tests (A137) | standard | lead | — |
| 20 | [#861](https://github.com/kalharbi11/wirescape-lab/issues/861) A1-02 | Drop-in order check: exact equality, duplicate-ID case (A140) | light | lead | — |
| 30 | [#862](https://github.com/kalharbi11/wirescape-lab/issues/862) A1-03 | X2: CPU probe held note and chord | standard | lead | — |
| 40 | [#863](https://github.com/kalharbi11/wirescape-lab/issues/863) A1-04 | W-2: `dev.py accept` reads the task block | standard | lead | — |
| 50 | [#864](https://github.com/kalharbi11/wirescape-lab/issues/864) A1-05 | W-4: Tick scenario tests (every task life converges) | standard | architect | — |
| 60 | [#865](https://github.com/kalharbi11/wirescape-lab/issues/865) A1-06 | P1-h-osc: allocation and lock watch on the OSC worker | standard | architect | — |
| 70 | [#870](https://github.com/kalharbi11/wirescape-lab/issues/870) A1-07 | M3 contract: PROMO-n row drops the three bench tests | light | lead | #860 |
| 80 | [#866](https://github.com/kalharbi11/wirescape-lab/issues/866) A1-08 | T-SHARED, Pi half | standard | lead | — |
| 90 | [#867](https://github.com/kalharbi11/wirescape-lab/issues/867) A1-09 | Q-OBc step 1: inventory of the five OB-c oracles | standard | lead | — |
| 100 | [#868](https://github.com/kalharbi11/wirescape-lab/issues/868) A1-10 | RL: "Reload engine" in Studio and desktop (`review: design`) | standard | lead | — |
| 110 | [#869](https://github.com/kalharbi11/wirescape-lab/issues/869) A1-11 | W-6: Codex worker for the laptop | heavy | architect | — |
| 900 | [#871](https://github.com/kalharbi11/wirescape-lab/issues/871) A1-R | **Trial A1 report** from the collected run data | standard | lead | all eleven |

**Prepared for the owner by the Claude reviewer** (`needs/design-review`): [#771](https://github.com/kalharbi11/wirescape-lab/issues/771) Groove stop
behaviour (parts 2–3; owner approved, now G-1/G-2), [#798](https://github.com/kalharbi11/wirescape-lab/issues/798) module presets (LR-3), [#799](https://github.com/kalharbi11/wirescape-lab/issues/799) panel accent colour (LR-4).

## After the trial (queued; `release: architect`, so the Architect reads the report first)
| Task | What | Notes |
|---|---|---|
| [#872](https://github.com/kalharbi11/wirescape-lab/issues/872) P-01 | Device runbook P5: GUTTR benchmark from `modules/guttr` (A140) | standard, lead; **released** run 77 |
| [#873](https://github.com/kalharbi11/wirescape-lab/issues/873) P-02 | T-SHARED, Windows half | `runner: local`: waits for Codex on the laptop; **released** run 77; no Linux fallback (A151, #924) |

## Groove stop (#771 parts 2–3; owner approved 2026-11-29; ruling A146)
| Task | What | Tier | Merge | Notes |
|---|---|---|---|---|
| G-1 (order 120) | Module: second STOP press within 400 ms stops now; a late press keeps the stop queued; DESIGN and guide | standard | lead | filed this run |
| G-2 (order 130) | Studio: act on press, every press while running sends STOP, armed blink on the beat, tooltip (`review: design`) | standard | lead | [#891](https://github.com/kalharbi11/wirescape-lab/issues/891); `depends: #890`, `release: auto` (run 71): Tick releases it when G-1 closes |

## Lanes (Architect run 73, owner 2026-11-29: 5 slots, `queue_low` 12, file ahead without conflicts)
Tasks in one lane share a build file, so Tick runs them one after another; different lanes run at the same time.
Each OB-c row writes its own `facts/tests/ob_c_row<N>_*.md`. The Architect links them from the inventory once they merge.
| Lane (shared file) | Tasks, in order |
|---|---|
| engine (`engine/CMakeLists.txt`) | #887 X2 → [#897](https://github.com/kalharbi11/wirescape-lab/issues/897) Q-OBc-4 → [#901](https://github.com/kalharbi11/wirescape-lab/issues/901) Q-OBc-1 panic gap (heavy) |
| host (`native/CMakeLists.txt`) | #889 P1-h-osc → [#896](https://github.com/kalharbi11/wirescape-lab/issues/896) Q-OBc-3 → [#902](https://github.com/kalharbi11/wirescape-lab/issues/902) Q-OBc-2 buffer change |
| host/document (`host/document/CMakeLists.txt`) | #893 G-1 → [#903](https://github.com/kalharbi11/wirescape-lab/issues/903) G-3 mapped STOP test (`depends: #890`) |
| Studio (`apps/studio/**`) | [#891](https://github.com/kalharbi11/wirescape-lab/issues/891) G-2 (`depends: #890`) |
| Tick (`tools/lab/**`, `merge: architect`) | this run's PR → [#904](https://github.com/kalharbi11/wirescape-lab/issues/904) W-8 `UNRELATED:` re-add |

## Studio restart placement (#894, owner chose option 2; ruling A147)
| Task | What | Tier | Merge | Notes |
|---|---|---|---|---|
| RL-2 (order 140) | "Restart engine" moves next to the engine status chip; busy state, Dismiss, one name (`review: design`) | standard | lead | filed run 74 |

## Module presets and accent (#878, owner chose A and A; ruling A154; filed run 81)
| Task (order) | What | Tier | Merge | Notes |
|---|---|---|---|---|
| LR-3 (150) | `modules/<folder>/presets.json`, generated into Studio; card-header dropdown reads it; Chaos Lite's presets move out of core code; GUTTR's 11 from its README (`review: design`) | standard | lead | Studio paths overlap LR-4, so Tick runs them one after the other |
| LR-4 (160) | Optional `accent` theme token in `panel.json`: header strip, code badge, hero knob; full-patch screenshots in every look (`review: design-gate`) | standard | lead | the owner reviews after the gate. **Held (run 84):** PR #958 waits for CARD-1 (A158) and a green new head (A157); then a fixer runs the Studio suite and adds the screenshots. **Run 86 (A160):** #931's paths narrowed so CARD-1 can dispatch while #958 is open; the fixer also needs #963 (empty `package.json` in the job root) |
| CARD-1 (165) | Stock-cards gate accepts a declared card change: ID in `docs/workflow/stock-card-changes.json` (Architect-owned, cap 3, expiry) **and** a changed panel hash (A158) | standard | architect | filed run 84; **approved 2026-11-30** (#970 at `b1a7eca`); LR-4's GUTTR entry expires 2026-12-07 |

## Workflow hardening (Trial A1 report §7.3; ruling A153; filed run 81; all `tools/lab/**`, `merge: architect`)
| Task (order) | What | Tier |
|---|---|---|
| W-9 (170) | Ledger lines gain `dispatched_by` and, on `no_commit`, `no_commit_reason` | standard |
| W-10 (180) | `queue_exhausted` clears itself when the owner answers an `owner-decides` or `needs/owner` item; one owner ping per 24 h while it stays set over 6 h | standard |
| W-11 (190) | Board: `runner: local` tasks show under "Waiting for Codex" while Codex is offline, not under Ready | standard |
| W-12 (200) | An Architect `Merge main:` comment on a red PR makes Tick update the branch instead of starting a fixer; it counts as one fixer round | standard; **merged** (#983) |
| W-13 (205) | Named usage checkpoints (`usage_checkpoints`: `post-879`, `plan-0028` at 01:43:00Z), one board line each with the first `seven_day` meter (owner request #960; A159; filed run 84) | standard; **approved run 86** (#967) |
| W-14 (163) | Task blocks reject Python-list values; the pack renders parsable blocks (#965) | light; **approved run 86** (#966) |
| W-15 (206) | Tick: no full-ledger read on every tick when the baseline equals a checkpoint and the state has no `since` (W-13 review Low 1) | light; filed run 86; **approved** (#986, `ae009a1`) |

## Owner directive 2026-11-29 (plan [0028](../../proposals/0028-owner-directive-plan.md), APPROVED; A156)
Workstreams W1 promotions, W2 M6/M8, W3 Studio and panels, W4 stability, W5 scripting and workflow, W6 acceptance. Filed in batches (0028 §6). Owner tests: [OWNER_TEST_PLAN](OWNER_TEST_PLAN.md).

**Batch 1 (run 83, 2026-11-30):**
| Row (order) | Task | Tier | Merge |
|---|---|---|---|
| M6-1 (300) | `promote.py` PR block gains the Findings and "first touch" skeleton (M3 "Findings") | light | architect |
| S-1 (310) | MM-f hosted linux-x64 rows with the real `essentials.macro`, 64 and 128 nodes (GC-6) | standard | lead |
| S-2 (320) | Native check of Studio mappings: a Macro page and mapping nodes load and drive their targets in the real engine, device-free CTest | standard | lead |
| S-3 (330) | One Studio spec: CC, OSC and internal (Macro) mappings share learn, undo and Macro-page results | standard | lead |
| Q-3 (340) | OSC soak classification fact: defect, documented transition, or hardware timing limit | standard | lead |
| LP-1 (350) | Listening-package script: loudness-matched blind X/Y pairs, key file, cue per clip, M4 edit timestamps | standard | lead |

**Batch 2 (cloud run, 2026-11-30, A162/A163):** released by Tick when #950 (fetch step, this run's PR) and the named issues close.
| Row (order) | Task | Tier | Merge | Depends |
|---|---|---|---|---|
| P0 | [#974](https://github.com/kalharbi11/wirescape-lab/issues/974) `wirescape-test`: drop the private `beat_clock.h` copies (its LR-8), bump LAB_PIN. Not a Tick task: Codex or the owner's workshop session; a cloud run after 2026-12-01 | — | — | — |
| P1 (400) | [#844](https://github.com/kalharbi11/wirescape-lab/issues/844) PROMO Random (`inputs: wirescape-test`). Two attempts could not rebuild `wire-describe` offline (A181). The trusted deps step landed in #1083 (`fb409a3`); attempts reset 2026-12-01. The chain P2–P5b waits on it | standard | architect | #950, #974 |
| P2 (401) | [#975](https://github.com/kalharbi11/wirescape-lab/issues/975) PROMO Clock Div/Mult | standard | architect | + #844; merged `9ddf66f` (PR #1269, 2026-12-03) |
| P3 (402) | [#976](https://github.com/kalharbi11/wirescape-lab/issues/976) PROMO Rhythm Lanes | standard | architect | + #975 |
| C-1a (410) | [#972](https://github.com/kalharbi11/wirescape-lab/issues/972) vendor `wsrun.py`, `ws.py` at H-10 `d31ff88` (`inputs: wirescape-headless`). **Blocked (2026-11-30):** both jobs ended before the model (0 tokens); the trusted inputs step needs a cloud run (#1009). #844 held for the same step. **Cause found (cloud run, 2026-11-30):** `safe.directory` step could not stat the runner work dir; fix in #1038 (`cd /`, plus `WIRESCAPE_CHROMIUM`), owner merges; then #1009 closes and releases #972, #844, #1047. **Merged** `087d7e8` (#1078) | light | lead | #950 |
| C-1b (420) | [#973](https://github.com/kalharbi11/wirescape-lab/issues/973) desktop main supervises the runner. **Merged** `7b56c2f` (#1079) | standard | lead | #972 |

**Batch 3 (cloud run 2, 2026-11-30, A166, A167, A169):** filed as issues with these titles; the board has the numbers.
| Row (order) | Task | Tier | Merge | Depends |
|---|---|---|---|---|
| M8-1b J1 (430) | readouts in the SDK header and helper. **Merged** `13e31a5` (#1002; A171) | standard | architect | — |
| M8-1b J2 (431) | engine copies readouts to taps, lock-free. **Approved** 2026-11-30 (#1014 at `97db677`; the store lives in the layout `Slot`, shared per instance: J2's choice under A166 §9.4) | heavy | architect | J1 |
| M8-1b J3 (432) | catalogue, `subscribeReadouts`, telemetry push (SR17). **Attempt 1 out of path (2026-11-30); A173:** generated outputs and `test_protocol.py` added to paths, `readouts` typed `object` in the schema, attempts reset | heavy | architect | J2 |
| Q-5 (438) | `additionalProperties` (schema form) in the restricted protocol subset (`validate.py`, `generate.py`, templates); tighten `telemetry.readouts` to numbers, schema negative sample (A173, 0029 §9.7). Filed 2026-11-30 (lead run). **Approved** `60d7c75` (#1022) | standard | architect | M8-1b J3 #992 |
| M8-1b J4 (433) | `step_sequencer` witness. #993 / PR #1029 **approved** at `04abdae` 2026-11-30 (A175 fixture) | standard | architect | J3 |
| M8-1b J5 (434) | GUTTR's seven readouts (LR-2). #994 / PR #1032 **approved** at `296e82b` 2026-11-30 (A175 fixture, 687-byte insertion) | standard | architect | J4 |
| M8-2 J1 (435) | scratch fields in `ws2_memory`/`ws2_config`, `Setup::scratch()`. #1016 approved at `cc42f23` (2026-11-30); legacy-size config/memory stay accepted (0031 §7 test 1) | standard | architect | M8-1b J1 |
| M8-2 J2 (436) | engine allocates around `prepare` and frees it, with tests | standard | architect | M8-2 J1, M8-1b J2 |
| M8-2 J3 (437) | GUTTR's FFT scratch moves to prepare scratch (LR-6). #997 / PR #1051: MB2 and M1 paired red because `module_cpu_probe` lends no scratch; **A177** grants `engine/tests/module_cpu_probe.cpp`, attempts reset 2026-12-01. **Approved** `baf377f` (2026-12-01) | standard | architect | M8-2 J2, M8-1b J5 |
| SC5a (440) | [#998](https://github.com/kalharbi11/wirescape-lab/issues/998) workspace script files in desktop main (PR #1082) | standard | lead | C-1b #973 |
| C-2b (441) | [#1043](https://github.com/kalharbi11/wirescape-lab/issues/1043) script link, Sync now and unlink in the OSC In editor (SC6 part 2; C-2a merged `30f0a67`; `App.ts` seam granted A187). PR #1094: Windows flake again (A183), fixer round 2 merges `main` only | heavy | lead | #973, #998 |
| SC5b (442) | [#1044](https://github.com/kalharbi11/wirescape-lab/issues/1044) a script save runs the sync (one test) | light | lead | #1043, #998 |
| SC7 (443) | [#1045](https://github.com/kalharbi11/wirescape-lab/issues/1045) script controls and run state in the generic panel (C-3) | standard | lead | #1043 |
| SC6c (444) | untouched generic-default rows with no cable count as free when syncing (0025 §4.4 as amended, A184; `review: design`). Filed 2026-12-01. PR #1104 red on the desktop runner race (A186): held until FLAKE-3 merges, then merges `main` | standard | lead | #1043 |
| S-5 (445) | Studio shows readouts in the generic panel (0029 §5 Studio side; `review: design`); a row appears only once a value has arrived, so stock cards stay byte-identical. Filed 2026-11-30 (lead run) | standard | lead | M8-1b J4 #993 |
| A171 (446) | [#1010](https://github.com/kalharbi11/wirescape-lab/issues/1010) no bare `std::min(`/`std::max(` in SDK headers, with a scan test. **PR #1013 → fixer round 2 (A172):** the scan matches only `std::(min|max)\s*\(`; template-argument calls are not bare; no path grant | light | lead | M8-1b J1 #990 |
| J3b (447) | catalogue `readouts` follow the engine's table validation and the schema bounds (A174); #1023 approved at `ab95039` (2026-11-30) | light | architect | M8-1b J3 #992 |
| CN-5 (448) | continuity harness rows: `setData` per data user, `setTransport bpm` (M4 A-1 gap 3, A176). Filed 2026-11-30. **PR #1046 approved at `a4e5015` (2026-11-30).** Merged `cc41995`. The capture itself is an Architect cloud run (#1036; owner said yes 2026-12-01; waits for an owner-started `architect:run`) | standard | architect | none |

**Next (after batch 3):** S-5 filed (lead run, 2026-11-30); SC5b after SC6; Q-4 split of #939; P4 onward after P3; W6 A-1 to A-3. Earlier note: Q-1 and M8-1a design rows (drafted this run, see CURRENT), then Q-2, M8-1b jobs, M8-2; C-4, S-4 design rows; Q-4 split of #939; P4 onward after P3 (folders `function_envelope`, `adsr`, `lfo` in `wirescape-test`). W6 A-1 to A-3 (Architect) in the next run with room.

## Workflow revision (plan [0032](../../proposals/0032-workflow-revision.md) Stage 1; filed 2026-12-01, cloud run; A178)
All `standard`. The `tools/lab/tick.py` tasks share paths, so Tick runs them one at a time (SR16).

| Order | Issue | Task | Merge |
|---|---|---|---|
| 300 | [#1055](https://github.com/kalharbi11/wirescape-lab/issues/1055) WR-1 | Tick: undo state after a failed dispatch | architect |
| 305 | [#1056](https://github.com/kalharbi11/wirescape-lab/issues/1056) WR-2 | Tick: an attempt reset reaches an open PR (the #1051 case) | architect |
| 310 | [#1057](https://github.com/kalharbi11/wirescape-lab/issues/1057) WR-3 | Tick: an item the Architect saw and left wakes it again (6 h; then the owner) | architect |
| 315 | [#1058](https://github.com/kalharbi11/wirescape-lab/issues/1058) WR-4 | Board: every trusted PR with one review state | architect |
| 320 | [#1059](https://github.com/kalharbi11/wirescape-lab/issues/1059) WR-5 | Board: owner lines say why; four PR states (after WR-4) | architect |
| 325 | [#1060](https://github.com/kalharbi11/wirescape-lab/issues/1060) WR-6 | Tick: branch conflict is not a failure; snapshot order; stuck-verdict age. PR #1140 sent back (A194, 2026-12-02) | architect |
| 330 | [#1061](https://github.com/kalharbi11/wirescape-lab/issues/1061) WR-7 | Verdict: optional workflows a head must have, from its changed paths | architect |
| 335 | [#1062](https://github.com/kalharbi11/wirescape-lab/issues/1062) WR-8 | `publish.py`: publish only for this job's own claim (PR #1071 approved at `1e273da`) | architect |
| 340 | [#1063](https://github.com/kalharbi11/wirescape-lab/issues/1063) WR-9 | Ledger: one event id per line, folded once | architect |
| 345 | [#1064](https://github.com/kalharbi11/wirescape-lab/issues/1064) WR-10 | Board: the checkpoint meter reading ("not seen") | architect |
| 350 | [#1065](https://github.com/kalharbi11/wirescape-lab/issues/1065) WR-11 | Doctor: the five GitHub settings the workflow relies on. PR #1155 sent back (A200, 2026-12-02): Actions-approve default `true` until `facts.yml` uses the App token; fix approved at `8f2268a` (2026-12-02) | architect |
| 355 | [#1157](https://github.com/kalharbi11/wirescape-lab/issues/1157) WR-15b (filed 2026-12-02, after #1065) | `count_dispatchable` caps ready `runner: local` tasks at Codex's advertised slots (A188). PR #1165 approved at `e8ab79a` (2026-12-02) | architect |
| 356 | CHK-1 (filed 2026-12-02, after #1065) | usage checkpoint `plan-0032` at the WR-9 merge, `2026-12-02T05:08:18Z` (0032 Stage 2) | architect |
| 357 | RUL-1 (filed 2026-12-02) | move spent, evidence-only and superseded rows to `docs/archive/RULINGS_closed.md` (0032 Stage 2; no row edited) | lead |
| 307 | [#1084](https://github.com/kalharbi11/wirescape-lab/issues/1084) WR-14 | Tick starts an independent review job for green `merge: architect` PRs (filed 2026-12-01, cloud run). PR #1095 is off by default (`review_enabled`). A185 and A186 held it; Codex approved `ec9c90d` and the Architect agreed (2026-12-01) | architect |
| 308 | WR-14b (filed 2026-12-01) | Turn on `review_enabled` once #1084 merges. The workflow role and `docs/roles/REVIEW.md` landed in #1083 | architect |
| 298 | [#1090](https://github.com/kalharbi11/wirescape-lab/issues/1090) WR-15 (filed 2026-12-01, run for #1088; moved to 298 by the Codex lead) | Tick wakes the queue on dispatchable work: in-progress plus ready tasks not path-blocked and not waiting for Codex, against `slots`, beside `queue_low` | architect |
| 360 | [#1085](https://github.com/kalharbi11/wirescape-lab/issues/1085) SNAP-1 | `tools/lab/snapshot.py`: one read of the lab's state (0032 Stage 2, filed early; disjoint paths) | architect |
| 360 | [#1066](https://github.com/kalharbi11/wirescape-lab/issues/1066) WR-12 | Archive 14 retired workflow and context documents (A179: three link targets in `README.md` and the planner notes, `ed38fe8`) | lead |
| 300 | [#1072](https://github.com/kalharbi11/wirescape-lab/issues/1072) FLAKE-1 | `abi2_sidecar_audio_recovery_tests` dies silently on Windows: report how, fix if found (A180) | lead |
| 301 | FLAKE-2 (filed 2026-12-01) | the third event (A183): name the failed check and section; `test_631` waits on its expected sentinel | lead |
| 302 | [#1216](https://github.com/kalharbi11/wirescape-lab/issues/1216) FLAKE-4b (filed 2026-12-02) | null-sink edit soak reports a wake-only overrun instead of failing; render overruns and faults still fail (A211). PR #1247 sent back (A213): SR7 grants `host/sidecar/protocol_tests.py`, whose soak smoke still asserts `overruns == 0`. Fix approved at `5dff4d0` (2026-12-02) | architect |
| 303 | FLAKE-5 (filed 2026-12-02, A213) | Studio `groove-stop-presses.spec.ts` "A146: keyboard Space and Enter each send one edge": second event (A172); find and fix the race | lead |
| 304 | FLAKE-6 (filed 2026-12-03, Lead; A183 applied) | Windows `abi2_sidecar_audio_recovery_tests` fourth event, now named: `asio-osc-rebind` "OSC graph loads into fake ASIO playback" (PR #1345, run 47103486938). Print the `loadGraph` reply in the check, find the cause from source, fix if found | lead |
| 299 | FLAKE-3 (filed 2026-12-01) | desktop `scripting-runner.spec.cjs` polls for the stub's args and pid files instead of reading them at `running` (A186); #1095 and #1104 wait on it | lead |
| 365 | [#1067](https://github.com/kalharbi11/wirescape-lab/issues/1067) WR-13 | Entry pages point at today's workflow (after WR-12) | lead |

Not filed, `.github/**` (an owner-started Architect run): Tick concurrency for skipped runs (try in `wirescape-test` first); a `pull_request_review` trigger after WR-4; delete the dead App-key fallback in the model jobs; thin workflow files. Stage 2 rows (one snapshot module, generated state cells here, the RULINGS split, checkpoint `plan-0032`) are filed when Stage 1 merges.

## Workflow v3 wiring (0034 §8.2; owner priority #929; filed 2026-12-02)
All `merge: architect`. The `tick.py` tasks share paths, so they run one after another behind `depends:`. Drafts of the next steps: [04_W2_TASKS](../context/planner/v3/04_W2_TASKS.md).

| Order | Issue | Task | State |
|---|---|---|---|
| 261 | [#1196](https://github.com/kalharbi11/wirescape-lab/issues/1196) W1a | Tick folds inbox and assessment entries (flag off) | PR #1200 approved at `6a2736f` (2026-12-02) |
| 262 | [#1197](https://github.com/kalharbi11/wirescape-lab/issues/1197) W1b | owner answers and shadow reader log (flags off) | PR #1212 approved at `13dda44` (2026-12-02, A207) |
| 263 | [#1207](https://github.com/kalharbi11/wirescape-lab/issues/1207) W2a | Tick knows lead runs and `lead/run-*` docs PRs; `lead` block off | PR #1219 approved at `622ed95` (2026-12-02, A208) |
| 264 | [#1213](https://github.com/kalharbi11/wirescape-lab/issues/1213) W2b | Lead wake, pace, lock, fallback (`lead.enabled` off) | PR #1222 approved at `1375f53` (2026-12-02) |
| 265 | [#1220](https://github.com/kalharbi11/wirescape-lab/issues/1220) W2c | routing: green `merge: architect` PRs go to the Lead (P14) | PR #1227 approved at `c8f3572` (2026-12-02) |
| 266 | [#1223](https://github.com/kalharbi11/wirescape-lab/issues/1223) W2d | merge-time check (`merge_check.enabled` off) | PR #1229 approved at `9d5a7eb` (2026-12-02) |
| 267 | [#1208](https://github.com/kalharbi11/wirescape-lab/issues/1208) W2e | the Architect pack lists the Lead's approvals (P24) | PR #1210 approved at `f6edff9` (2026-12-02) |
| 268 | [#1214](https://github.com/kalharbi11/wirescape-lab/issues/1214) W1c | an `Owner question:` in the item's own body counts (found reviewing #1212; before `owner_answers.enabled`) | PR #1225 approved at `effd92b` (2026-12-02) |
| 269 | [#1215](https://github.com/kalharbi11/wirescape-lab/issues/1215) W2e-b | Lead-approvals file: no `none` without a login; paging stops at `since` (Lows from #1210) | PR #1218 approved at `b37db41` (2026-12-02) |
| 268 | [#1232](https://github.com/kalharbi11/wirescape-lab/issues/1232) W2g | merge-time path fence on every tracked PR | PR #1241 approved at `85dd5c7` (2026-12-02) |
| 269 | [#1233](https://github.com/kalharbi11/wirescape-lab/issues/1233) W2h | ledger fold keeps Lead completions out of Architect state | PR #1248 approved at `217e68c` (2026-12-02) |
| 270 | [#1234](https://github.com/kalharbi11/wirescape-lab/issues/1234) W2i | Tick routes `role:lead` inbox entries to the Lead wake | PR #1252 approved at `aaf38cf` (2026-12-02) |
| 271 | [#1235](https://github.com/kalharbi11/wirescape-lab/issues/1235) W2j; [#1239](https://github.com/kalharbi11/wirescape-lab/issues/1239) W2f2 | packs deliver role entries; Lead stale items | #1235: PR #1254 approved at `8213c70` (2026-12-02); #1239 ready |
| 271 | [#1255](https://github.com/kalharbi11/wirescape-lab/issues/1255) W2n (filed 2026-12-02, A216) | pack/apply/Tick delivery acknowledgment: recorded live/fallback decision, delivered entry keys kept through completion and ledger replay | merged `74f0d59` (PR #1264) |
| 271 | [#1244](https://github.com/kalharbi11/wirescape-lab/issues/1244) W2l (filed 2026-12-02, A212) | the `v3` usage checkpoint: fold by run start, crossing runs, pool and unknown totals (0034 §6.7, §8.2) | merged `76f094a` (PR #1267) |
| 271 | [#1250](https://github.com/kalharbi11/wirescape-lab/issues/1250) W2m (filed 2026-12-02, A214) | one idempotent archive record on ledger #856, linked from board #855 | merged `ae026b3` (PR #1275) |
| 270 | [#1262](https://github.com/kalharbi11/wirescape-lab/issues/1262) W2k-a (filed 2026-12-02, A220) | v3 acceptance suite, merged rows (1a, 2a, 3 with the stale-PR wake, P7), own test file | merged `5f0e118` (PR #1265) |
| 272 | [#1236](https://github.com/kalharbi11/wirescape-lab/issues/1236) W2k-b | v3 acceptance suite, checkpoint and W2n rows (0034 §8.1) | merged `1e87380` (PR #1277, 2026-12-03) |
| 273 | [#1258](https://github.com/kalharbi11/wirescape-lab/issues/1258) W2o (filed 2026-12-02, A219) | one trusted exact-head review-marker parser for the wake, `review_state` and the review pack; no repeat review of a reviewed head | **parked until first-release leg L3 (A227):** PR #1280 closed unmerged, branch kept at `ebd2d52`; `status/blocked`, depends #976 |
| 274 | [#1281](https://github.com/kalharbi11/wirescape-lab/issues/1281) W2p (filed 2026-12-03, A227) | hold a non-`done` handoff with `needs/lead`; `architect_only_paths` (config and gate code) never go to the Lead; no merge while `merge_check` and `approval_role_marker` differ | merged `4ed75bd` (PR #1291, 2026-12-03; A229, A230) |
| 275 | PR-A (A227) | activation flags and caps 24/20 | merged `a403db0` ([#1299](https://github.com/kalharbi11/wirescape-lab/pull/1299), 2026-12-03 05:02Z) |
| — | cutover [#1163](https://github.com/kalharbi11/wirescape-lab/pull/1163) | v3 docs cutover and activation | **merged `805f6ab` (2026-12-03 04:52:26Z) on the owner's `Owner: activate v3 c46dffe`; the `v3` boundary.** PR-B [#1314](https://github.com/kalharbi11/wirescape-lab/pull/1314) adds the checkpoint |
| — | S-B [#1198](https://github.com/kalharbi11/wirescape-lab/pull/1198) | `lead` role in the workflow | approved at `1b71002` (A205); the owner or a cloud session merges |
| — | model input (cloud-run issue, 2026-12-02) | `model` dispatch input for the Lead (P15) | owner or cloud run; before `lead.enabled` |

## v3 first release (trial; V3_ACCEPTANCE "First release"; A227, A233)
8 slots, refilled; new trial work stops after 12 merged tasks; gate [#1309](https://github.com/kalharbi11/wirescape-lab/issues/1309) closes then and releases US-2 and US-3. Released 2026-12-03 after the `v3` archive.

| Issue | Task | Lane | State |
|---|---|---|---|
| [#976](https://github.com/kalharbi11/wirescape-lab/issues/976) | PROMO Rhythm Lanes (P3) | L1 | merged `1226188` (#1319) |
| [#1124](https://github.com/kalharbi11/wirescape-lab/issues/1124) | M7-A3 after-numbers summary | L2 | merged `2c5aed3` (#1317); M7 acceptance by numbers is the Architect's next M7 item. Known gap: reverb R2 decay rows are `not_run_quick_mode` in the `--quick` pack |
| [#1258](https://github.com/kalharbi11/wirescape-lab/issues/1258) | W2o review-marker parser | L3 | PR #1280 approved at `95e4a25`; Tick cannot merge it (A236), cloud Architect merges at that head |
| [#1040](https://github.com/kalharbi11/wirescape-lab/issues/1040) → [#1041](https://github.com/kalharbi11/wirescape-lab/issues/1041) → [#1042](https://github.com/kalharbi11/wirescape-lab/issues/1042) | PROMO Function Envelope, ADSR, LFO | product | #1040 merged (#1325); #1041 merged `c71b603` (#1354); #1042 blocked until wirescape-test #106 (A248, PR #1403) |
| M1-D/CARD-2 (filed 2026-12-03) | Declared override changes in the M1 paired and stock-cards gates (A237) | product | queued; #1325 waits for it, #1041 will need it |
| [#1311](https://github.com/kalharbi11/wirescape-lab/issues/1311) | RB-10a `modules` section | Owner Board | merged `a7be9d4` (#1316) |
| [#1310](https://github.com/kalharbi11/wirescape-lab/issues/1310) | US-1 usage_study.py (0036) | usage study | merged `6bec5f5` (#1318) |
| [#1313](https://github.com/kalharbi11/wirescape-lab/issues/1313) US-2, [#1312](https://github.com/kalharbi11/wirescape-lab/issues/1312) US-3 | meter fit and facts; monitoring fixes | after the trial | merged `265cd91` (#1345), `f4f28b6` (#1344) |

Held (A233): RB-8, RB-9a, RB-9b, RB-10b need D2 design rows (changelog location, `registry.json` schema and drift targets, `milestones` item fields, a Headless section name) before filing. M6-2 is filed when #976 merges. Runner `cloud`/`local`/`windows` tasks stay blocked (Q6): #1272 (S5 #1086 and S6 #1087 were built in an owner-started session on 2026-12-04). **2026-12-05 (A253):** S1e #1419 merged, so #1272 goes to the label-triggered cloud Architect (`needs/cloud-architect`, A239).


## Mixing set (owner 2026-12-05, A260, [0038](../../proposals/0038-mixing-set.md))
MIX-0 registers all nine modules. After it merges, MIX-1 to MIX-9 run in parallel, each in its own folder.
Filed in order; the board has the live state.
| Order | Task | What | Tier | Merge | Depends |
|---|---|---|---|---|---|
| 100 | [#1498](https://github.com/kalharbi11/wirescape-lab/issues/1498) MAIN-PIN (A264(1)) | Add the nine mixing IDs to the folder-order pin in `test_ui_catalogue.py`; `main` was red since #1483 met #1484. Merged (#1500, `d09ad4d`) | light | lead | — |
| 600 | [#1456](https://github.com/kalharbi11/wirescape-lab/issues/1456) TICK-EV | Tick red checks count only the head's own runs (A254) | standard | architect | — |
| 610 | [#1457](https://github.com/kalharbi11/wirescape-lab/issues/1457) GUIDE-FIX | MODULE_BUILD_GUIDE: folder catalogue steps, the lab-native exception | light | lead | — |
| 90 | M1-STUB (A268) | `bench/m1/paired.py`: declared entries with `"basis": "stub"` do not count toward the cap of 3 (at most 9, expiry ≤ 14 days); the Architect then declares MIX-5 to MIX-9 at once. Merged (#1508, `d92cafe`) | light | architect | — |
| 620 | [#1459](https://github.com/kalharbi11/wirescape-lab/issues/1459) MIX-0 | Scaffold and register the nine modules | standard | architect | — |
| 630–710 | MIX-1 to MIX-9: [#1460](https://github.com/kalharbi11/wirescape-lab/issues/1460) to [#1468](https://github.com/kalharbi11/wirescape-lab/issues/1468) | EQ, compressor, limiter, gate, saturator, stereo tool, envelope follower, mix filter, transient shaper (`review: design`). Merged: MIX-1 to MIX-7 and MIX-9. M1 declared: MIX-8 (A271, stub, provisional 600) | per 0038 §4 | lead | #1459 |
| 720 | [#1469](https://github.com/kalharbi11/wirescape-lab/issues/1469) MIX-DEMO | Mix bus example patch through all nine (`review: design`). A271: may build now; merges after MIX-8. MIX-8 merged (#1496). PR #1512 red on `golden_render_hashes`; A272: fixer round 2 dispatched. Lead 2026-12-05 18:25Z: attempts reset, re-tiered standard, golden must_pass and stereo clause added | standard | lead | MIX-1 to MIX-9 |
| 725 | MIX-DEMO-T (SR21(b) split from #1469) | `qt_free_patch_coverage_tests` loads and renders Mixing_Bus_Demo (finite, non-silent, peak < 1.0 on both buses) | light | lead | #1469 |

## Logic set (0039 lane M, row M1; design [0039 §8.1](../../proposals/0039-preapproved-backlog-and-lanes.md), A274)
LOGIC-0 registers all six modules. After it merges, LOGIC-1 to LOGIC-6 run in parallel, each in its own folder.
**Filing check and M1 (A277, 0040 §3 step 1):** each LOGIC-1 to LOGIC-6 PR replaces a LOGIC-0 stub, so its
`module/essentials.<id>/*` M1 rows go red against the stub; that is expected and is no fixer's work. Once all six
PRs have an M1 number, one Architect run declares all six (A268 `basis: stub`, 1.3 × measured, rounded up to
50) in one docs PR. Native builders get `build/deps-cache` (A276), so no `inputs: wirescape-test` stopgap is
needed. Overturned if a graph or fixed row is red on a LOGIC PR.
| Order | Task | What | Tier | Merge | Depends |
|---|---|---|---|---|---|
| 1200 | LOGIC-0 #1531 / PR #1533 (filed by the Architect, A274) | Scaffold and register compare, logic, min_max, arithmetic, sample_hold, ab_switch | standard | architect | — |
| 1201–1206 | LOGIC-1 to LOGIC-6: #1540–#1544 **done** (PRs #1549, #1553, #1551, #1550, #1555 merged 2026-12-07, A284); LOGIC-6 #1545 **done** (PR #1552 merged at `8240ddc` as `dbe7f38`, 2026-12-07) | One module's `core.h`/`dsp.h` DSP, tests, README, DESIGN, demo, per 0039 §8.1 | light: logic, min_max, arithmetic; standard: compare, sample_hold, ab_switch | lead | LOGIC-0 |

**Queue state, 2026-12-05 ~22:15Z (Architect, cloud session):**
- W1 QFILL #1518 merged (PR #1548, `cc64e6b`). The stale `queue_exhausted` flag was cleared on the board on 2026-12-07 (A284).
- E1 R1-design is filed as design row #1546 (F5 #1525 merged).
- The M1 design row #1528 is done (0039 §8.1).
- S1 P1-rest waits for an Architect note: A123 freezes the stock panels, and lane M owns `modules/*/panel.json`.
- F7, I3 and I4 need the cloud or Windows and stay unfiled until a venue is up.

## Engine lane E: `wire/rt` (0039 lane E, M10 R1; design [0039 §8.2](../../proposals/0039-preapproved-backlog-and-lanes.md), A282)
E1 design row #1546 is done. The Lead files E2a–E2d as one chain: E2a `status/ready`, the others
`status/queued`, each `depends:` on the row before it. All four share `engine/render.cpp`, so they never run in
parallel (A277 check, written in §8.2). Each must pass Golden patch renders (three platforms) and M1 paired
(graph and fixed rows within +1 %) at its exact head. No A237 declaration exists for these rows.
| Order | Task | What | Tier | Merge | Depends |
|---|---|---|---|---|---|
| 1001a | E2a rt core #1557 (`status/ready`, filed 2026-12-07) | rt `ramp.h`, `taper.h`, `amount.h`, `gain.h`; frozen reference; `abi2_rt_tests`, `abi2_rt_standalone`; delete `linear_ramp.h` | heavy | architect | — (E1 done) |
| 1001b | E2b parameter path #1558 (`status/queued`) | `Parameter` on rt; `parameter.h`; `to_normal` calls | heavy | architect | E2a |
| 1001c | E2c modulation and edge state #1559 (`status/queued`) | `modulation.h`; `ModAmount`/`EdgeGain` from rt | heavy | architect | E2b |
| 1001d | E2d ports, poly, delay, buses #1560 (`status/queued`) | `signal.h`, `delay.h`; `gather_inputs`, feedback, buses | heavy | architect | E2c |

## Not filed yet (the Architect files these in order, while fewer than 18 tasks (`queue_low`, A162) are ready or queued)

**Backlog (A273, owner 2026-12-05):** the pre-approved backlog is [0039](../../proposals/0039-preapproved-backlog-and-lanes.md) §4, in lanes W, F, I, E, S, M and H (SR27). The Lead files from it, two tasks ahead per lane. The rows below are history and the items 0039 does not cover.
**Lead, 2026-12-05 ~21:20Z (0039 §4 check):** some rows are already done. I1 is #884 and I2 is #1003 (T-SHARED Pi and Windows halves). F6 is #1004 (`bench/panel_frames/`, `facts/app/panel_frames.md`). The Lead does not file them again. S1 P1-rest moves the stock panels out of `apps/studio/public/panels/`, but those are frozen by A123 (`tools/gen_ui_catalogue.py:71`). It also writes `modules/*/panel.json`, which is lane M's path. So S1 waits for an Architect note. F7 needs a cloud run, and I3 and I4 need the cloud or Windows (Codex offline). Filed: the M1 LOGIC-design issue (`needs/architect`).

| Item | Why it waits |
|---|---|
| M3 and M4 promotions (0028 P4–P7) | P1–P4b merged (#1114, #1269, #1319, #1325, #1354). **A249 (2026-12-04):** P5 LFO #1042 waits for wirescape-test #106 (A248), so it is skipped (0028 W1): flag batch A (P6) goes next, then P7; P5 rejoins when #106 merges. P6 is filed by the Architect after two path-disjoint tasks merge: **P8b** (dry runs for batches A and B, facts) and **PROMO-MIG** (the first M6-2 tooling task: `promote.py` does the A125 frozen-stock migration that ADSR and LFO did by hand). Path overlap (SR16) still serialises catalogue PRs. **P8b merged (#1408, `facts/modules/promote_dryrun_batches.md`, Architect session 2026-12-04):** batch A is flag-only in code, so A249 stands and **P6 is filed as #1414** (PROMO-MIG #1407 merged): `module.cpp` is identical for all eight, `dsp.h` differs only by the MODULATABLE flag (quantizer also has its stale flag comment), and the lab has no file or line wirescape-test lacks; promotion adds wirescape-test's tests, docs, `presentation.json`, demos and groove's `CMakeLists.txt`. **Held for P7 (batch B), ruled when P7 is filed:** spectral's test target links `wirescape_engine2` (lab: `wirescape_sdk2`) and its `kStep` to `kStepMod` change is the flag inside a constant; chaos_lite has a lab-only `presets.json` that a byte copy would drop. **P6 PR #1417 (A251, 2026-12-04):** fix rounds used up with four red checks; ruled (descriptions follow READMEs, S0 flips plus `Native` categories accepted with a provenance bullet, quantizer test selector grant, cards declared per flipped module). CARD-3 merged (#1425); **A253 (2026-12-05):** the six cards are declared in `stock-card-changes.json` and attempts on #1414 are reset in the same run for one fixer packet (reviewer items 1–3, 5 of 22:43Z). SIDECAR-CAT filed for the `Native` fallback. **A252 (design review #1423):** integer stepped controls stay knobs; unlabelled 0/1 parameters become toggles by a general Studio rule (BIN-TOGGLE, after P6). **A255 (2026-12-05):** BIN-TOGGLE PR #1433 waits for CARD-4 (cards declarable on a Studio-source change; five cards declared, task 1427) and MP-NODE (must-pass job installs Node deps). **A256 (2026-12-05):** MP-NODE PR #1440 approved at `e3f1b7b` after a subagent SR11 review; #1433 merges `main` once it lands. **Approved 2026-12-05** at `2866f99` (fixer packet done, verdict green, reviewer/claude ok): merges by Tick; P7 (batch B) is next. **P6 merged** (#1417, `60f5642`). **A257 (2026-12-05, full review): P7 filed** (four modules: delay, reverb, quad_vca, spectral; A251 packet granted up front) and **P7b filed blocked** (chaos_lite, until wirescape-test carries the lab's `presets.json`; the next Architect run posts the Cloud ask on P7b and adds `needs/cloud-architect`). **A258 (2026-12-05):** #1433 BIN-TOGGLE approved at `16ffe0a`. P7 is PR #1453, and the Architect declares its cards (A257(4) amended): `fx.delay`, `essentials.quad_vca` and `sound.spectral` now; `fx.reverb` replaces the task-1427 entries once #1433 merges. The verify substitute (`diff -r` against wirescape-test `d443a88`) is accepted. **A259 (2026-12-05):** #1433 merged; the task-1427 card entries are removed and `fx.reverb` is declared for 1451. P7b had not been filed; it is filed now, blocked on #1451 and the wirescape-test presets PR (Cloud ask, `needs/cloud-architect`). **A262 (2026-12-05, full review):** P7 merged (#1453, `5156d20`); its four card entries leave `stock-card-changes.json` (one task left, 1042). **P7b was still not filed:** the apply step refuses `status/blocked` on `create_issue` (`architect_apply.py:272`), so the A257 and A259 attempts were skipped. Filed now with `needs/cloud-architect` and no status label (a later run sets `status/blocked`); LAB-BLOCKED lets `create_issue` take `status/blocked`. **M6-2 second pass:** P6 and P7 both edited `tools/mb1/manifest_descriptions.json` by hand (A251(1)); filed PROMO-A97 (`promote.py` rewrites the promoted folder's entry). S0 stays hand-made (I7; `promote.py` already lists its byte change). **A264 (2026-12-05): P7b #1472 released** (`status/queued`): the presets Cloud ask is done (wirescape-test `550c4f1`, sha256 matches; eight presets, not four), #1451 is closed, and the `essentials.chaos_lite` card is declared for task 1472. The promotion head is wirescape-test `550c4f1` or later. |
| Q-OBc per-case tests ([#790](https://github.com/kalharbi11/wirescape-lab/issues/790)), row 5 (Echo knob gestures) | **Built (2026-11-30, #1048 closed as stale):** A164 designed the trace and #989 merged it: CSV fixture `engine/tests/testdata/ob_c_echo_studio_trace.csv` (written by `apps/studio/tests/ob-c-a10-knob-cadence.spec.ts` when `WIRESCAPE_OB_C_STUDIO_TRACE_CSV` is set), CTest `ob_c_echo_gesture_tests`, row-4 detector port. **Counts measured 2026-12-01** (cloud run, Windows x64 at `982d9a6`): all eight gestures 0 click events, reference 0 (`facts/tests/ob_c_row5_echo_gestures.md`). Row 5 done |
| Fillers M12 P0, M10 S1/S5/S6 (Q3) | Parked (0028 §1). MM-f real rows filed as S-1 (GC-6) |
| Windows telemetry cadence flake [#775](https://github.com/kalharbi11/wirescape-lab/issues/775) (Q1) | Needs Windows timings: `runner: local` |
| libremidi pin under MSVC 19.52 [#734](https://github.com/kalharbi11/wirescape-lab/issues/734) (I1) | Needs the Architect's pin scope and `.github/` edits: an Architect cloud run |
| S3 "Lock structure" toggle, Player preview | Design row S-4 done ([0030](../../proposals/0030-lock-structure-player-preview.md), A168). **Builds S-6a/S-6b parked by the owner (2026-11-30)** until the owner raises it again |
| C1 scripts SC6 → SC7 (0028 C-2, C-3) | **Filed** (2026-12-01): C-2b #1043, SC5b #1044, SC7 #1045 behind SC5a #998 |
| Egress limit for the Architect model job, as in the builder (A155) | After the builder limit has held for a day of real builds |
| S1 plan-order numbers (M10 acceptance 1) | 2026-12-01 cloud run: `offline-facts.yml` gains a Linux x64 plan-order step (PR of this run); S1b [#1119](https://github.com/kalharbi11/wirescape-lab/issues/1119) merged `f1e6468` (three-platform collector). The probe itself does not compile at `main` (private `Engine::p_`): **S1c [#1122](https://github.com/kalharbi11/wirescape-lab/issues/1122) filed**. Then the Windows step (needs a VS developer prompt) in a cloud run. **2026-12-03:** S1c merged `3ecb983` as a source fix; MSVC, GCC 13 and a full link stay unverified (A223). S1d [#1272](https://github.com/kalharbi11/wirescape-lab/issues/1272) waits for an owner-started cloud session (Q6, A227) |
| S5, S6 (Daisy Seed and CLAP facts at pinned sources) | **Built** (2026-12-04, Architect session on the owner's laptop under EA-1): S5 #1086 merged as #1410 (libDaisy v9.0.0); its review fixes follow in #1413 because Tick merged by class before the fix round. S6 #1087 is PR #1411 (CLAP 1.2.10) |
| W6 A-1 M4 acceptance | **A199 (2026-12-02):** items 1–3 met on the `8703885` capture (facts PR #1151); "Known limit A2" rewritten in M4.md. **Item 4, the owner's Pi listening: deferred by the owner to the next Pi session (A217); blocks nothing.** #1036 closed |
| W6 A-2 M7 acceptance | 2026-12-01: `offline-facts` at `main` `982d9a6` (run 46740983793, all three runners green); Linux x64 pack in `facts/dsp/m7-after-982d9a6/`. **M7-A3 [#1124](https://github.com/kalharbi11/wirescape-lab/issues/1124) filed** (summary and changed-patch list, a tested generator; `depends:` dropped, A222; held until v3 activation, A221); then the Architect accepts on numbers |
| More disjoint product rows (#1088, owner: 8 builders; A218) | **Owner, 2026-12-02: no product task starts until v3 activation** (all re-blocked). **Exception (owner, 2026-12-02, A228):** Owner Board (RB) tasks run now in parallel with v3, see [OWNER_BOARD](OWNER_BOARD.md) "Tasks"; the RB rows join this file after #1163 merges (planner #1271 §5 point 6). After activation, the first release follows `V3_ACCEPTANCE.md` "First release" (8 slots, evaluate after 12 merges). Earlier in that run (#1259, A220): #1122, #1124, PROMO #975→#1042, and S5/S6 #1086/#1087 were released from the 2026-12-01 pause (`status/queued`). Nothing else can be filed without new design: Q-4 is headless-repo work (#939, #978), M6-2 runs after P3 #976, and M8-3 after M6-2. **M6-2 first pass (A249, 2026-12-04):** read from the repo record (rulings A237, A240, A248 and the Lead entries), as the PR handoffs could not be read from the hosted job. The hand step done twice is the frozen-stock migration, filed as PROMO-MIG. A cloud or networked run reads the five PR Findings sections (#1114, #1269, #1319, #1325, #1354) for anything else; M8-3 waits for that read **A262 (2026-12-05):** plan 0028 is done in the lab; every row left is parked by the owner (S-6 lock and preview, M12, V1) or waits for another repo (wirescape-test #106 for P5, chaos_lite presets for P7b, headless #939). Owner question filed (`needs/owner`): which parked track the lab opens next; `queue_exhausted` set until it is answered |
| W-7 | When the first real Claude limit is hit: copy its ledger line into `facts/` |
| `lab/verdict` as a required check | The owner's list (SR3), after it has reported on real PRs |

## Tracks (plan of [0026](../../proposals/0026-post-ob1-replan.md) §3; state as of 2026-11-28)
The table below is the plan the tasks above come from. Its bundle, claim and Model columns are history:
the task block and Tick replace them.

| Track / bundle | Tasks, in order | State / gate | Paths (summary) | Merge | Model |
|---|---|---|---|---|---|
| **S0** panel layout | **UI-1** [#784](https://github.com/kalharbi11/wirescape-lab/issues/784): promote the workshop panel overlay (LR-1; `wirescape-test` `tools/studio/lab.patch`) | UI-1 merged `40223e7` (#808). UI-1b [#817](https://github.com/kalharbi11/wirescape-lab/issues/817) **closed** by MM3b #824 (A134; A129 until 3 clean runs). **Track done.** Stock panels pixel-identical | `apps/studio/src/panels/**`, `canvas/ModuleCard.ts`, `styles/app.css`, `styles/controls.css`, `widgets/Slider.ts`, Studio tests | lead | Sonnet |
| **W1** `wirescape-test` pin | test PR #85 (merged `a55ce53`) → K [#78](https://github.com/kalharbi11/wirescape-test/issues/78) (pin at or after `027db95`) merged `0fca728` (test#88; `LAB_PIN` lab `1e2ea1d`) → P (automatic pin bump) **parked (A133)** | **Track done** except P. Runs in `wirescape-test` under that repo's AGENTS and TASKS rules. **Gates every promotion** | that repo only | that repo's rule: a second session reviews the exact head, then squash-merge | Sonnet |
| **S1** Studio mapping | MM2 [#785](https://github.com/kalharbi11/wirescape-lab/issues/785) Mappings panel → MM3a [#791](https://github.com/kalharbi11/wirescape-lab/issues/791) controller-stream client (no UI) → MM3b [#792](https://github.com/kalharbi11/wirescape-lab/issues/792) map mode ∥ MM2-u [#826](https://github.com/kalharbi11/wirescape-lab/issues/826) (Macro page undo, I7; A132; Sonnet, lead) | MM2 `1dbac29`, MM3a `dee710c`, MM3b `3b993ae` (#824) merged. **MM2-u #826 released** (wake 4); it also adds an undo assertion for the hidden-second-OSC-In learn | `apps/studio/src/**` mapping and learn files, Studio tests | MM2, MM3a: lead · MM3b: **Claude contract review** | Opus (MM3b); Sonnet may take MM2 |
| **S2** Studio small | OB-h2 [#793](https://github.com/kalharbi11/wirescape-lab/issues/793) Studio Host field → Macro UI leftovers → RL [#794](https://github.com/kalharbi11/wirescape-lab/issues/794) "Reload engine" | Filed (run 63; Macro UI leftovers is filed after MM2 merges, if 0024 §3 leaves anything); after S1's first merge | `OscOutEditor.ts`, Studio, `apps/desktop/` (RL) | lead | Sonnet |
| **S3** | "Lock structure" toggle → Player preview | **Design row first** (Architect). Do not claim | — | — | — |
| **T1** transport | ~~TR1h [#740](https://github.com/kalharbi11/wirescape-lab/issues/740)~~ merged `4fcb56e` (#807) → ~~TR3 [#741](https://github.com/kalharbi11/wirescape-lab/issues/741)~~ merged `00c8d8a` (#814) | **Track done.** Decision 8's Groove half moved to T2 as TR3b (A127) | `host/sidecar/session.cpp`, protocol, spec, schema, fixtures, `engine/control/app_engine.*`, Studio status bar | lead, M3 | Opus (TR1h); Sonnet (TR3) |
| **T2** Groove | [#771](https://github.com/kalharbi11/wirescape-lab/issues/771) part 1 (Studio stop lag) ∥ Groove fold [#816](https://github.com/kalharbi11/wirescape-lab/issues/816) → TR3b [#818](https://github.com/kalharbi11/wirescape-lab/issues/818) (Groove `tempo_source: host` default) → #771 parts 2–3 | Fold merged `80ff47d` (#823). Part 1 in PR #828; A130: they may run at the same time (disjoint paths; two slots). TR3b after part 1. Parts 2–3 need the design note, and go to `wirescape-test` if they fit the module folder | Studio Groove panel; `host/sidecar/session.cpp`, `host/document/groove_data_migration.h`, `runtime_module_config.h` | lead; the fold: **Claude contract review** | Sonnet (part 1); Opus (fold) |
| **M1** module intake | PRES [#786](https://github.com/kalharbi11/wirescape-lab/issues/786) (per-module `presentation.json` and `panel.json`; `tools/promote.py`; `tools/module/matrix.py`) → PROMO Macro [#795](https://github.com/kalharbi11/wirescape-lab/issues/795) → PROMO GUTTR [#772](https://github.com/kalharbi11/wirescape-lab/issues/772) (re-scoped to a promotion) | PRES merged `bd95437` (#812; A125, A126). PROMO Macro #795 **merged** `9595c93` (#832; A135, A136, A137). PROMO GUTTR #772 **merged** `13bacc3` (#846; A140). Promotions need the `wirescape-test` pin at or after `027db95`; GUTTR also needs UI-1. Promotion gate: M3 r2.4 (0026 §13.2, A124) | `tools/gen_ui_catalogue.py`, `tools/`; `modules/<name>/**`, generated catalogue files | PRES: **Claude contract review** · promotions: **Architect review** (one review may cover the bundle) | Opus (PRES); Sonnet (promotions) |
| **M2** | PROMO Random [#844](https://github.com/kalharbi11/wirescape-lab/issues/844) → Clock Div/Mult → Rhythm Lanes | After M1: #844 filed, held until GUTTR #772 merges (one promotion in flight) | as M1 | Architect review | Sonnet |
| **M3** | PROMO Function Envelope, ADSR → LFO | After M2 | as M1 | Architect review | Sonnet |
| **M4** | Flag-only batches A (eight modules) and B (five), one PR per batch (0026 R8) | After M3 | as M1 | Architect review | Sonnet |
| **Q2** OSC drops | OB-g7 L0 `config-edits` `dropped` rises: fact row [#787](https://github.com/kalharbi11/wirescape-lab/issues/787) (merged `977c706`) → Q2-b replaced/kept attribution [#810](https://github.com/kalharbi11/wirescape-lab/issues/810) → Q2-c post-edit observation [#825](https://github.com/kalharbi11/wirescape-lab/issues/825) (A131; Sonnet, lead) → spec line Q2-s [#841](https://github.com/kalharbi11/wirescape-lab/issues/841) (A138; released) ∥ gate-edge defect Q2-e [#842](https://github.com/kalharbi11/wirescape-lab/issues/842) (released; Opus) → `P1-h-osc` [#796](https://github.com/kalharbi11/wirescape-lab/issues/796) | Q2-b merged `18c58e4` (#820). **Q2-c released** (A131): measurement only, verdict unchanged; its decision rule picks fix vs spec line. TR1h has merged, so the fix path into `session.cpp` is open | `bench/io/`, `facts/`; then `host/net/**`, `engine/control/osc_host.*` and tests | fact row: lead · fix: **Claude contract review** | Sonnet (fact row); Opus (fix) |
| **Q1** timing flakes | X3 [#776](https://github.com/kalharbi11/wirescape-lab/issues/776) → [#775](https://github.com/kalharbi11/wirescape-lab/issues/775) → one conclusion | **Released.** Facts first; no harness change without a ruling; never a wider tolerance | `facts/tests/` | lead | Sonnet |
| **Q3** | X2 [#760](https://github.com/kalharbi11/wirescape-lab/issues/760) → Q-OBc [#790](https://github.com/kalharbi11/wirescape-lab/issues/790) (five OB-c oracles, from #223) → MM-f numbers with the real Macro → fillers (M12 P0, M10 S1/S5/S6) | X2 **released**. MM-f after PROMO Macro | `engine/tests/module_cpu_probe.cpp`; new `facts/` files | lead | Sonnet |
| **I1** setup | T-SHARED [#767](https://github.com/kalharbi11/wirescape-lab/issues/767) Pi PR → Windows PR → [#734](https://github.com/kalharbi11/wirescape-lab/issues/734) | #767 **released**. #734 needs the Architect's pin scope | `tools/pi/`, `tools/windows/`, dependency pins | lead | Sonnet |
| **F** fillers | ~~DR-art [#819](https://github.com/kalharbi11/wirescape-lab/issues/819)~~ merged `05c94cd` (#836) → PROMO-h [#843](https://github.com/kalharbi11/wirescape-lab/issues/843) (A137: bench tests read `module_sets.json`; S0_PROVENANCE line) | PROMO-h **released** (wake 6; lead, Sonnet). Any free slot | `tools/ci/dev_run.py`, `.github/workflows/dev-run.yml`, `DEV_RUN.md` | lead | Sonnet |
| **C1** scripts | SC3 → SC6 (link and "Sync now") → SC7 | Gate: headless H-10 merged. To file | `apps/desktop/scripting/`, `main.ts`, `preload.ts`, Studio OSC In editor | lead | Sonnet; Opus for SC6 |


**Cross-track rules (complete list, 0026 §3.7).**
1. Shared Studio files (`canvas/ModuleCard.ts`, `styles/app.css`, `App.ts`, `EngineClient.ts`, `RealEngine.ts`, `FakeEngine.ts`,
   `tests/mock-bridge/bridge.ts`, `apps/desktop/main.ts`): each PR adds its own small hunk; the second to
   merge rebases (SR21).
2. While TR1h is open, T owns `host/sidecar/session.cpp` and `engine/control/app_engine.*`; Q owns
   `host/net/**` and `engine/control/osc_host.*`.
3. PROMO Macro releases MM2's `RealEngine` follow-up and MM-f's real rows. Nothing else in S waits for it.
4. Track C waits for headless H-10.
5. A PR that changes a module's parameters or the S0 catalogue takes track M's intake slot for its merge.
   Until PRES merges, one intake PR is open at a time; after it, intake PRs may be open in parallel and
   merge serially.

**Who decides (0026 §15).** Technical questions: the Planner and the Architect, without asking the owner.
User-facing ones carry a label. `owner-decides`: a design row first, nothing built until the owner
answers (S3; #771 parts 2–3). `owner-reviews`: build and merge, attach screenshots or a WAV link, and add
the PR to the board's "Owner review" list (MM2, MM3b, TR3, #771 part 1, S2, UI-1 with GUTTR's panel, SC6,
SC7, each promoted module).

**Module work starts in `wirescape-test`** when it fits one `modules/<name>/` folder (0026 §13.1).
**Experiments** (UI flexibility, Daisy build, patch compiler) run there too, as bounded bundles XU1, XD1,
XP1 and XC1 (0026 §14). They never gate a lab track.


**Done:** U (`3d3db7a`), R (`bbe07ff`, `74f4a3a`), N (`137e0b0`), SC1 (`23f3fe2`), SC4 (`99f7c7f`), MB2 (`027db95`), V (`b5cc475`, `1e2ea1d`), W P1-h audio half (`e8a1ffc`), M SDK-1 (`869e088`), B MB3 (`6d50a9f`), S SC2 (`044490c`), X1 (`8566fdf`).


Signed: claude-architect, 2026-11-28
