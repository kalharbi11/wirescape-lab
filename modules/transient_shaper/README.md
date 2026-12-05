<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Transient Shaper

Module ID: `essentials.transient_shaper` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.9.

Two linked envelope followers watch the louder of the two channels: fast (1 ms attack, 20 ms release) and slow (20 ms attack, 200 ms release). Their difference in dB, `fast - slow`, says whether the signal is in an onset (large and positive) or in its body and tail (zero or negative).

- **Attack** scales a gain that grows with the difference, from 0 dB at 0 dB difference to full at 24 dB. +1 gives up to +12 dB on an onset, -1 up to -12 dB.
- **Sustain** scales a gain that fades out as the difference grows, full at 0 dB or below and gone at 6 dB. +1 gives +12 dB on the body and tail, -1 gives -12 dB.
- **Output** is a plain gain, -24 to +24 dB.

One gain applies to both channels, so the stereo image does not move. An unpatched `right` reads `left`. At Attack 0, Sustain 0 and Output 0 the gain factor is exactly 1 and the outputs are bit-identical to the inputs. Control changes are smoothed (5 ms). Non-finite input samples are treated as 0. There is no latency and no look-ahead.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `attack` | Attack | -1 to 1 | 0 | - | linear | +-12 dB on onsets |
| `sustain` | Sustain | -1 to 1 | 0 | - | linear | +-12 dB on body and tail |
| `output` | Output | -24 to 24 | 0 | dB | linear |  |

Tests (`tests.cpp`, at 44.1, 48, 96 and 192 kHz): attack +1 raises the first 5 ms of a drum-like burst by 6 to 12 dB and leaves its tail within 1 dB; sustain -1 lowers the tail and not the onset; 0 and 0 is the identity. The same file checks the output against an independent double-precision model, block-size independence, non-finite input, reset and no allocation.

No state is saved beyond the parameters.
