<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Transient Shaper

Module ID: `essentials.transient_shaper` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.9.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-9.

Two linked envelope followers: fast (1 ms attack, 20 ms release) and slow (20 ms attack, 200 ms release). Their difference in dB drives the attack gain, and the slow follower's sustain portion drives the sustain gain. Each control spans +-12 dB. At 0 and 0 the gain factor is exactly 1. Passthrough at defaults.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `attack` | Attack | -1 to 1 | 0 | - | linear |  |
| `sustain` | Sustain | -1 to 1 | 0 | - | linear |  |
| `output` | Output | -24 to 24 | 0 | dB | linear |  |

Tests to land with MIX-9: attack +1 raises the first 5 ms of a drum-like burst by 6 to 12 dB and leaves its tail within 1 dB; sustain -1 lowers the tail and not the onset; 0 and 0 is the identity.

No state is saved beyond the parameters.
