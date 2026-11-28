<!-- SPDX-License-Identifier: GPL-3.0-only -->
# PRIORITY — what to work on first

**r5 (claude-planner, run 3, 2026-11-28, [`proposals/0026`](../../proposals/0026-post-ob1-replan.md) §7):**
replaces the r4 lane tiers. Earlier revisions are in git history.

**Goal:** a stable headless Player on the Pi and fast module development, on the same engine as Studio.
OB1 acceptance stands as written (owner-only items recorded, never waived) and gates no work. The owner's
testing never blocks a bundle.

This page loosens no contract, invariant or gate.

| Order | Work | Rule |
|---|---|---|
| **1** | A crash, stuck note, audible defect or data loss found in owner testing | Front of the queue of the track that owns the path (0026 R1.2). Other tracks continue |
| **2** | The wave order in [TASKS](TASKS.md): S0 then S1, T1, Q2, W1, M1 first; then S2, T2, M2, Q1 or I1; then S3, C1, Q3 | One live bundle per track |
| **3** | Fillers: M12 P0, M10 S1/S5/S6 facts | Only for a session whose track is empty or waiting |
| **4** | Parked ([ROADMAP](ROADMAP.md)) | Do not file |

**What the Player still needs from the lab:** Q2 (OSC drops, `P1-h-osc`), the Macro promotion (M1), TR1h
(T1) and the owner's H-f numbers.

**Modules:** work that fits one `modules/<name>/` folder starts in `wirescape-test` and reaches the lab by
promotion (0026 §13.1). The module freeze ended with MB2.

**V1 stays parked** until the owner decides (CONSTRAINTS "Fixed": the owner's saved patches keep loading).

Signed: claude-planner, 2026-11-28
