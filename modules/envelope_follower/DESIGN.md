<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Envelope Follower design

Scaffold: DSP lands in MIX-7.

MIX-0 (A260, proposal 0038) fixes the descriptor: ID `essentials.envelope_follower`, every port and parameter, in order. The process function is a stub with no state and no allocation. IDs are permanent. MIX-7 changes only `dsp.h`, `tests.cpp`, `README.md`, `DESIGN.md` and `demos/**`, never the descriptor.
