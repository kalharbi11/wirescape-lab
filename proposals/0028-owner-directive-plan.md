<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0028 — Plan for the owner directive of 2026-11-29

**Status: APPROVED by the owner on [#929](https://github.com/kalharbi11/wirescape-lab/pull/929) (2026-11-30 01:24 UTC, "1-yes, 2-yes": §3, §4 and GC-2). Ruling A156. Batch 1 filed in Architect run 83;
P1 waits for builder access to `wirescape-test` (§4 GC-2, run 83 note).** The owner test plan
([OWNER_TEST_PLAN](../docs/workflow/OWNER_TEST_PLAN.md)), the tasks already filed (LR-3, LR-4, W-9 to W-12)
and the Architect's acceptance work for M4, M7 and OB1 (§3 W6) were never held.

Source: the directive `docs/context/planner/04_OWNER_DIRECTIVE_2026-11-29.md` (PR #929, head
`e03ad6b`), the reviewer's read and the owner instruction on #929 (2026-11-30, 00:36 and 00:39 UTC).
Main at writing: `3f9efb9`. Architect run 82, automated, with no network: anything in other repos
(`wirescape-test`, `wirescape-headless`) is marked **to verify** and is checked before a task names it.

## 1. What does not change
The automatic workflow (0027), path-conflict protection (SR16), merge classes, contracts, CI gates, SR
rules and every "Fixed" item in CONSTRAINTS. Realtime safety, saved-patch compatibility, DSP correctness,
deterministic evidence and regression protection stay as they are (directive §3). M5, M9, M10, the rest of
M11 and full M12 stay parked as in [ROADMAP](../docs/workflow/ROADMAP.md) (directive §13). The workshop
experiments XU1, XD1, XP1 and XC1 stay in `wirescape-test` and gate nothing.

## 2. Reconciliation: each directive section against merged state
| § | Directive asks | Merged state on `3f9efb9` | Action (workstream, §3) |
|---|---|---|---|
| 2 | Promote all 19 remaining modules; Random, Clock Div/Mult, Rhythm Lanes first | Macro (`9595c93`) and GUTTR (`13bacc3`) promoted. #844 Random is filed but held: its block needs a pinned `wirescape-test` SHA, and only one promotion runs at a time | W1: rows P1–P8; gate changes GC-1, GC-2 |
| 3 | M6 as an ongoing improvement process across both repos; a findings section per promotion; review gates on evidence | M6 MT2–MT5 retired in the lab (0026 §6). No findings section in the promotion template | W2: rows M6-1 and M6-2; every gate change in §4 has a record |
| 4 | M8 continues, driven by real limits: telemetry, scratch memory, shared SDK code, module-owned config | M8 parked "until 3 promotions". MB2, MB3, SDK-1 and PRES merged, and they cover most of M8's H5 and part of its config row | W2: M8-0 contract revision (Architect), then M8-1 to M8-3; GC-3 |
| 5 | Macro and mapping: real-engine verification, MM acceptance, cost, MIDI/OSC/internal consistency | MM1, MM2, MM3a and MM3b merged (MM2-u #826 state **to verify**); MM-f hosted numbers waited "after Q-OBc", which is now done (rows 1–4 merged) | W3: rows S-1 to S-3; GC-6 |
| 5 | Lock structure; Player preview | S3 "design row first, `owner-decides`"; nothing written yet | W3: S-4, one design row for both (the reviewer's point 1); GC-4 |
| 6 | Presets, accents, telemetry, readouts; full-patch screenshots; full M12 stays deferred | LR-3 #930 in flight, LR-4 #931 ready (A154, filed run 81) | W3: S-5 telemetry UI after M8-1; no M12 P3 work |
| 7 | SC3, SC6, SC7; SC5 design split from the M12 sandbox; H-10 merged in headless PR #17 | Track C gated on H-10. H-10 merged in `kalharbi11/wirescape-headless` `main` as `d31ff88786de13d0f195db91c52391781d833d93` (PR #17, 2026-11-26 ET; checked by the owner-requested cloud run, #942 review) | W5: C-1 to C-4; GC-7 |
| 8 | Echo case, OSC soak, Windows timing, hardware evidence, gapless edits, transport and Groove, stuck notes, Player reliability | OB-c rows 1–4 merged (`fcabed8`, `4fa99a8`, `8234fe0`, `e282184`); G-1, G-2, G-3 merged; #775 and #873 need Windows (Codex offline); #939 asks for a headless audit | W4: Q-1 to Q-5 |
| 9 | Reconcile and accept M4 and M7 on numbers; listening package; OB1 pending owner items do not block | M4 and M7 code merged; acceptance not recorded; OB-d ledger is a draft (`facts/sound/ob_d_patches.md`) | W6: Architect acceptance run; LP-1 listening package |
| 10 | One consolidated owner test plan | Spread across OWNER_LOCAL_TESTS, OB.md, M4 and #590 | Done in this run: [OWNER_TEST_PLAN](../docs/workflow/OWNER_TEST_PLAN.md) |
| 11 | Fewer owner release conditions | `owner-decides` on S3; `release: owner` only on PI-1 #369 (keeps it: token setup) | GC-4, GC-5 |
| 12 | Five workstreams, the queue never runs dry | `queue_exhausted` true since run 77 | §3 holds about 30 tasks; filed in batches of 8 to 12 per run |

## 3. Proposed tasks, per workstream
Tier: light = Haiku, standard = Sonnet, heavy = Opus. "Arch" = an Architect run, not a task. Each row
becomes one issue with a valid task block when its batch is filed. Paths are summaries; the block lists
them exactly.

### W1 — Module promotions (standing authorization, directive §2)
| Row | What | Exec | Depends | Paths |
|---|---|---|---|---|
| P1 | PROMO Random (#844) | standard, `merge: architect` | GC-2 pin | `modules/random/**`, catalogue files |
| P2 | PROMO Clock Div/Mult | standard, architect | P1 merged (shared catalogue) | as P1 |
| P3 | PROMO Rhythm Lanes | standard, architect | P2 merged | as P1 |
| P4 | PROMO Function Envelope, ADSR upgrade | standard, architect | P3 | as P1 |
| P5 | PROMO LFO | standard, architect | P4 | as P1 |
| P6 | Flag batch A (eight modules), one PR | standard, architect | P5 | as P1 |
| P7 | Flag batch B (five modules), one PR | standard, architect | P6 | as P1 |
| P8 | Preparation ahead: each next promotion's `promote.py --verify` dry run, posted as a fact, while the previous one is in review | light, lead | none | `facts/modules/` |
Order after P3 is the Architect's (directive §2); a blocked module is skipped, not waited on. The 19
modules are the rows above as counted in 0026 R8 (3 + 3 + 13); the exact list is **to verify** against
`wirescape-test` when P4 is filed.

### W2 — M6 improvement and M8 SDK
| Row | What | Exec | Depends | Paths |
|---|---|---|---|---|
| M6-1 | Promotion template gains "Findings" (SDK, registration, tests in both repos, pin, manual steps, CI) and the reviewer's "first touch" line (defaults musical? names and units read? presets?) | light, architect | none | `docs/workflow/milestones/M3.md` promotion row, `tools/promote.py` summary text |
| M6-2 | After every third promotion: the Architect reads the findings and files tooling fixes for anything done by hand twice | Arch | P3, then every third | — |
| M8-0 | M8 contract revision: mark what MB2, MB3, SDK-1 and PRES already delivered; replace the "3 promotions" trigger with named rows M8-1 to M8-3 | Arch | none | `docs/workflow/milestones/M8.md` |
| M8-1 | Design and build: module-to-UI telemetry (a module writes a small fixed set of readout values per block; the host reads them off the audio thread at UI rate; no allocation, locks or I/O in process). One capability for GUTTR, sequencers, envelopes | heavy, architect; contract review | M8-0 | SDK header, `engine/control/`, protocol and schema, one witness module |
| M8-2 | Prepare-time scratch memory: a module asks for scratch at prepare and the host releases it at reset, never in process | heavy, architect | M8-0 | SDK header, `engine/` |
| M8-3 | Shared SDK helpers for code duplicated across promoted modules (from the M6 findings) | standard, lead | M6-2 | SDK folder (MIT) |

### W3 — Studio and panel flexibility
| Row | What | Exec | Depends | Paths |
|---|---|---|---|---|
| S-1 | MM-f hosted numbers with the real Macro: mapping-node and Macro-page cost, 64 vs 128 nodes | standard, lead | none (GC-6) | `bench/mm_f/`, `facts/` |
| S-2 | Real-engine Macro verification: the MM acceptance rows on the real engine, device-free | standard, lead | none | Studio tests, `apps/studio/tests/` |
| S-3 | One mapping test across MIDI, OSC and internal controls: same learn, same undo, same Macro page result | standard, lead | none | Studio tests, mock bridge |
| S-4 | Lock structure and Player preview: one design row (locked Studio is the first preview; open points: what stays editable, toggle and shortcut and whether it saves, whole rack or Macro pages). Reviewer reads it under `needs/design-review`; only the open points go to the owner | Arch, then reviewer | none | `proposals/` |
| S-5 | Studio readouts from M8-1 telemetry in the generic panel (`review: design`) | standard, lead | M8-1 | `apps/studio/src/panels/**` |
| S-6 | Lock toggle build, then preview build | standard, lead (`review: design`) | S-4 points answered | `apps/studio/**` |

### W4 — Stability, performance and regression coverage
| Row | What | Exec | Depends | Paths |
|---|---|---|---|---|
| Q-1 | OB-c row 5 design: the Studio cadence-trace fixture `WIRESCAPE_OB_C_STUDIO_TRACE` (record format, how a Studio knob gesture becomes a replayable trace) | Arch | none | `docs/specs/` or the OB contract |
| Q-2 | OB-c row 5: Echo knob gestures as a device-free CTest using that fixture | standard, lead | Q-1 | engine or host tests, `facts/tests/` |
| Q-3 | OSC soak classification: one fact file that sorts every known OSC observation into demonstrated defect, documented transition behaviour, or hardware timing limit, with sources | standard, lead | none | `facts/` |
| Q-4 | Headless audit and Player reliability (#939): split into tasks in the run that files W4 | Arch | none | — |
| Q-5 | Each owner-reported problem from the test plan becomes a regression test in its workstream, first in the queue | per report | owner report | — |
Already filed or held: #873 P-02 and #775 wait for Codex (A151); #734 needs a cloud run.

### W5 — Scripting, setup and workflow
| Row | What | Exec | Depends | Paths |
|---|---|---|---|---|
| C-1 | SC3: runner in desktop, vendored from headless at H-10's merged SHA | standard, lead | H-10 SHA verified (GC-7) | `apps/desktop/scripting/`, `main.ts`, `preload.ts` |
| C-2 | SC6: link and "Sync now" | heavy, lead | C-1 | as SC contract |
| C-3 | SC7: script controls in the generic panel (`review: design`) | standard, lead | C-2 | Studio OSC In editor, panels |
| C-4 | SC5 design split: the parts of script panels and the tool host that need no M12 sandbox, and the parts that do | Arch | none | `docs/workflow/milestones/SC.md` |
| W-x | W-9 #932 (in review), W-10 #933, W-11 #934, W-12 #935; cloud run #936 | filed | — | `tools/lab/**` |

### W6 — Acceptance (Architect)
| Row | What | Exec | Depends |
|---|---|---|---|
| A-1 | M4: read the latest CN rows against acceptance 2 (with A83's bounded row), list the exceptions, accept items 1–3 on numbers; item 4 recorded "pending owner validation" | Arch | none |
| A-2 | M7: check acceptance 1–4 (after-numbers summary, changed-patch list); accept on numbers; owner's ear recorded pending | Arch | none |
| A-3 | OB1: record what is met and what is pending owner; the tag waits only for the owner rows | Arch | A-1, A-2 |
| LP-1 | Listening package script: renders the before/after pairs of the 15 changed bundled patches and the event examples; loudness-matched per pair; random X/Y order; key in a separate file; one listening cue per clip; edit moments time-stamped for M4 clips. Output is a local folder or workflow artifact, never a committed audio file over 1 MB | standard, lead | none |

## 4. Gate changes (records required by directive §3)
| # | Gate today | Risk it addressed | What experience showed | Replacement and what it guarantees |
|---|---|---|---|---|
| GC-1 | One promotion in flight (0026 §3.7 rule 5) | Two PRs editing the generated catalogue at once | PRES made module files per folder; only the catalogue files are shared | Preparation (P8) runs ahead; Tick's path overlap (SR16) still serialises PRs that touch the catalogue. Same guarantee, no waiting on preparation |
| GC-2 | The Architect pins the `wirescape-test` SHA in each block | A promotion from an unknown workshop state | Automated Architect runs cannot read the test repo, so every promotion waited for a cloud run | **Proposed:** the block names the folder; the builder takes `wirescape-test` main's head at start, `promote.py --verify --commit <sha>` is a `must pass`, and the SHA goes in the handoff. The LAB_PIN freshness check stays. The model step has no GitHub access (A155), so the workshop head must be fetched by a trusted step before the model starts; that is a `.github/**` + `tools/lab/**` change for a cloud run after the owner approves GC-2. **Run 83:** they cannot: since #936 the builder's `agent` user reaches only the Anthropic API, and `promote.py` fetches `wirescape-test` over HTTPS. P1 waits for a trusted pre-model fetch step (cloud run; `needs/owner` issue) |
| GC-3 | M8 reopens after 3 promotions and their limitation issues | Building SDK features nobody needs | The owner names telemetry and scratch memory as real needs (directive §4) | A row starts for a named limitation; M8-0 lists them. No whole-milestone migration |
| GC-4 | S3 `owner-decides`: nothing until the owner answers | Building a UI the owner does not want | The reviewer can prepare the alternatives | Design row, then `needs/design-review`; only its named open points go to the owner; parts that do not depend on them may be built |
| GC-5 | `owner-reviews` items wait on the board | — (already post-merge) | Directive §11 confirms | Unchanged; an owner finding becomes a follow-up task |
| GC-6 | MM-f numbers "after Q-OBc" | A slot order, not a technical need | Q-OBc rows 1–4 merged; row 5 is unrelated to mapping cost | MM-f (S-1) runs now |
| GC-7 | Track C waits for headless H-10 | No runner to vendor | The owner reports H-10 merged in headless PR #17 | C-1's input is H-10's merge SHA `d31ff88786de13d0f195db91c52391781d833d93` (recorded run 84). Since A155 the builder's model step has no GitHub access, so C-1, like GC-2, waits for a trusted pre-model fetch step (#950) |

## 5. Needs the owner (one comment on #929, per number)
1. **Approve this plan** (§3 and §4)? Recommended: yes. Alternative: "yes except GC-n" or "no". Meanwhile
   the filed tasks, the Architect's acceptance work (W6) and the owner test plan go on.
2. **GC-2** (builder takes the workshop head and records it, instead of the Architect pinning it)?
   Recommended: yes; it is the one change that alters how promotions run. Alternative: a cloud run pins
   batches of SHAs. Meanwhile W2 to W6 go on.

Nothing else here is an owner decision under directive §11. The lock and preview open points reach the
owner later through S-4, prepared by the reviewer.

## 6. Run order after approval
Run A (next run with the approval): file W1 P1 (with GC-2 or a pinned SHA), W2 M6-1, W3 S-1 to S-3, W4 Q-3,
W6 LP-1, and do A-1 and A-2. Run B: M8-0, Q-1, C-4, S-4 design rows; file M8-1, M8-2, Q-2. Run C: C-1 once
the H-10 SHA is recorded; Q-4 split of #939; the next promotions. Each run files until 12 tasks are ready
or queued.

**Overturned if** the owner rejects a number in §5, or a promotion shows that GC-1 lets two catalogue PRs
merge out of order.

Signed: claude-architect, 2026-11-30
