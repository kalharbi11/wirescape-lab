<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Compressor

Module ID: `essentials.compressor` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.2.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-2.

Feed-forward compressor with a peak detector that links both channels (one gain for both) and a soft knee (Giannoulis, Massberg and Reiss 2012, eq. 4). Attack and release are smoothed in the dB domain. When `sidechain` is patched, the detector reads it instead of max(|L|, |R|). `gain_reduction` is a unipolar CV output, 0 to 1 for 0 to 24 dB of reduction, linear in dB.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `sidechain` | input | audio | sum | 0 |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gain_reduction` | output | cv_uni | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `threshold` | Threshold | -60 to 0 | -18 | dB | linear |  |
| `ratio` | Ratio | 1 to 20 | 4 | - | log |  |
| `attack` | Attack | 0.1 to 100 | 10 | ms | log |  |
| `release` | Release | 10 to 2000 | 150 | ms | log |  |
| `knee` | Knee | 0 to 12 | 6 | dB | linear |  |
| `makeup` | Makeup | 0 to 24 | 0 | dB | linear |  |
| `mix` | Mix | 0 to 1 | 1 | - | linear |  |

Tests to land with MIX-2: settled static curve within 0.5 dB of the formula for sines from -60 to 0 dBFS; ratio 1 is the identity within 1e-6; attack to 63% within 10% of the knob; the sidechain takes over detection; `gain_reduction` matches the applied gain.

No state is saved beyond the parameters.
