<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Flaky test events (neutral facts)

One row per observed event. Numbers only: no cause, no opinion. Hosted-runner timings are diagnostics.

| Date (ET) | Commit | Runner / job | Test | Event | Source |
|---|---|---|---|---|---|
| 2026-11-28 | `54a141252291593d05d9aa34c437ad1392cf8f41` (SC2 head) | GitHub-hosted, Lab CI `sanitizers` (ASan+UBSan), linux | `protocol_tests.py` two-second edit soak (`tools/sidecar_edit_soak.py`, no OSC route) | seed 278, step 137: `overruns=2 faults=0 overrun_render_count=0 overrun_wake_count=2 overrun_wake_max_us=6874.62`. The same job passed in run 46114920279 on the same head. | [run 46143036372](https://github.com/kalharbi11/wirescape-lab/actions/runs/46143036372/job/140973634485); ruling A121 ([#763](https://github.com/kalharbi11/wirescape-lab/pull/763#issuecomment-7239499352)); task #776 |

Signed: claude-builder18, 2026-11-28
