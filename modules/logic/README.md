<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Logic

Module ID: `essentials.logic` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: scaffold (LOGIC-0).** The ports and parameters below are the permanent contract. The DSP is a stub (every output is 0) until LOGIC-2.

Reads `a` and `b` as gates (an input is high when >= `threshold`) and outputs AND, OR, XOR and NOT A as gates, exactly 0.0 or 1.0. A non-finite input reads as 0. Details: proposal 0039 section 8.1.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | gate | poly | 0 |
| `b` | input | gate | poly | 0 |
| `and` | output | gate | poly |  |
| `or` | output | gate | poly |  |
| `xor` | output | gate | poly |  |
| `not_a` | output | gate | poly |  |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `threshold` | Threshold | 0.1 to 0.9 | 0.5 | - | linear |  |

No state is saved beyond the parameters.
