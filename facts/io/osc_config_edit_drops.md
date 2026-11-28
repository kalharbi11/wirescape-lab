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

## Replaced or kept instance: `applyGraph` variant (Q2-b, #810)

Neutral facts. No fix proposal. This section adds to the "Replaced or kept instance: Not observed" paragraph above.

- **Commit:** `14fb708478a75fe182baee190941f2ad63fb6d35` (PR #820 head; only `bench/io/` and the Linux L0 matrix line in `.github/workflows/ob-g7-hosted-soak.yml` differ from main).
- **Workflow run:** [46168056041](https://github.com/kalharbi11/wirescape-lab/actions/runs/46168056041), 2026-11-28, hosted `ubuntu-24.04`. Devices off, localhost only, L0 (60 s tier).
- **How read:** the soak now prints one `SUMMARY` line to stdout, and the figures below are copied from the job logs: `osc-heavy / config-edits-apply` job 141050025452, `mixed / config-edits-apply` job 141050025034, `mixed / config-edits` job 141050025266, `osc-heavy / config-edits` job 141050025478. (The report artifacts sit on a host this session's proxy does not allow.) `config-edits-apply` is the new `--edit-mode`: the edit is an `applyGraph` of the same graph. `config-edits` is the unchanged `loadGraph` edit.

### Per edit

| Run | Result | Edit | `result.path` | `result.replaced` | `unapplied` | elapsed | status observed after the edit | dropped (all routes) |
|---|---|---|---|---|---|---|---|---|
| osc-heavy / config-edits-apply | failed `unexpected_gate_edge` (detail `0`) | 1 (`applyGraph`) | `live` | `[2]` | 0 | 30.07 s | **none** (`post_edit_observed_ms: null`) | 0 on routes 1, 10–17; budget 0, enqueue 0 |
| mixed / config-edits-apply | failed `unexpected_gate_edge` (detail `0`) | 1 (`applyGraph`) | `live` | `[2]` | 0 | 30.07 s | **none** (`null`) | 0 on routes 1, 10–17; budget 0, enqueue 0 |
| osc-heavy / config-edits (loadGraph) | xpass (`A2_unexpected_pass`), 60.06 s | 1 (`loadGraph`, no `result.replaced` in the reply) | not reported | not reported | not reported | 60.06 s | 29,914 ms | 0 on routes 1, 10–17; budget 0, enqueue 0 |
| mixed / config-edits (loadGraph) | failed `counter_rise: osc.routes.15.dropped: 0 -> 5` | 1 (`loadGraph`, no `result.replaced` in the reply) | not reported | not reported | not reported | 30.15 s | 66.3 ms | route 15: 5 (enqueue 5, budget 0); routes 16, 17: 8 each (enqueue 8, budget 0); routes 1, 10–14: 0 |

Per-route "sent": route 1: 902–903 (stopped runs), 1,800 (60 s run); routes 10–17: 48,016 (apply runs), 48,160 (`mixed` loadGraph) and 96,000 (`osc-heavy` loadGraph) each.

### What the data does and does not show

- **Replaced IDs.** The one `applyGraph` edit replaced module 2 only, on the `live` path, in both profiles. Routes 10–17 (the OSC In modules, in the spec's terms instances that keep their ID, type and config) are not in `replaced`. The spec (`ENGINE_PROTOCOL.md`, `applyGraph`) says OSC Out is always replaced; this row does not identify what module 2 is.
- **Drops on routes 10–17 after the `loadGraph` edit** were all `enqueue_dropped` (none budget, none unattributed), in the same status sample: 66.3 ms after the edit in the `mixed` run of this head, and (earlier run 46167656751 at `0733c96`, same harness, `SUMMARY` read from its job logs) 46.2 ms on `mixed` and 102.0 ms on `osc-heavy`. This repeats the finding above.
- **Drops after the `applyGraph` edit: not observed.** Both apply runs stopped at 30.07 s on `unexpected_gate_edge`, before any status sample arrived after the edit. The 0 drops in those rows is the value at the last sample **before** the edit, so it is not evidence for or against drops on kept or replaced instances. The `loadGraph` drops appeared 46–102 ms after the edit (this head: 66.3 ms), so an observation window shorter than that cannot show them.
- **A second finding in the apply runs:** an unexpected gate edge (value 0) stopped both runs at the edit, with `replaced = [2]`. This row does not say whether the replacement of module 2 caused it.
- **Run to run variation (`loadGraph`, `osc-heavy`):** 24 drops per route on routes 10–17 in the #805 run, 8 per route in the earlier `0733c96` run of this PR, and **0 on this head** (`xpass`, 29.9 s observed after the edit). `mixed`: 0 in #805, 5 on route 15 and 8 each on routes 16 and 17 here (and the same in the `0733c96` run). One edit per 60 s window, so the drop is not reproduced on every run.
- **The question is therefore still open:** the data does not yet say whether drops fall only on replaced instances. Answering it needs a run that observes after the `applyGraph` edit. The soak stops on the first fault, and the gate edge is that first fault, so that is not available without changing what the soak stops on. This task does not change a stop rule or the gate.
- Hosted-runner timings are diagnostics (AGENTS).

Signed: claude-builder7, 2026-11-28

## After the first fault in `config-edits-apply`: 1,000 ms observation and gate-edge witness (Q2-c, #825)

Neutral facts. No fix proposal.

- **Commit:** `48019deffb8b0f332eabe69a8001334b206b35e0` (PR #829 head; the soak change is in `bench/io/soak.py` only). Run [46173964517](https://github.com/kalharbi11/wirescape-lab/actions/runs/46173964517), attempts 1, 2 and 3 (the whole matrix re-run twice), 2026-11-28, hosted `ubuntu-24.04`, devices off, localhost only, L0 (60 s tier).
- **What changed in the soak:** in `config-edits-apply` only, when the first fault falls inside an edit window or within 1 s after it, the verdict stays as before and status is read for 1,000 ms more. Status only: no new sends, so the sentinel and OSC load senders have stopped by then. Reported as `post_fault_observation` and `gate_edge_witness` in the report and the `SUMMARY` line.
- **How read:** `SUMMARY` lines copied from the job logs.

| Run | Job | Fault | Edge value | Edge, ms after `applyGraph` start | Edge, ms after its reply | `replaced` | `osc.out` (module 2) in `replaced` | Observed after fault | Status samples | Dropped, kept routes 10-17 | Dropped, replaced route 2 | Dropped, route 1 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| osc-heavy, attempt 1 | 141068372635 | `unexpected_gate_edge` | 0 | 16.95 | 0.61 | `[2]` | yes | 1,000.7 ms | 9 | 0 | 0 | 0 |
| osc-heavy, attempt 2 | 141070969500 | `unexpected_gate_edge` | 0 | 16.26 | 1.27 | `[2]` | yes | 1,001.5 ms | 10 | 0 | 0 | 0 |
| osc-heavy, attempt 3 | 141073016983 | `unexpected_gate_edge` | 0 | 16.99 | 0.94 | `[2]` | yes | 1,001.9 ms | 10 | 0 | 0 | 0 |
| mixed, attempt 1 | 141068372893 | `unexpected_gate_edge` | 1 | 26.80 | 1.00 | `[2]` | yes | 1,000.1 ms | 10 | 0 | 0 | 0 |
| mixed, attempt 2 | 141070969450 | `unexpected_gate_edge` | 0 | 16.81 | 0.71 | `[2]` | yes | 1,001.2 ms | 10 | 0 | 0 | 0 |
| mixed, attempt 3 | 141073016958 | `unexpected_gate_edge` | 0 | 16.59 | 0.64 | `[2]` | yes | 1,001.2 ms | 10 | 0 | 0 | 0 |

In every run: one `applyGraph` edit, `path: live`, `unapplied: 0`; elapsed 31.07-31.08 s; per-route `budget_dropped`, `enqueue_dropped` and total `dropped` 0 on routes 1 and 10-17 at the end of the observation (no unattributed drops); `active_high_at_edit: false`; one sentinel edge pinned at edit start (value 1, sent 0.25-1.36 ms before the edit began) and one pending sequence; sent per route 902-903 (route 1) and 48,016 (routes 10-17).

### What the data does and does not show

- **Kept routes after `applyGraph`:** in all six runs, routes 10-17 (not in `replaced`) show no drop, budget or enqueue, in the 1,000 ms after the fault (9-10 status samples each; the fault is 16-27 ms after the edit began). `post_edit_observed_ms` in these runs was 0.92-1.00 s, so a status sample now follows the edit, which the earlier apply runs lacked.
- **Gate edge:** in all six runs the first fault is a gate edge that no sent edge accounts for, arriving 16-27 ms after the `applyGraph` start and under 1.3 ms after its reply. Five of the six have value 0, one (mixed, attempt 1) has value 1. `replaced` is `[2]` every time, so module 2 (`osc.out`, per `bench/io/soak.py`) is replaced in every run in which the edge appears. This does not show that the replacement causes the edge; the edit is the only config change in the window, and the edge is not seen without it in `still`.
- **Limits:** the observation is status only, so after the fault no sentinel or OSC load is sent; it shows that no drop was counted on any route in that second (the counters already cover the load sent up to the fault), not drops under continued load. Each run has one edit. The `loadGraph` drops in the earlier section appeared 46-102 ms after the edit in some runs and not in others, and this section does not repeat those runs.
- Hosted-runner timings are diagnostics (AGENTS). Advisory jobs outside the six rows (`config-edits` runs, `osc-gates` and `midi-m8` apply runs, Windows `still`) are not tabulated here.

Signed: claude-builder13, 2026-11-28

## After the Q2-e fix: device-free gate-edge test and three `config-edits-apply` runs (#842, PR #848)

Neutral facts. This section records what the fix was measured against. Rulings are not recorded here.

- **Device-free test:** `host/net/apply_gate_edge_tests.py` (CTest `abi2_sidecar_apply_gate_edge_tests`) runs the real sidecar with `--null-audio` and OSC on 127.0.0.1 only. The `osc-gates` sentinel route (OSC In row 2 → OSC Out row 2) is held high, and the test records every `/io/edge` datagram from the edit start until 400 ms after its reply. Cloud Linux container, Release build, 2026-11-28.

| Case | Commit | Runs | `/io/edge` datagrams across the edit |
|---|---|---|---|
| (a) `applyGraph`, identical graph (`path: live`, `replaced: [2]`) | `b1ce79f` (before fix) | 3 | `0`, then `1` (neither sent by the sender) in all 3 |
| (b) `setData`, identical routes (instance kept) | `b1ce79f` | 3 | none |
| (c) `applyGraph`, gate address `/io/edge` → `/io/edge2` | `b1ce79f` | 3 | `/io/edge` `0` (release), `/io/edge2` `1` |
| (a) | `e0c673f` (fix) | 5 | none |
| (b) | `e0c673f` | 5 | none |
| (c) | `e0c673f` | 5 | `/io/edge` `0` (release), `/io/edge2` `1` |

- **Hosted runs:** commit `e0c673f81d2b9f95fa5a4e3697b0b984bf4d06fb`, workflow run [46185677085](https://github.com/kalharbi11/wirescape-lab/actions/runs/46185677085) attempts 1, 2 and 3 (re-runs of the whole matrix), 2026-11-28, hosted `ubuntu-24.04`, devices off, localhost only, L0 (60 s tier). `SUMMARY` lines copied from the job logs.

| Run | Job | Verdict | elapsed | Edit | `gate_edge_witness` | Observed after the edit | Dropped (budget / enqueue / unattributed), all routes |
|---|---|---|---|---|---|---|---|
| osc-heavy, attempt 1 | 141104917227 | `A2_unexpected_pass` | 60.05 s | 1 `applyGraph`, `live`, `replaced: [2]`, `unapplied: 0` | `null` | 29,899 ms | 0 (0 / 0 / 0) |
| osc-heavy, attempt 2 | 141107739967 | `A2_unexpected_pass` | 60.05 s | same | `null` | 29,981 ms | 0 (0 / 0 / 0) |
| osc-heavy, attempt 3 | 141110759501 | `A2_unexpected_pass` | 60.05 s | same | `null` | 29,907 ms | 0 (0 / 0 / 0) |
| mixed, attempt 1 | 141104917280 | `A2_unexpected_pass` | 60.06 s | same | `null` | 29,950 ms | 0 (0 / 0 / 0) |
| mixed, attempt 2 | 141107740009 | `A2_unexpected_pass` | 60.05 s | same | `null` | 29,894 ms | 0 (0 / 0 / 0) |
| mixed, attempt 3 | 141110759386 | `A2_unexpected_pass` | 60.06 s | same | `null` | 29,894 ms | 0 (0 / 0 / 0) |

Sent per route in every row: 1,800 (route 1) and 96,000 (each of routes 10–17).

### What the data does and does not show

- **Before the fix**, case (a) shows the edge without devices: the replaced OSC Out emits a `0` and then a `1` across the swap while the held level is `1`. Case (b), where the instance is kept, does not. The #829 hosted rows (first fault `unexpected_gate_edge`, 16–27 ms after the `applyGraph` start) are consistent with this.
- **After the fix**, in all six hosted rows no gate edge stopped the run: each ran the full 60 s, with a status sample about 29.9 s after the edit and no drop on any route. The verdict `A2_unexpected_pass` is the workflow's strict expected-failure classification of these rows. It does not mean a fault occurred.
- **Limits:** each run has one edit. The `osc-gates` and `midi-m8` apply rows also ran in these attempts and are not tabulated here. The `loadGraph` (`config-edits`) rows and the Windows `still` rows are outside this fix and are not tabulated either. The test does not cover one case: with the level held high, a low pulse shorter than one block that starts exactly at the new instance's first sample cannot be told apart from a steady high (see the PR #848 Result).
- Hosted-runner timings are diagnostics (AGENTS).

Signed: claude-builder21, 2026-11-28
