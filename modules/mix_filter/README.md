<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Mix Filter

Module ID: `essentials.mix_filter` (ABI 2, version 1). Category: Filter. Proposal 0038 (A260), section 3.8.

**Status: DSP landed (MIX-8).** The ports, parameters, ranges and defaults are the permanent contract from MIX-0 and are unchanged.

A Butterworth high-pass and low-pass in series, for cleanup. `slope`: 0 is 12 dB/oct (one biquad per filter, Q 0.7071), 1 is 24 dB/oct (two biquads per filter, Q 0.5412 and 1.3066). Passthrough at defaults: at `hp_freq` 20 Hz and `lp_freq` 20000 Hz both filters are bypassed, and the outputs equal the inputs bit for bit (`==`), with `right` normalled to `left`.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `hp_freq` | HP Freq | 20 to 2000 | 20 | Hz | log | at 20 Hz the high-pass is bypassed |
| `lp_freq` | LP Freq | 40 to 20000 | 20000 | Hz | log | at 20000 Hz the low-pass is bypassed; down to 40 Hz for a sub feed |
| `slope` | Slope | 0 to 1 | 0 | - | linear | stepped: 0 12 dB, 1 24 dB |

## Behaviour

- **Latency:** none. The filters are recursive and add no delay.
- **Smoothing:** the two frequencies are smoothed in log frequency with a 5 ms one-pole, so a sweep is continuous and a sine sweep shows no step larger than the input's own step. The smoothing snaps to the target within 1e-9 (log units), so the bypass is exact once the knob stops.
- **Entry band:** the filter enters over the first 5% above the HP minimum (20 to 21 Hz) and below the LP maximum (19 to 20 kHz), linearly in log frequency. Its output is mixed in with the dry signal across that band. Without this band the LP at 20 kHz, which has about 20 degrees of phase at 5 kHz, would step the output as it switched in. Above 21 Hz, and below 19.05 kHz, the response is the full filter.
- **Cutoff limit:** the coefficients are computed for cutoffs at most 0.45 times the sample rate.
- **Slope** is a stepped choice. Changing it changes the stage Q at once, so a switch is not smoothed.
- **Non-finite input** is treated as 0 for the filter, so the output stays finite. A full-scale finite input does not overflow.
- **Accuracy:** -3 dB at the corner is exact (prewarped design). The octave rolloff lands within 1 dB of 12 or 24 dB for corners up to 2 kHz at 44.1 kHz and above. Above that the bilinear warp of the octave point grows: at a 4 kHz corner at 44.1 kHz the octave point is about 1.8 dB short of nominal.

## State

Nothing is saved beyond the parameters. The internal `double` state is listed in `DESIGN.md`.

## Tests

`tests.cpp` runs at 44.1, 48, 96 and 192 kHz: the defaults passthrough (`==`) for each slope and both `right` modes; `right` normalling; output against an independent reference across block sizes 1, 7, 128 and 256; -3 dB at the corner within 0.3 dB for HP 100, 1000 and 2000 Hz and LP 40, 90, 1000 and 2000 Hz; LP 90 Hz attenuation at 500 Hz (at least 29 or 59 dB, closed form within 0.1 dB); LP 40 Hz at 24 dB/oct stable (10 s of noise bounded, tail decays, unity DC); the octave rolloff within 1 dB of 12 or 24 dB; closed-form Butterworth magnitude within 0.05 dB; frame-count invariance; reset; CONSTANT inputs; extremes; non-finite input; a sweep with no step larger than the input's; and no allocation on every process call.

## Demo

`demos/default.json`: a sawtooth note through the module at 80 Hz to 3 kHz, slope 1.
