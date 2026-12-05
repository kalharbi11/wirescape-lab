<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Saturator

Module ID: `essentials.saturator` (ABI 2, version 1). Category: Effects. Proposal 0038 (A260), section 3.5.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-5.

2x oversampled waveshaper using a fixed half-band filter. `shape`: 0 Soft (tanh), 1 Hard (clip at +-1), 2 Warm (asymmetric soft clip with a DC blocker). `tone` is a tilt EQ around 1 kHz, +-6 dB, after the shaper. At mix 0 the output is the dry signal delayed by the oversampler's latency; MIX-5 states it. The scaffold has no latency.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `drive` | Drive | 0 to 36 | 6 | dB | linear |  |
| `shape` | Shape | 0 to 2 | 0 | - | linear | stepped: 0 Soft, 1 Hard, 2 Warm |
| `tone` | Tone | -1 to 1 | 0 | - | linear |  |
| `output` | Output | -24 to 12 | 0 | dB | linear |  |
| `mix` | Mix | 0 to 1 | 1 | - | linear |  |

Tests to land with MIX-5: a 5 kHz sine at 36 dB drive (48 kHz) has no non-harmonic component above -60 dBFS; shape 2 has no DC at the output; mix 0 is the dry signal delayed by the oversampler's latency.

No state is saved beyond the parameters.
