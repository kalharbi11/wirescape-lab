<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Mix Filter

Module ID: `essentials.mix_filter` (ABI 2, version 1). Category: Filter. Proposal 0038 (A260), section 3.8.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-8.

A Butterworth high-pass and low-pass in series, for cleanup. `slope`: 0 is 12 dB/oct (one biquad, Q 0.7071), 1 is 24 dB/oct (two biquads, Q 0.5412 and 1.3066). `hp_freq` at its minimum and `lp_freq` at its maximum each bypass their filter exactly. Passthrough at defaults.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `hp_freq` | HP Freq | 20 to 2000 | 20 | Hz | log |  |
| `lp_freq` | LP Freq | 1000 to 20000 | 20000 | Hz | log |  |
| `slope` | Slope | 0 to 1 | 0 | - | linear | stepped: 0 12 dB, 1 24 dB |

Tests to land with MIX-8: -3 dB at the corner within 0.3 dB; rolloff an octave past the corner within 1 dB of 12 or 24 dB; stable at extremes.

No state is saved beyond the parameters.
