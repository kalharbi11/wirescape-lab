<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sample & Hold

Module ID: `essentials.sample_hold` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

The ports and parameters below are the permanent contract. The DSP is implemented (LOGIC-5).

Mode Sample: on each rising edge of `trigger`, `out` takes the value of `in` and holds it until the next edge. Mode Track: `out` follows `in` while `trigger` is high and holds while it is low. `trigger` is high at >= 0.5. After `reset()` the previous trigger is low, so a trigger already high on the first sample counts as a rising edge, and the held value is 0. A non-finite input reads as 0. `out` is clamped to +-16. Each channel holds its own value and edge state. `out` carries the block's channel count. Demo: `demos/default.json` (a slow LFO sampled on clock ticks drives a VCO).

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `in` | input | cv bi | poly | 0 |
| `trigger` | input | gate | poly | 0 |
| `out` | output | cv bi | poly |  |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `mode` | Mode | 0 to 1 | 0 | - | linear | stepped, step 1: 0 = Sample, 1 = Track |

No state is saved beyond the parameters.
