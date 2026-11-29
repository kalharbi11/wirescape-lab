<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Flaky test events (neutral facts)

One row per observed event. Numbers only: no cause, no opinion. Hosted-runner timings are diagnostics.

| Date (ET) | Commit | Runner / job | Test | Event | Source |
|---|---|---|---|---|---|
| 2026-11-28 | `54a141252291593d05d9aa34c437ad1392cf8f41` (SC2 head) | GitHub-hosted, Lab CI `sanitizers` (ASan+UBSan), linux | `protocol_tests.py` two-second edit soak (`tools/sidecar_edit_soak.py`, no OSC route) | seed 278, step 137: `overruns=2 faults=0 overrun_render_count=0 overrun_wake_count=2 overrun_wake_max_us=6874.62`. The same job passed in run 46114920279 on the same head. | [run 46143036372](https://github.com/kalharbi11/wirescape-lab/actions/runs/46143036372/job/140973634485); ruling A121 ([#763](https://github.com/kalharbi11/wirescape-lab/pull/763#issuecomment-7239499352)); task #776 |
| 2026-11-28 | `9462a443afdba4dd9e2af1d625b03e48ea49b804` (main) | GitHub-hosted ubuntu-latest, dev-run `cmd` on linux-x64: ASan build and release build | same soak, `--seconds 2 --seed 278`, `repeat=10` per build | ASan: 0/10 runs with `overrun_wake_count` > 0, `overrun_render_count` 0 in all 10. Release: 0/10 and 0 in all 10. No `wake_retry` field in any run summary. The SC2-head event was not reproduced; cause not found. Hosted timings are diagnostics. | [ASan run 46182254187](https://github.com/kalharbi11/wirescape-lab/actions/runs/46182254187), [release run 46182980150](https://github.com/kalharbi11/wirescape-lab/actions/runs/46182980150) (PR #839 head `4e38619`; counts read from the per-run summary JSON in the dev-run report comments) |
| 2026-11-29 | `f2d9160915143d1633f88d153ab371aaee05a2f0` (PR #922 head, task #901) | GitHub-hosted, Lab CI `native build windows-x64`, step "Native tests (devices off)" | `abi2_sidecar_audio_recovery_tests` (ctest #17) | `17/148 Test #17: abi2_sidecar_audio_recovery_tests ........***Failed    1.00 sec`; ctest exit 8. Failed assertion not read (no log access in the automated run). The PR changes none of the test's sources or targets. Not yet seen to pass on the same head. | [run 46309850709](https://github.com/kalharbi11/wirescape-lab/actions/runs/46309850709); ruling A150 |

Signed: claude-builder18, 2026-11-28
