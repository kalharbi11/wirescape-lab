<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Milestone roadmap

Updated 2026-11-28 ET by Planner run 3 ([`proposals/0026`](../../proposals/0026-post-ob1-replan.md)); the order of 0023 §7 stands where 0026 does not change it.
This page shows order, state and the next gate. [TASKS](TASKS.md) shows bundles and claims.
[PRIORITY](PRIORITY.md) and the linked contracts control scope. Keep one row per item and cells under
40 words; deltas go in [CURRENT](CURRENT.md) (0023 W4).

**Destination (owner, 2026-11-26):** two products on one engine. **Studio** (Windows and Pi) is for
building; the **headless Player** (Pi) is for playing. Module development is fast. OB1 acceptance stands
as written, but it gates no new work.

## Done
| Item | State | Evidence |
|---|---|---|
| [M0](milestones/M0.md) measurement floor | Accepted (r3, stated exceptions) | contract header |
| [CI1](milestones/CI1.md) Lab CI; CI2; CI speed (0023 §1) | Accepted r4; merged | [#172](https://github.com/kalharbi11/wirescape-lab/issues/172), #393, #406 |
| [M2](milestones/M2.md) Studio edits and history | Accepted 2026-11-18 (A14) | E1b-r, PV1 |
| [OB0](milestones/OB.md) first Owner Build | Accepted 2026-11-20; tag `owner-build-0` → `a440d71` | #198 |
| [M1](milestones/M1.md) one engine | Accepted 2026-11-22 | S6 #295 `25b1a82` |
| [M3](milestones/M3.md) host split, MB1–MB3, CAT-1, SDK-1 | Accepted 2026-11-28 (run 60). TR1h, TR3 and RL continue as track rows | `027db95`, `869e088`, `6d50a9f` |
| OB-h1–h6 ([0022](../../proposals/0022-ob1.1-headless-readiness.md)) | Merged. Leftover: the Studio Host field (track S) | #634, #638, #677, #609, #606, #648 |
| Player gate P0, Studio restart policy (0023 R2.2, R2.5) | Merged | #627, #660, #624 |
| Player gate P1 (e), (e2), (f), (g), (h) audio half | Merged. Leftover: `P1-h-osc` (track Q); (i) is TR1h | #702, #708, #701, #753 |
| MM1; SC1, SC2, SC4 | Merged | #649, `23f3fe2`, `044490c`, `99f7c7f` |

## Owner items (never gate; [0026](../../proposals/0026-post-ob1-replan.md) R1)
| Item | State |
|---|---|
| [OB1](milestones/OB.md) gapless Owner Build | Code merged. Owner-only: OB-d listening list, the OB-a2 folder check, Pi 6a/6b. The Architect tags `owner-build-1` when reported |
| [M4](milestones/M4.md), [M7](milestones/M7.md) acceptance | Code merged. M4 item 4 and M7's OB-d are the owner's; the Architect reconciles and accepts with those recorded |
| Hardware numbers: MM-f Pi rows, H-f1–f3, GUTTR Pi benchmark | "unmeasured (owner)" rows; contracts accept without them |
| Pi bridge and soaks: PI-1 #369, A31, OB acceptance 7, Player soaks | Waits for the owner's token setup and the headless soak harness |

## Tracks ([0026](../../proposals/0026-post-ob1-replan.md) §3; bundles and gates in [TASKS](TASKS.md))
One live bundle per track. Tracks do not wait on each other, except by the five rules in 0026 §3.7.
| Track | Owns | Bundles in order | Completes |
|---|---|---|---|
| **S** Studio mapping | `apps/studio/src/**` mapping, learn and OSC editors | S0: UI-1 panel layout · S1: MM2 → MM3a → MM3b · S2: OB-h2 Host field, Macro UI, RL · S3: lock toggle, Player preview (design first) | [MM](milestones/MM.md) |
| **T** transport and Groove | `host/sidecar/session.cpp`, protocol, `engine/control/app_engine.*`, Groove, status bar | T1: TR1h #740 → TR3 #741 · T2: #771 part 1, `session.cpp` Groove fold, #771 parts 2–3 | M3 open rows; Gate P1 (i) |
| **M** module intake | `modules/**`, catalogue files, promotion tools | M1: PRES → PROMO Macro → PROMO GUTTR #772 · M2: Random, Clock Div/Mult, Rhythm Lanes · M3: envelopes, LFO · M4: flag batches A and B (21 modules wait at T1) | first promotions; unblocks MM2's `RealEngine` path, MM-f and #711 |
| **Q** robustness and facts | `host/net/**`, `engine/control/osc_host.*`, `bench/io/`, `facts/`, test harnesses | Q2: OB-g7 L0 OSC drops → `P1-h-osc` · Q1: X3 #776, #775 · Q3: X2 #760, MM-f numbers, fillers | Gate P1 (h); the Player's "zero OSC drops" |
| **I** setup | `tools/pi/`, `tools/windows/`, dependency pins | I1: T-SHARED #767 (Pi, then Windows) → #734 | disposable version folders |
| **C** scripts (opens when headless H-10 has merged) | `apps/desktop/scripting/`, script links | C1: SC3 → SC6 → SC7 · C2: SC5 design, then build | [SC](milestones/SC.md) |

**Other repos:** `wirescape-test` (modules; work that fits one module folder starts there, 0026 §13;
experiments XU1 UI flexibility, XD1 Daisy build, XP1 patch compiler, XC1 CLAP, 0026 §14) and
`wirescape-headless` (Player v1: gates PG1–PG10, [0025](../../proposals/0025-player-osc-scripts-tools.md) §2.10)
run from their own task pools.

## Open again (A273, 2026-12-05)
The owner's pre-approved backlog [0039](../../proposals/0039-preapproved-backlog-and-lanes.md) reopens the safe rows of M10 (R1, facts), M11 (K1, K2, K4, K5, K8, K9), M12 (P0–P3, developer mode) and SC5c/d in lanes, and holds the rest (0039 §6). Where a row below conflicts, 0039 wins.

## Parked or cut (0026 §6)
| Item | State | Reopens when |
|---|---|---|
| [M5](milestones/M5.md) PV2b–PV5 | Parked (PV2a done) | A breaking protocol change is needed |
| [M6](milestones/M6.md) MT2–MT5 | **Retired in the lab** | — (`wirescape-test` owns the harness) |
| [M8](milestones/M8.md) module format and SDK | r2 (M8-0, A161): need-driven; named rows M8-1 telemetry, M8-2 scratch memory, M8-3 shared helpers. H5 done by MB2 and MB3 | a row starts only for a named limitation (0028 GC-3) |
| [M9](milestones/M9.md) | Parked | After M8 |
| [M10](milestones/M10.md) build rows | Parked in the lab; prototyped as experiments XD1, XP1, XC1 in `wirescape-test`. Facts S1, S5, S6 are fillers | After M8, with the experiment findings |
| [M11](milestones/M11.md) | Parked, except C1's module half (#772) and K1 (to `wirescape-test`) | After M8 (host services) |
| [M12](milestones/M12.md) module panels | P1's core arrives through PRES and UI-1. The sandbox (P3) and custom panels stay parked. P0 facts are a filler | SC5's design needs the P3 sandbox |
| M3 V1 (native v1 removal) | Parked | The owner decides (saved patches keep loading) |
| M3 T1.5 residue sweep | Cut | — |

The lead updates this page when a gate, order or state changes.

Signed: claude-planner, 2026-11-28
