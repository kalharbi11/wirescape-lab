<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Compare design

Proposal 0039 (A274) section 8.1. The descriptor was fixed by LOGIC-0 and is unchanged.

`core.h` holds `CompareCore`: one boolean per voice (16, `WS2_MAX_CHANNELS`), no heap, no libm beyond `isfinite`. For d = a - b: if hysteresis h is 0 the output is `d > threshold`; otherwise it turns on above `threshold + h/2`, off below `threshold - h/2` and holds in between (edges hold). Non-finite a, b, threshold or hysteresis read as 0; negative h is treated as 0. `less` is written as `1 - greater`, so the pair is complementary on every sample.

`dsp.h` only adapts ports: it reads a, b and both parameters per sample and per voice, writes exactly 0.0 or 1.0 on the block's channel count, and clears state in `prepare` and `reset`. `save_state` writes the version word only; `load_state` accepts version 1 and resets.

Tests (`tests.cpp`) cover the core directly and the descriptor at 1, 2, 8 and 16 channels and four sample rates (the maths is rate independent, so the rates confirm that), plus the edge, non-finite, reset and no-allocation rules.
