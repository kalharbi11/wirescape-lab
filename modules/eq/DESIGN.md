<!-- SPDX-License-Identifier: GPL-3.0-only -->
# EQ design

Scaffold: DSP lands in MIX-1.

MIX-0 (A260, proposal 0038) fixes the descriptor: ID `essentials.eq`, every port and parameter, in order. The process function is a stub with no state and no allocation. IDs are permanent. MIX-1 changes only `dsp.h`, `tests.cpp`, `README.md`, `DESIGN.md` and `demos/**`, never the descriptor.
