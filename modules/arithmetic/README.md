<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Arithmetic

Module ID: `essentials.arithmetic` (ABI 2, version 1). Category: Utility. Proposal 0039 (A274), section 8.1.

**Status: scaffold (LOGIC-0).** The ports and parameters below are the permanent contract. The DSP is a stub (every output is 0) until LOGIC-4.

`sum` is A + B, `difference` is A - B and `product` is A x B, per sample. An unconnected `b` (no `WS2_CONNECTED`) counts as 1 for `product`, so it passes `a` bit-identically. All three outputs are clamped to +-16. A non-finite input reads as 0. Details: proposal 0039 section 8.1.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `a` | input | cv bi | poly | 0 |
| `b` | input | cv bi | poly | 0 |
| `sum` | output | cv bi | poly |  |
| `difference` | output | cv bi | poly |  |
| `product` | output | cv bi | poly |  |

Parameters: none.

No state is saved beyond the parameters.
