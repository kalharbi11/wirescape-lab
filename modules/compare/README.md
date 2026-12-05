<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Compare

Module ID: `essentials.compare` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: scaffold (LOGIC-0).** The ports and parameters below are the permanent contract. The DSP is a stub (every output is 0) until LOGIC-1.

`greater` turns on when a - b > `threshold` + `hysteresis`/2 and turns off when a - b < `threshold` - `hysteresis`/2; between the two it holds its state. `hysteresis` is the total band width, centred on `threshold`. `less` is always the complement of `greater`, so exactly one of the two is high on every sample. With `hysteresis` 0, `greater` is strict `>`. Gate outputs are exactly 0.0 or 1.0. A non-finite input reads as 0. Details: proposal 0039 section 8.1.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | cv bi | poly | 0 |
| `b` | input | cv bi | poly | 0 |
| `greater` | output | gate | poly |  |
| `less` | output | gate | poly |  |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `threshold` | Threshold | -1 to 1 | 0 | - | linear |  |
| `hysteresis` | Hysteresis | 0 to 0.5 | 0.01 | - | linear |  |

No state is saved beyond the parameters.
