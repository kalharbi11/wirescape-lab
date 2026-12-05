<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Min/Max design

Scaffold: DSP in LOGIC-3.

LOGIC-0 (A274, proposal 0039) fixes the descriptor: ID `essentials.min_max`, every port and parameter, in order. The process function is a stub with no state and no allocation (every output is 0). IDs are permanent. LOGIC-3 changes only `dsp.h`, `core.h`, `tests.cpp`, `README.md` and `DESIGN.md`, never the descriptor.
