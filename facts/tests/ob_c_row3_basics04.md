<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-c row 3: basics-04 gate steps, device-free CTest

- Test: `host/tests/ob_c_basics04_gate_tests.cpp` (CTest `abi2_ob_c_basics04_gate_tests`, `native/CMakeLists.txt`).
- Ports: `tests/native/abi2/ob_c_a10_capture_tests.py::test_basics04_gate_step_peaks_60db_and_all_finite`.
- Method: `load_runtime_patch` + `app_engine_render_live`, 48 kHz, block 128, output bus channel 0, origin = frame 0.
  No sidecar, no device, no socket. Step window [(step+0.1)·step_frames, (step+0.9)·step_frames),
  step_frames = 48000 / (bpm/60 · ticks_per_beat) = 13333.33. Floor: median · 10^(−60/20). Steps 0 and 8 not exempt.
- Run: commit e5b201c (+ this change), Linux 7.0.0-1020-azure x86_64 (hosted sandbox), 2026-11-29.
- Result: all five variants pass; `python tools/dev.py test`: 143/143 passed.

Output (peaks of the 14 enabled steps, then median):
```
OB-C-ROW3-BASICS04 variant=bundled peaks=[0.354748,0.479712,0.416215,0.51238,0.508313,0.489592,0.471665,0.363303,0.480169,0.482144,0.494128,0.493757,0.484875,0.473002] median=0.481156
OB-C-ROW3-BASICS04 variant=attack0.001-gain0.42 peaks=[0.351588,0.501721,0.411272,0.506975,0.503361,0.483898,0.466245,0.359964,0.47484,0.476518,0.488932,0.488803,0.47949,0.46755] median=0.478004
OB-C-ROW3-BASICS04 variant=attack0.001-gain2 peaks=[1.67423,2.15425,1.95844,2.3149,2.31902,2.22349,2.20819,1.71321,2.22575,2.2329,2.28272,2.28669,2.23831,2.21205] median=2.22462
OB-C-ROW3-BASICS04 variant=attack0.005-gain0.42 peaks=[0.354748,0.479712,0.416215,0.51238,0.508313,0.489592,0.471665,0.363303,0.480169,0.482144,0.494128,0.493757,0.484875,0.473002] median=0.481156
OB-C-ROW3-BASICS04 variant=attack0.005-gain2 peaks=[1.68928,2.09671,1.98197,2.33358,2.33674,2.24568,2.23167,1.72902,2.24793,2.25511,2.3031,2.30565,2.26014,2.23542] median=2.24681
ob_c_basics04_gate_tests: ok
```
Note: attack0.005-gain0.42 is the bundled patch (identical peaks, as expected).
