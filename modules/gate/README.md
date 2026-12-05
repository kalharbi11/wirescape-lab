<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Gate

Module ID: `essentials.gate` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.4.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-4.

Noise gate and downward expander: open at `threshold`, closed at `threshold` - 6 dB (fixed hysteresis), with attack, hold and release. `range` is the attenuation when closed. When `sidechain` is patched the detector reads it. The `gate` output is 1 while the gate is open.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `sidechain` | input | audio | sum | 0 |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gate` | output | gate | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `threshold` | Threshold | -80 to 0 | -50 | dB | linear |  |
| `range` | Range | 0 to 80 | 80 | dB | linear |  |
| `attack` | Attack | 0.1 to 50 | 1 | ms | log |  |
| `hold` | Hold | 0 to 500 | 20 | ms | linear |  |
| `release` | Release | 5 to 2000 | 100 | ms | log |  |

Tests to land with MIX-4: open and close levels hold the 6 dB hysteresis; hold time within one block; range 0 is the identity; the `gate` output follows the state.

No state is saved beyond the parameters.
