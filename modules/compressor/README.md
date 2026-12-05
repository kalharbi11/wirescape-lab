<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Compressor

Module ID: `essentials.compressor` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.2.

Feed-forward compressor with a peak detector that links both channels (one gain for both) and a soft knee (Giannoulis, Massberg and Reiss 2012, eq. 4). Attack and release are smoothed in the dB domain. When `sidechain` is patched, the detector reads it instead of max(|L|, |R|). `gain_reduction` is a unipolar CV output, 0 to 1 for 0 to 24 dB of reduction, linear in dB (clamped at 1 beyond 24 dB). Patch it into Monitor or another module to watch or use it.

Behaviour:
- An unpatched `right` reads `left` (dual mono). The same gain is applied to both sides.
- Threshold, ratio, knee, makeup and mix glide over about 5 ms, so a knob sweep does not zipper. Attack and release set the smoothing times directly.
- Attack is the time for the gain reduction to cover 63% of a sudden step; release is the time to fall to 37%.
- `mix` blends the dry input with the compressed, made-up signal (parallel compression). At `mix` 0 the output equals the input exactly.
- The defaults are not a passthrough: a signal above -18 dB is compressed. At `ratio` 1 and `makeup` 0 the output equals the input.
- Non-finite input (NaN, infinity) is read as 0, and the output is always finite.
- No latency: there is no look-ahead, so the first samples of a transient pass before the attack catches up.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `sidechain` | input | audio | sum | 0 |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gain_reduction` | output | cv_uni | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `threshold` | Threshold | -60 to 0 | -18 | dB | linear |  |
| `ratio` | Ratio | 1 to 20 | 4 | - | log |  |
| `attack` | Attack | 0.1 to 100 | 10 | ms | log |  |
| `release` | Release | 10 to 2000 | 150 | ms | log |  |
| `knee` | Knee | 0 to 12 | 6 | dB | linear |  |
| `makeup` | Makeup | 0 to 24 | 0 | dB | linear |  |
| `mix` | Mix | 0 to 1 | 1 | - | linear |  |

Tests: the settled static curve for sines from -60 to 0 dBFS is within 0.5 dB of the formula at 44.1, 48, 96 and 192 kHz; ratio 1 is the identity; attack to 63% and release to 37% are within 10% of the knobs; the sidechain takes over detection; `gain_reduction` matches the applied gain; results do not depend on the block size; `reset()` restores the start state; extremes and non-finite input stay finite; no allocation.

No state is saved beyond the parameters.
