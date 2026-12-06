<!-- SPDX-License-Identifier: GPL-3.0-only -->
# A/B Switch design

The descriptor is fixed by LOGIC-0 (A274, proposal 0039): ID `essentials.ab_switch`, ports and parameters in order. IDs are permanent.

`core.h` holds the maths (plain C++17, no `ws::`): per voice a `choice_b` flag, the previous select level and an integer crossfade position `pos` in `0..n`, where `n` is the fade length in samples. The mix is `pos / n`, so the fade length is exact at any sample rate and the position needs no float accumulation. At `pos == 0` the output is `a` and at `pos == n` it is `b`, returned as stored, not as `a*1 + b*0`, so at rest the output is bit-identical to the chosen input. If `fade` changes mid-fade, `pos` is rescaled to the new `n`, keeping the mix. `fade` 0 returns the chosen input on the sample.

Select is high at >= 0.5 (as Gate Delay). Gate mode: choice follows select. Toggle mode: each low-to-high flip the choice; `reset()` clears the choice to A and the previous select to low. A non-finite input or select reads as 0. `mode` is read once per block per channel. Per-voice state is sized for 16 channels; there is no allocation, lock or I/O in `process`. `save_state` writes a version word only; `load_state` resets.

`dsp.h` only adapts ports to the core.
