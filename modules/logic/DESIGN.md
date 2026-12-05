<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Logic design

LOGIC-0 (A274, proposal 0039) fixes the descriptor: ID `essentials.logic`, every port and parameter, in order. IDs are permanent.

LOGIC-2 (proposal 0039 section 8.1) gives the DSP:

- `core.h` holds the maths in plain C++17 (`<algorithm>`, `<cmath>`, `<cstdint>`). It has no `ws::` names and no SDK header. `combine()` returns the four gate outputs for one sample.
- `dsp.h` only adapts ports to `core.h`: it loops channels and frames, reads the per-sample threshold, and writes outputs.
- Inputs are high when finite and at or above the threshold. The threshold is held to 0.1 to 0.9, and a non-finite threshold reads as the default 0.5.
- Logic is combinational, so it has no per-voice state and nothing to reset. `save_state` writes a version word only.
- Outputs are exactly 0.0 or 1.0 and carry the block's channel count. `process` does not allocate, lock or call libm.

LOGIC-2 changes only `dsp.h`, `core.h`, `tests.cpp`, `README.md`, `DESIGN.md` and `demos/`, never the descriptor.
