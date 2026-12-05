<!-- SPDX-License-Identifier: GPL-3.0-only -->
# EQ

Module ID: `essentials.eq` (ABI 2, version 1). Category: Filter. Proposal 0038 (A260), section 3.1.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-1.

Three bands with RBJ cookbook biquads: a low shelf (S = 1), a peaking mid band and a high shelf, followed by output gain. A band whose gain is exactly 0 dB is bypassed exactly. Passthrough at defaults.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `low_freq` | Low Freq | 20 to 1000 | 100 | Hz | log |  |
| `low_gain` | Low Gain | -18 to 18 | 0 | dB | linear |  |
| `mid_freq` | Mid Freq | 100 to 10000 | 1000 | Hz | log |  |
| `mid_gain` | Mid Gain | -18 to 18 | 0 | dB | linear |  |
| `mid_q` | Mid Q | 0.3 to 8 | 0.7 | - | log |  |
| `high_freq` | High Freq | 1000 to 20000 | 8000 | Hz | log |  |
| `high_gain` | High Gain | -18 to 18 | 0 | dB | linear |  |
| `output` | Output | -24 to 24 | 0 | dB | linear |  |

Tests to land with MIX-1: magnitude within 0.5 dB of the analytic biquad response at 9 frequencies for three settings; stable at every extreme; coefficients recomputed only when a parameter changes.

No state is saved beyond the parameters.
