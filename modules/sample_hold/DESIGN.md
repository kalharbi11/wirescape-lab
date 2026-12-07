<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sample & Hold design

Proposal 0039 (A274) section 8.1; descriptor fixed by LOGIC-0, DSP by LOGIC-5.

- `core.h` holds the maths: plain C++17, no `ws::`, no SDK header. A `Voice` has a held `float` and the previous trigger state (16 voices, fixed arrays, no heap, locks or I/O). `dsp.h` only reads ports and calls `SampleHoldCore::step`.
- Trigger is high at >= 0.5; NaN reads low. Sample mode (`mode` < 0.5) copies `in` on a low-to-high edge; Track mode copies `in` on every high sample, so the output follows while high and holds while low. `mode` is read per sample and channel; changing it keeps the held value.
- A non-finite `in` reads as 0; the value is clamped to +-16 before it is held, so `out` is always within +-16.
- `reset()` sets held to 0 and the previous trigger to low, so a trigger already high on the first sample is an edge.
- Time-independent: no sample-rate state. `save_state` writes version 1 only; `load_state` resets.
