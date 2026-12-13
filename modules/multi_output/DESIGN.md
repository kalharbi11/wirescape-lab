<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Multi Out design

Original code, based on Output (`modules/output/dsp.h`). Workshop item: multi-output.

## DSP
- Sixteen copies of Output's process step, one per port: `outN` follows `inN`.
  - Each port sets its own channel count, constant flag and frames, so ports never affect each other.
  - A missing input reads as zero/constant, exactly like Output.
- Every input is `WS2_SUM`, like Output's. The engine sums a multi-voice cable into the port's voice channels as it does for Output.
- No parameters. State is a single `u32` version 1, as in Output.
- Realtime: no state, no heap, no allocation, lock, I/O or exceptions in `process`. Up to 16 voices.

## Why
The device output bus can be more than 2 channels. A patch routes each `outN` with `{module, port:"outN", bus_channel}`; Output can only
offer one port. Multi Out gives one module with 16 routable channels.

## Tests (`tests.cpp`)
Per-port passthrough with independent per-port and per-voice values, port independence, unconnected input, CONSTANT propagation,
block sizes 1/17/128, 16 voices, state save/load, zero allocations, and an engine test that routes `out3` and `out5` to two buses.

## Demos
Render cases are stereo, so the demos route two outputs to bus 0/1 (see Quad Pan's DESIGN, LR-14).
