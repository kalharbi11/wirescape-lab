<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Arithmetic

Module ID: `essentials.arithmetic` (ABI 2, version 1). Category: Logic & Math. Proposal 0039 (A274), section 8.1.

`sum` is A + B, `difference` is A - B and `product` is A x B, per sample, on every channel of the block.
Stateless: each output sample depends only on the input samples of that instant.

- **Unpatched `b`:** `b` has no connection, so `sum` and `difference` use its unpatched value 0. `product` counts
  `b` as 1, so it passes `a` bit-identically (while `a` is within +-16).
- **Clamp:** all three outputs are clamped to +-16.
- **Non-finite input:** a NaN or infinite `a` or `b` reads as 0.
- **Channels:** outputs carry the block's channel count. A mono input broadcasts across the block's channels.
- **Reset:** nothing to reset; output after `reset()` matches output before it for the same input.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | cv bi | poly | 0 |
| `b` | input | cv bi | poly | 0 |
| `sum` | output | cv bi | poly |  |
| `difference` | output | cv bi | poly |  |
| `product` | output | cv bi | poly |  |

Parameters: none.

No state is saved beyond the parameters: `save_state` writes a version word (1) only.

Demo: `demos/default.json` multiplies a 220 Hz VCO by a 2 Hz LFO (`product` into `b`) for amplitude modulation.
