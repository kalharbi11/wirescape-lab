<!-- SPDX-License-Identifier: GPL-3.0-only -->
# OB-c row 2: buffer-size change, device-free (Q-OBc-2, #902)

Test: `host/tests/ob_c_buffer_change_tests.cpp` (CTest `abi2_ob_c_buffer_change_tests`), port of
`tests/native/abi2/ob_c_a10_capture_tests.py::test_buffer_new_segment_audible_past_reported_latency_and_five_repeat_facts`.

Setup: `drone()` graph, 4 blocks of 128 at 48000 Hz, then the change to 256 the way
`Session::setBufferFrames` does it for a block above the prepared `max_block` (the same patch is
loaded again at `max_block` 256, master fade-in armed), then 6 blocks of 256. Five repeats, each from
a fresh engine. No sidecar, no device.

Pass mark (only one): every sample finite; first 256-frame segment has a nonzero sample within
`2 * 256` frames. No 546 ms budget.

Fact line (no pass mark):

```
OB-C-ROW2-BUFFER-FACT {"mark_interval_blocks":[0,0,0,0,0],"median_blocks":0,"max_blocks":0,"new_block":256,"rate":48000,"repeats":5,"note":"block counts are not wall-clock latency; in-process change is synchronous"}
```

Block counts are not wall-clock latency. In process the rebuild happens between two render calls, so
zero 128-frame blocks are appended after the request; the Python run's counts include the sink's
asynchronous stop and restart, which this test does not model.

Result: pass (`ob_c_buffer_change_tests: ok`), commit e282184 plus this change, x86_64 Linux (4 cores),
2026-11-29. `python tools/dev.py test`: 144/144 passed.
