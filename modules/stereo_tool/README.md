<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Stereo Tool

Module ID: `essentials.stereo_tool` (ABI 2, version 1). Category: Utility. Proposal 0038 (A260), section 3.6.

**Status: DSP (MIX-6).** The ports and parameters below are the permanent contract; the descriptor did not change in MIX-6.

Signal path, in order: gain, balance (L x min(1, 1 - b), R x min(1, 1 + b)), width (mid/side: M = (L + R) / 2, S = (L - R) / 2, out L = M + width x S, out R = M - width x S), mono (both outputs become (L + R) / 2, switched by a 10 ms crossfade), then the L and R polarity switches. Passthrough at defaults: the outputs are bit-identical to the inputs (`==`).

- **Gain** is applied as 10^(dB / 20).
- **Width** 0 gives L == R. Width 1 is exact passthrough; width 2 doubles the side signal.
- **Balance** +1 silences L; -1 silences R.
- **Polarity** flips the sign exactly (multiplication by -1 once the 10 ms fade has settled).
- **Smoothing:** every control is smoothed with a 10 ms one-pole, so a knob sweep or a switch never clicks. Mono and the polarity switches are read as on at 0.5 and above.
- **Latency:** none. The module is sample-exact and has no look-ahead.
- **Non-finite input:** NaN and infinite samples are read as 0, and any non-finite output is replaced by 0. The module keeps no audio state, so `reset()` only restarts the smoothers at the live parameter values.
- **Unpatched inputs:** `left` reads 0. `right` reads `left` (normalled).

Ports: `left`, `right` in (audio, sum) and out (audio, poly), all stereo pairs. No CV or gate outputs.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `gain` | Gain | -24 to 24 | 0 | dB | linear |  |
| `balance` | Balance | -1 to 1 | 0 | - | linear |  |
| `width` | Width | 0 to 2 | 1 | - | linear |  |
| `mono` | Mono | 0 to 1 | 0 | - | linear | stepped: 0 Off, 1 On |
| `invert_left` | Invert L | 0 to 1 | 0 | - | linear | stepped: 0 Off, 1 On |
| `invert_right` | Invert R | 0 to 1 | 0 | - | linear | stepped: 0 Off, 1 On |

Tests (`tests.cpp`), at 44.1, 48, 96 and 192 kHz: width 0 gives L == R; mono equals (L + R) / 2 on both outputs; an inversion flips the sign exactly; balance +-1 silences one side. Also the reference chain for several settings, the frame-count matrix (1 to 256 frames), passthrough with `==`, smoothing of a gain step, non-finite input, the 64 corners of the parameter box, reset, CONSTANT inputs and no allocation.

No state is saved beyond the parameters.
