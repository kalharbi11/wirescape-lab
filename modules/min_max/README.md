<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Min/Max

Module ID: `essentials.min_max` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: scaffold (LOGIC-0).** The ports and parameters below are the permanent contract. The DSP is a stub (every output is 0) until LOGIC-3.

`min` is the smaller of A and B, `max` the larger, per sample, so `min` <= `max` on every sample. A non-finite input reads as 0. CV outputs are clamped to +-16. Details: proposal 0039 section 8.1.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | cv bi | poly | 0 |
| `b` | input | cv bi | poly | 0 |
| `min` | output | cv bi | poly |  |
| `max` | output | cv bi | poly |  |

Parameters: none.

No state is saved beyond the parameters.
