<!-- SPDX-License-Identifier: GPL-3.0-only -->
# A/B Switch

Module ID: `essentials.ab_switch` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: scaffold (LOGIC-0).** The ports and parameters below are the permanent contract. The DSP is a stub (every output is 0) until LOGIC-6.

Passes `a` or `b` to `out`. Mode Gate: `select` low gives A, high gives B. Mode Toggle: each rising edge of `select` swaps. `fade` (ms) crossfades the change so it does not click.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | any | poly | 0 |
| `b` | input | any | poly | 0 |
| `select` | input | gate | poly | 0 |
| `out` | output | any | poly |  |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `mode` | Mode | 0 to 1 | 0 | - | linear | stepped, step 1: 0 = Gate, 1 = Toggle |
| `fade` | Fade | 0 to 50 | 1 | ms | linear |  |

No state is saved beyond the parameters.
