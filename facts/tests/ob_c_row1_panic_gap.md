<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-c row 1: panic drone gap (device-free CTest)

Task #901. Neutral record; no opinion. Source oracle: `tests/native/abi2/ob_c_a10_capture_tests.py:65`
`test_panic_drone_gap_and_contiguous_frames` (row 1 of `facts/tests/ob_c_oracles.md`; `OB.md` r2.8 P1 and
r2.8a; `ABI2_SPEC.md:69`).

**Test:** `engine/tests/ob_c_panic_gap_tests.cpp`, CTest name `ob_c_panic_gap_tests` (`engine/CMakeLists.txt`).
Builds `drone()` (`tests/native/abi2/ob_c_a10_capture.py:37`, VCO 220 Hz into Output, bus channels 0 and 1)
with `wirescape::document::load_runtime_patch`, normalised as the sidecar's `Session::execution` does (empty
`settings`, module `version` from the descriptor; `host/sidecar/session.cpp:854`, `:869`), 16 bus channels,
then `app_engine_prepare_master_fade_in` as loadGraph does (`session.cpp:593`). Renders 1125 blocks of 128 at
48 kHz (3 s) with `app_engine_render_live`; no sidecar, no device, no socket. Channel 0 is compared.
- Reference: identical-value `setParam` (module 1, `frequency`, 220), enqueued `Immediate` as
  `session.cpp:1710-1726`, before block 7.
- Run: `app_engine_panic` before block 7 (block boundary, so b0 = b1 = 7; bracket [896, 1024)).
- Latency window: `2 * block` = 256 frames, so deadline 1152 and the first required audible block is 9.

**Checks (gated):** run equals reference sample for sample before frame 896; no silent block and no repeated
adjacent audible block from block 9 to the end; all samples finite; reset origin: run from one contracted
origin {896, 1024, 1152} equals the reference from its phase-zero origin (frame 0) through the whole tail.
The last check is a strict expected failure `P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC` exactly as the Python
test: it holds only while no origin matches and the float32 startup-fade model (10 ms, step 1/480) explains a
candidate through its whole tail; an XPASS or an unexplained mismatch fails the test.

**Diagnostic line (this run):**
```
OB-C-ROW1-PANIC-GAP block=128 rate=48000 panic_block=7 bracket=[896,1024) latency_frames=256 first_differing_frame=896 first_differing_block=7 first_difference_vs_bracket=inside first_required_audible_block=9 silent_blocks=0 repeated_blocks=0 reference_origin_frame=0 matching_origins=[] startup_fade_matching_origins=[896]
OB-C-ROW1-NO-STARTUP-FADE-DIAGNOSTIC matching_origins=[896]
OB-C-A10-STRICT-XFAIL P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC [{origin_capture_frame:896,first_mismatch_index:1,first_unexplained_fade_index:-1,required_samples:143104},{origin_capture_frame:1024,first_mismatch_index:0,first_unexplained_fade_index:0,required_samples:142976},{origin_capture_frame:1152,first_mismatch_index:0,first_unexplained_fade_index:0,required_samples:142848}]
```

**Result:**
| Check | Result |
|---|---|
| Pre-panic identity (frames 0-895) | pass |
| Gap: silent blocks past latency (blocks 9-1124) | pass, 0 |
| Repeated adjacent audible blocks | pass, 0 |
| Reset origin, sample identity | strict expected failure `P1_STARTUP_MASTER_FADE_VS_UNITY_PANIC`: no origin matches; at origin 896 the startup-fade model explains all 143104 samples |

The no-fade line is a diagnostic only (same graphs without `app_engine_prepare_master_fade_in`): origin 896
then matches the reference sample for sample. The test exits 0 (`ob_c_panic_gap_tests: ok`).

**Run:** commit 4fa99a8 plus this change (branch `task/901-q-obc-1-panic-drone-gap-as-a-device-free`);
machine: Linux 7.0.0-1020-azure x86_64, 4 cores, GCC 15.2.0, Release via `python tools/dev.py build --headless`;
2026-11-29 (ET). `python tools/dev.py test`: 150/150 passed, this test 0.02 s.
