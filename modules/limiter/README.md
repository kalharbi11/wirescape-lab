<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Limiter

Module ID: `essentials.limiter` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.3.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-3.

Look-ahead peak limiter that links both channels. Look-ahead is fixed at 1 ms (latency round(0.001 x rate) samples; the fixed buffers are sized for 192 kHz). The gain is the running minimum over the look-ahead window, then smoothed, so no output sample exceeds the ceiling. The engine has no latency compensation. In this scaffold the latency is 0; MIX-3 adds it. `gain_reduction` is a unipolar CV output, 0 to 1 for 0 to 24 dB of reduction.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gain_reduction` | output | cv_uni | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `input_gain` | Input Gain | 0 to 24 | 0 | dB | linear |  |
| `ceiling` | Ceiling | -24 to 0 | -0.3 | dB | linear |  |
| `release` | Release | 1 to 1000 | 50 | ms | log |  |

Tests to land with MIX-3: with +24 dB input gain, sine, noise and impulse trains never exceed the ceiling (every sample, four rates); a signal below the ceiling comes out exactly delayed by the latency; `gain_reduction` is 0 then.

No state is saved beyond the parameters.
