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

**Click counts:** NOT MEASURED. The builder sandbox has no network, so `nlohmann_json` (FetchContent in
`host/document/CMakeLists.txt`) could not be fetched and the engine could not be built or the test run.
The test file passes `g++ -fsyntax-only -Wall -Wextra`. The counts per gesture (time, feedback, tone, mix x
100 ms, 1000 ms) are printed by CI as `OB-C-A10-ECHO-CLICK-FACT` lines and are to be entered here from that run.

| Gesture | Sweep click_events | Reference click_events |
|---|---|---|
| time 100 / 1000 | unmeasured | unmeasured |
| feedback 100 / 1000 | unmeasured | unmeasured |
| tone 100 / 1000 | unmeasured | unmeasured |
| mix 100 / 1000 | unmeasured | unmeasured |

**Run:** not run. Branch `task/980-q-2-ob-c-row-5-echo-gestures-as-a-device`, 2026-11-30 (ET).
