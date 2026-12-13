<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Compare

Module ID: `essentials.compare` (ABI 2, version 1). Category: Logic & Math. Proposal 0039 (A274), section 8.1.

**Status: implemented (LOGIC-1).** The ports and parameters below are the permanent contract.

`greater` turns on when a - b > `threshold` + `hysteresis`/2 and turns off when a - b < `threshold` - `hysteresis`/2; between the two it holds its state. `hysteresis` is the total band width, centred on `threshold`. `less` is always the complement of `greater`, so exactly one of the two is high on every sample. With `hysteresis` 0, `greater` is strict `>` (a - b equal to `threshold` is low). Landing exactly on a band edge holds the state. After a reset `greater` starts low. Each polyphonic voice has its own state; outputs carry the block's channel count. Gate outputs are exactly 0.0 or 1.0. A non-finite input (or parameter) reads as 0. Details: proposal 0039 section 8.1.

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

Demo: `demos/default.json` runs an LFO into `a`; `greater` opens a VCA on a VCO, so a tone gates on and off with the LFO's sign (hysteresis keeps it from chattering).
