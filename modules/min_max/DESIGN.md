<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Min/Max design

Proposal 0039 section 8.1 (A274). The descriptor was fixed by LOGIC-0 (ID `essentials.min_max`, every port and
parameter, in order); IDs are permanent. LOGIC-3 changes only `core.h`, `dsp.h`, `tests.cpp`, `README.md`,
`DESIGN.md` and `demos/`.

**Maths (`core.h`).** `MinMaxCore::pair` reads each input (non-finite becomes 0), takes the smaller and the larger,
and clamps both to +-16. Clamping is monotone, so the order `min` <= `max` holds after clamping. The file is plain
C++17 with `<algorithm>`, `<cmath>` and `<cstdint>` only: no `ws::` type and no SDK header.

**Adapter (`dsp.h`).** `process` sets both outputs to the block's channel count, marks them not constant, and calls
`pair` per sample per channel. Unpatched or mono inputs are read through the SDK's `Signal::ch`, which broadcasts
channel 0 and returns 0 when there is no data.

**State.** None per voice: each sample depends only on the current inputs. So there is no `WS2_MAX_CHANNELS`-sized
array, no heap, and `reset()` does nothing. `save_state` writes one version word (1); `load_state` accepts version 1
and rejects others. There are no gate inputs, so the gate rules (threshold, edges, exact 0/1) do not apply.

**Rates.** The output does not depend on the sample rate. Tests run at 44.1, 48, 96 and 192 kHz to show it.

**Tests.** `tests.cpp` checks the core directly against `std::min`/`std::max` on a sweep (with clamping),
`min <= max` on every sample, non-finite inputs, and clamping. Through the descriptor: channels 1, 2, 8 and 16 at
four rates, bit-exact against the reference; mono broadcast; the unpatched input; reset recovery; the version word;
no allocation in `process`.
