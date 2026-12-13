<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Min/Max

Module ID: `essentials.min_max` (ABI 2, version 1). Category: Logic & Math. Proposal 0039 (A274), section 8.1.

`min` is the smaller of A and B and `max` the larger, per sample, so `min` <= `max` on every sample. Both outputs are
CV, with the block's channel count. A non-finite input (NaN or infinity) reads as 0. Both outputs are clamped to
+-16. A mono input is broadcast across a polyphonic block, as for every module.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | cv bi | poly | 0 |
| `b` | input | cv bi | poly | 0 |
| `min` | output | cv bi | poly |  |
| `max` | output | cv bi | poly |  |

Parameters: none.

No state is saved beyond the parameters: the module is stateless, and `reset()` has nothing to clear. The saved
state is a version word only.

Demo: `demos/default.json` drives A and B from two LFOs, shows Min and Max on Monitor and sends Min to Output.
