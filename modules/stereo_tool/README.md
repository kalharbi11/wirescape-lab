<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Stereo Tool

Module ID: `essentials.stereo_tool` (ABI 2, version 1). Category: Utility. Proposal 0038 (A260), section 3.6.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-6.

Gain, then balance (L x min(1, 1 - b), R x min(1, 1 + b)), then width (mid/side: S x width), then mono and the polarity switches. Passthrough at defaults.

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

Tests to land with MIX-6: width 0 gives L == R; mono equals (L + R) / 2 on both outputs; an inversion flips the sign exactly; balance +-1 silences one side.

No state is saved beyond the parameters.
