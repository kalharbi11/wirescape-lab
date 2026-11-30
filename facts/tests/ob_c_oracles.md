<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-c device-free oracles: inventory (Q-OBc step 1)

Source: lab commit `3879742` (main), task #867, read by static inspection only (no test was run).
Machine: Linux 7.0.0-1020-azure x86_64 builder sandbox, no audio/MIDI devices. Date: 2026-11-29 (ET).

Contract lines are in `docs/workflow/milestones/OB.md` (r2.1 line 6, r2.8 line 23, r2.8a line 24) and
`docs/specs/ABI2_SPEC.md:69`. Existing tests are under `tests/native/abi2/` and `apps/studio/tests/`.
They run only through `.github/workflows/ob-c-a10.yml` (PR touching its paths, or dispatch);
`tests/native/abi2/ob_c_a10_capture_tests.py:8` says "NOT auto-discovered by Lab until lead authorizes
additive CTest registration".

Run record: the repo holds no passing-run record for any row below. `proposals/0023-review-and-replan.md:75`
records `ob-c-a10.yml` failing 9 of its last 10 runs. No row is closed by a passing citation.

| # | Case | Contract line | Existing test on `main` | Where a new test would live | Size |
|---|---|---|---|---|---|
| 1 | Panic gap | `OB.md:23` (r2.8 P1), `OB.md:24` (r2.8a), `ABI2_SPEC.md:69` | `tests/native/abi2/ob_c_a10_capture_tests.py:65` `test_panic_drone_gap_and_contiguous_frames`; prints `OB-C-A10-STRICT-XFAIL P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC` at `:289` when no origin matches | `engine/tests/` (reset at render boundary) or `host/tests/` (sidecar capture path) | medium |
| 2 | Buffer-size change | `OB.md:6` (r2.1); b0/b1 recorded as fact, no pass mark | `ob_c_a10_capture_tests.py:306` `test_buffer_new_segment_audible_past_reported_latency_and_five_repeat_facts` (5 repeats, window `2*block` frames, b0/b1 printed as `OB-C-A10-BUFFER-FACT`, wall-clock field null) | `host/tests/` | medium |
| 3 | basics-04 gate steps | `OB.md:6` (r2.1) | `ob_c_a10_capture_tests.py:342` `test_basics04_gate_step_peaks_60db_and_all_finite`; grid attack 0.001/0.005 x original/max VCA gain (`:343`), 60 dB check at `:386` | `engine/tests/` | small |
| 4 | scene-07 click events after panic | `OB.md:6` (r2.1) | `tests/native/abi2/ob_c_a10_click_tests.py:82` `test_scene07_two_exact_frame_panics_vs_no_panic_reference`; 500 ms window, `click_events` at most reference (`:95-102`), detector `bench/offline/metrics.py:38-89` | `engine/tests/` | small |
| 5 | Echo knob gestures | `OB.md:6` (r2.1) | `ob_c_a10_click_tests.py:104` `test_echo_actual_studio_cadence_sweeps_vs_no_gesture` (8 gestures: time/feedback/tone/mix x 100 ms/1 s; `click_events` at most reference at `:137`; mode/division record-only at `:141`) fed by `apps/studio/tests/ob-c-a10-knob-cadence.spec.ts:12` (real `setParam` trace) | `apps/studio/tests/` (cadence trace) plus `engine/tests/` (render) | medium |

## Notes
- All five oracles have a matching test file on `main`; none is in `engine/tests/`, `host/tests/` or
  `apps/studio/tests/` except row 5's Studio spec.
- Case 5 needs `WIRESCAPE_OB_C_STUDIO_TRACE` (a JSON from the Studio spec) and raises `INFRA_A10_ECHO` without it.
- The Q1 heading "Decided 2026-11-17 23:40 ET" cited by `OB.md:6` was not found as a heading in the repo;
  the 60 dB, 500 ms and gesture-grid values above come from the test sources.
- Sizes are estimates from the test bodies, not measurements.
- Row 5 device-free CTest (#980): `engine/tests/ob_c_echo_gesture_tests.cpp`; record in [ob_c_row5_echo_gestures.md](ob_c_row5_echo_gestures.md).
