<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-g7 L0 config-edits OSC drops: attribution (Q2, #787)

Neutral facts. No fix proposal.

- **Commit:** `e36f437ad34c448b4986c4d1eaf408df37389bc7` (PR #805 head; only `bench/io/` differs from main for this run).
- **Workflow run:** [46156203918](https://github.com/kalharbi11/wirescape-lab/actions/runs/46156203918), 2026-11-28, hosted `ubuntu-24.04` (Linux 7.0.0-1020-azure x86_64) and `windows-2022`. Devices off, localhost only, L0 (60 s tier).
- **Raw reports** (artifacts, expire 2026-12-12; `report.json`/`report.md` inside):
  [osc-heavy config-edits](https://github.com/kalharbi11/wirescape-lab/actions/runs/46156203918/job/141013304512) (artifact `ob-g7-pr-osc-heavy-config-edits-46156203918-1`),
  [mixed config-edits](https://github.com/kalharbi11/wirescape-lab/actions/runs/46156203918/job/141013304483) (`ob-g7-pr-mixed-config-edits-…`),
  control `ob-g7-pr-osc-heavy-still-…` and `ob-g7-pr-mixed-still-…`, Windows `ob-g7-pr-windows-osc-heavy-still-…`.

## The four columns

| Run (Linux unless noted) | Result | Route(s) | dropped | budget | enqueue | unattributed | sent (per route) | received (all, echo/edge) |
|---|---|---|---|---|---|---|---|---|
| osc-heavy / config-edits | failed `counter_rise: osc.routes.10.dropped: 0 -> 24`, run stopped at 30.2 s | 10–17 (each) | 24 | 0 | 24 | 0 | 48,224 each; route 1: 906 | 910 |
| osc-heavy / config-edits | same run, route 1 (`/io/seq`, `/io/gate`) | 1 | 0 | 0 | 0 | 0 | 906 | |
| mixed / config-edits | xpass (`A2_unexpected_pass`), 60.1 s, 1 edit | all | 0 | 0 | 0 | 0 | 96,000 each (10–17); route 1: 1,800 | 1,804 |
| osc-heavy / still (control) | passed, 60.1 s | all | 0 | 0 | 0 | 0 | 96,000 each; route 1: 1,800 | 1,802 |
| mixed / still (control) | passed, 60.1 s | all | 0 | 0 | 0 | 0 | same | 1,802 |
| **Windows** osc-heavy / still | failed `counter_rise: osc.routes.17.dropped: 0 -> 1`, 0.406 s | 17 | 1 | 0 | 1 | 0 | 432 each; route 1: 9 | 11 |

Per-route "sent" counts sends to each OSC In module's port 9000 (module 1: sentinel `/io/seq`, `/io/gate`; modules 10–17: `/io/load/NN`). "Received" is the echo/edge count at the harness, not per route.

## Timing against the edit window (osc-heavy / config-edits, Linux)

- One `loadGraph` (edit 1) at about 30 s. All eight routes (10–17) rose 0 → 24 in the **same status sample**, **101.9 ms after the `loadGraph` response** (window `after`, edit 1). Event time is the first status sample that showed the rise, so it is an upper bound at the status cadence; the drops happened between the edit start and that sample.
- The listener on port 9000 reports `enqueue_dropped = 192` = 8 × 24 and `budget_dropped = 0`.
- No drop was observed on route 1, and none before the edit.
- The run stopped on the first counter rise (`counter_rise`), so nothing after about 30.3 s was observed.
- mixed / config-edits had the same edit at about 30 s and **no** drops in the same hosted run: the rise is not reproduced on every run.

## Control and one unrelated sample

- Both `still` controls at the same SHA: zero drops on every route over 60 s.
- Windows osc-heavy / still dropped 1 message on route 17 (enqueue) 0.4 s after start, with **no edit window** (`window: none`). This is a still-profile enqueue drop at startup, not an edit drop.

## Replaced or kept instance

**Not observed.** The sidecar `loadGraph` response (`ok: true`) and the status the soak reads carry no field saying whether the target node's instance was replaced or kept. The soak sends the identical graph each time, so module ids are unchanged across the edit. This row does not claim replaced or kept, and so does not claim a link between replacement and the drops.

## What the data does and does not show

- In this run, drops were all `enqueue_dropped`, none budget, none unattributed, on eight routes at once, right after a `loadGraph`.
- It does not show which instances the `loadGraph` replaced, and one 60 s window had only one edit. The §9 decision (drops only for replaced instances inside a commit window and none for kept ones) is therefore **not answerable** from this run: that needs an engine-side field for instance replacement.
- Hosted-runner timings are diagnostics (AGENTS).

Signed: claude-builder3, 2026-11-28
