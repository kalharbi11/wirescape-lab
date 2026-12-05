<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sample & Hold design

Scaffold: DSP in LOGIC-5.

LOGIC-0 (A274, proposal 0039) fixes the descriptor: ID `essentials.sample_hold`, every port and parameter, in order. The process function is a stub with no state and no allocation (every output is 0). IDs are permanent. LOGIC-5 changes only `dsp.h`, `core.h`, `tests.cpp`, `README.md` and `DESIGN.md`, never the descriptor.
