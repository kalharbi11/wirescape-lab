<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Mix Filter design

Scaffold: DSP lands in MIX-8.

MIX-0 (A260, proposal 0038) fixes the descriptor: ID `essentials.mix_filter`, every port and parameter, in order. The process function is a stub with no state and no allocation. IDs are permanent. MIX-8 changes only `dsp.h`, `tests.cpp`, `README.md`, `DESIGN.md` and `demos/**`, never the descriptor.
