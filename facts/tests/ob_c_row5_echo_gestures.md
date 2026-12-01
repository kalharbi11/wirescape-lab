<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-c row 5: Echo knob gestures, click events (device-free CTest)

Task #980. Neutral record; no opinion. Source oracle: `tests/native/abi2/ob_c_a10_click_tests.py:104`
`test_echo_actual_studio_cadence_sweeps_vs_no_gesture` (row 5 of `facts/tests/ob_c_oracles.md`).

**Test:** `engine/tests/ob_c_echo_gesture_tests.cpp`, CTest name `ob_c_echo_gesture_tests`
(`engine/CMakeLists.txt`). Reads `engine/tests/testdata/ob_c_echo_studio_trace.csv` (override:
`WIRESCAPE_OB_C_STUDIO_TRACE_CSV`). Echo document from `tests/native/abi2/ob_c_a10_audio_runner.cpp:110-128`;
48 kHz, block 128. Per gesture: a no-event reference and a sweep with each event enqueued at frame
`96000 + round(t_ms * 48)`. Checks: sweep equals reference before frame 96000; sweep `click_events` over
the gesture span (50 ms guard, as row 4) at most the reference's, for all 8 gestures. Detector: the row-4
C++ port of `bench/offline/metrics.py:38-89`, thresholds unchanged. Mode and division rows are printed
(`OB-C-A10-ECHO-RECORD-ONLY`), not asserted.

**Click counts (measured 2026-12-01, Architect cloud run):** one run of the built CTest binary
`ob_c_echo_gesture_tests` (exit 0, `ob_c_echo_gesture_tests: ok`), Release, lab `main` `982d9a6`
(product tree identical; the worktree head `dd51ed8` differs only in `.github/workflows/`). Machine:
Windows 11 x64 (10.0.26300), Intel64 Family 6 Model 183, MSVC 19.44.35229. Devices off. Hosted CI does
not print these lines for a passing test, so they were taken from a local run. One run, one platform.

| Gesture | Sweep click_events | Reference click_events | Studio setParam events | Observed span (ms) |
|---|---|---|---|---|
| time 100 / 1000 | 0 / 0 | 0 / 0 | 7 / 61 | 1381.6 / 3140.8 |
| feedback 100 / 1000 | 0 / 0 | 0 / 0 | 7 / 61 | 366.9 / 3079 |
| tone 100 / 1000 | 0 / 0 | 0 / 0 | 7 / 61 | 338.9 / 3094.1 |
| mix 100 / 1000 | 0 / 0 | 0 / 0 | 7 / 61 | 329.7 / 3049.5 |

Record-only line: `OB-C-A10-ECHO-RECORD-ONLY mode=0 division=3`. Linux x64 and arm64: not run here (CI
runs the test and it passes; its counts are not printed).

