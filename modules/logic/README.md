<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Logic

Module ID: `essentials.logic` (ABI 2, version 1). Category: Logic & Math. Proposal 0039 (A274), section 8.1.

The ports and parameters below are the permanent contract.

Reads `a` and `b` as gates. An input is high when it is finite and at or above `threshold`. The outputs are:

- `and`: high when `a` and `b` are both high
- `or`: high when `a` or `b` is high
- `xor`: high when exactly one of `a` and `b` is high
- `not_a`: high when `a` is low

Every gate output is exactly 0.0 or 1.0 on each channel. The output carries the block's channel count. Logic is combinational: each output depends only on the current inputs and threshold, with no delay and no memory. A non-finite input reads as 0 (low). An unpatched input reads as 0, so `not_a` is high while `a` is unpatched.

Details: proposal 0039 section 8.1.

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

The saved state is a version word only (1). The parameters are the module's whole state, and `reset()` clears nothing because Logic keeps no state.
