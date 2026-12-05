<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sample & Hold

Module ID: `essentials.sample_hold` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: scaffold (LOGIC-0).** The ports and parameters below are the permanent contract. The DSP is a stub (every output is 0) until LOGIC-5.

On a rising edge of `trigger`, `out` takes the value of `in` and holds it. Mode Sample holds until the next trigger; Track follows `in` while the trigger is high and holds when it falls.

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
