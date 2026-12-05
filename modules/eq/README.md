<!-- SPDX-License-Identifier: GPL-3.0-only -->
# EQ

Module ID: `essentials.eq` (ABI 2, version 1). Category: Filter. Proposal 0038 (A260), section 3.1.

Three bands with RBJ cookbook biquads: a low shelf (S = 1), a peaking mid band and a high shelf, followed by output gain. A band whose gain is exactly 0 dB is bypassed exactly, so at the default parameters the output is bit-identical to the input. Passthrough at defaults.

Behaviour:
- Stereo bus. The two channels are filtered independently with the same settings. An unpatched `right` input reads `left`, so a mono source gives dual mono.
- Frequencies are clamped to 0.45 x the sample rate (the 20 kHz default range of `high_freq` is therefore lower at 44.1 kHz, 19.8 kHz). Out-of-range parameter values clamp to the range; a non-finite parameter value reads as its default.
- Parameter changes are smoothed with a 5 ms one-pole filter (in dB for gains, in log units for frequency and Q), so sweeps do not zipper. A gain smoothed to exactly 0 dB snaps to 0 and the band is bypassed again.
- Non-finite input (NaN, infinity) is treated as 0; the output is always finite. The output clears its filter history if a result would overflow a float.
- Latency: none (0 samples). The filters are minimum phase.
- Gain range: each band is plus or minus 18 dB, output plus or minus 24 dB, so the largest boost is about +78 dB when all four are at maximum. The module does not limit; put a limiter after it.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `low_freq` | Low Freq | 20 to 1000 | 100 | Hz | log |  |
| `low_gain` | Low Gain | -18 to 18 | 0 | dB | linear |  |
| `mid_freq` | Mid Freq | 100 to 10000 | 1000 | Hz | log |  |
| `mid_gain` | Mid Gain | -18 to 18 | 0 | dB | linear |  |
| `mid_q` | Mid Q | 0.3 to 8 | 0.7 | - | log |  |
| `high_freq` | High Freq | 1000 to 20000 | 8000 | Hz | log |  |
| `high_gain` | High Gain | -18 to 18 | 0 | dB | linear |  |
| `output` | Output | -24 to 24 | 0 | dB | linear |  |

Tests (`tests.cpp`, run at 44.1, 48, 96 and 192 kHz): bit-identical passthrough at defaults for several block sizes; magnitude within 0.5 dB of an independently written analytic response at 9 frequencies for three settings; shelf and peak landmarks; stable at all 256 corner combinations of the parameters, with random hops between them; non-finite input and parameters; reset repeatability; block-size independence; CONSTANT inputs; smoothing step bound; coefficients recomputed only when a parameter changes; no allocation in `process`.

Demo: `demos/default.json` runs a VCO through a VCA into the EQ with a low and high boost and a mid dip.

No state is saved beyond the parameters.
