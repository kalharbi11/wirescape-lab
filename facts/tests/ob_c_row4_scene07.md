<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-c row 4: scene-07 click events after panic (device-free CTest)

Task #897. Neutral record; no opinion. Source oracle: `tests/native/abi2/ob_c_a10_click_tests.py:82`
`test_scene07_two_exact_frame_panics_vs_no_panic_reference` (row 4 of `facts/tests/ob_c_oracles.md`).

**Test:** `engine/tests/ob_c_scene07_click_tests.cpp`, CTest name `ob_c_scene07_click_tests`
(`engine/CMakeLists.txt`). Renders `apps/studio/patches/scene-07-witching-hour.json` offline with
`wirescape::document::load_runtime_patch` and `app_engine_render_live` (327680 frames, block 128, 48 kHz);
no sidecar, no device, no socket. One no-panic reference; two runs with one `app_engine_panic` at frame
8192 (mid-note, gate high) and 275200 (between notes, gate low). Checks: run equals reference sample for
sample before its panic frame; click events in the 500 ms after the panic (with the oracle's 50 ms guard
and window filter) are at most the reference's. Detector: C++ port of `bench/offline/metrics.py:38-89`,
thresholds unchanged (3 rd-order 2 kHz high-pass via zero-phase `sosfiltfilt`, 1 ms blocks, ratio >= 3.0,
rms >= .002, size >= .015, cluster <= 3 blocks). A synthetic 0.3 FS step must give exactly one event at
about 0.1 s, a steady sine none.

**Click counts (500 ms after the panic frame):**
| Phase | Panic frame | Run click_events | Reference click_events |
|---|---|---|---|
| mid-note | 8192 | 0 | 0 |
| between-notes | 275200 | 0 | 0 |

**Result:** pass (`ob_c_scene07_click_tests: ok`). Not an expected failure.

**Cross-check of the port (one-off, not committed):** the three renders were dumped and read by the Python
`metrics.click_events`: 0 events over each whole file (C++ also 0); the synthetic step gives 1 event at
0.0995 s in Python and in C++. The renders are not silent (reference peak 1.115 FS, rms 0.306 FS) and each
panic run first differs from the reference at its panic frame (8192, 275200).

**Run:** commit 8659a04 plus this change (branch `task/897-q-obc-4-scene-07-click-events-after-pani`);
machine: Linux 7.0.0-1020-azure, 4 cores, GCC/Release via `python tools/dev.py build --headless`;
2026-11-29 (ET). `python tools/dev.py test`: 149/149 passed, this test 0.37 s.
