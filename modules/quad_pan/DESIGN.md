<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Quad Pan design

Original code. The brief is the lab Architect's "Quad Pan and 4-channel output" (2026-12-03). It reuses Quad VCA's
lookup-table pattern and its poly/four-output layout.

## DSP
- **Gains.** A 257-point quarter-sine table `sin(p·π/2)` is filled in `prepare`. The gains use linear interpolation, with `cos(t) = table(1 − p)`.
  - The interpolation error is about 5e-6.
  - The corners are exact (table[0] = 0, table[256] = 1).
  - There is no per-sample `sin`/`cos`, which keeps the module portable to Daisy-class hardware.
- **Parameters.** `x` and `y` are clamped to −1..1 per sample.
  - Per-voice parameter rows fall back to channel 0 when they are narrower than the voice count.
  - The host's D7 ramp (about 5 ms) smooths base changes, so the module has no smoothing of its own.
- **Constant path.** When the input and both parameters are constant, all four outputs are marked constant and one frame is processed.
- **Realtime.** No state, no heap, no allocation, lock, I/O or exceptions in `process`. At most 16 voices. No `double` state.

## Tests (`tests.cpp`)
1. Corners
2. Centre
3. Power and the law on a 41×41 grid
4. 1 kHz sine linearity
5. Per-voice independence
6. Audio-rate `y` (monotonic handover)
7. Unconnected input (constant zero)
8. Block sizes 1, 17 and 128 identical
9. 16 voices
10. Zero allocations in every `process` call

## Demos
- `front-pair`: front outputs active.
- `rear-silent-when-front`: rear outputs silent while panned front.
- `left-front-rear-sweep`: an LFO moves `y` between Front L and Rear L.

The demos route two outputs at a time to bus 0/1, because render cases are stereo (LR-14).

## Limitations
- **LR-14.** Live device output is fixed at 2 channels, and render cases write stereo WAVs only. Without the lab
  change, the four corners can be checked in `tests.cpp` but not heard on four speakers. Lab task filed by the owner's
  request (see `LAB_REQUESTS.md` LR-14).
- **Studio.** An Output added in Studio is routed to bus 0+1. A quad patch sets its four `outputs` routes in the JSON.
- **Later (v2, appended parameters with defaults that keep v1 output bit-identical).**
  - `focus`: snap to the nearest corner
  - `rear_iso`: mute the front speakers past a `y` threshold
  - `spread`: blend toward all four speakers equally
  - `distance`: level, low-pass and a send output
