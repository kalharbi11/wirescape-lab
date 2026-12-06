<!-- SPDX-License-Identifier: GPL-3.0-only -->
# A/B Switch

Module ID: `essentials.ab_switch` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: implemented (LOGIC-6).** The ports and parameters below are the permanent contract.

Passes `a` or `b` to `out`; unpatched inputs read 0 and the output has the block's channel count. Mode Gate: `select` low chooses A, high (>= 0.5) chooses B. Mode Toggle: each rising edge of `select` flips the choice; after `reset()` the previous `select` is low, so an input already high on the first sample counts as an edge, and `reset()` chooses A. `fade` (ms, 0 switches on the sample) crossfades linearly. At rest the output is bit-identical to the chosen input. The fade is `round(fade * sample rate / 1000)` samples (at least 1 when fade > 0): the output leaves the old side on the edge sample and is exactly the new side that many samples later. A non-finite input reads as 0. Details: proposal 0039 section 8.1.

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

Demo: `demos/default.json` switches between two VCOs (220 Hz and 330 Hz) on a 2 Hz clock gate with a 5 ms fade.
