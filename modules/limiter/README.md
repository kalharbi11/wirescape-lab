<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Limiter

Module ID: `essentials.limiter` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.3.

The ports and parameters below are the permanent contract.

The card shows three meters: **IN** (left and right after Input Gain; the part beyond the ceiling line is rust), **GR** (gain reduction, coming down from the right; amber up to 6 dB, rust beyond) and **OUT**. The numbers are peaks held for a second.


Look-ahead peak limiter that links both channels (one gain for both). Look-ahead is fixed at 1 ms. **Latency: `round(0.001 x rate)` samples** (44 at 44.1 kHz, 48 at 48 kHz, 96 at 96 kHz, 192 at 192 kHz; capped at 192, so above 192 kHz the look-ahead is shorter than 1 ms). The engine has no latency compensation, so parallel paths need their own delay. The gain is the running minimum over the look-ahead window, averaged over the same window, so **no output sample exceeds the ceiling**: this is a hard guarantee and there is no final clip. A signal that stays under the ceiling comes out exactly the input delayed by the latency. `gain_reduction` is a unipolar CV output, 0 to 1 for 0 to 24 dB of reduction (linear in dB, clamped), 0 while the gain is 1.

Input Gain is applied before the limiter (0 to 24 dB, glides over about 5 ms). Ceiling is the peak limit (-24 to 0 dB, glides the same way). Release is the time constant of the exponential recovery (1 to 1000 ms); attack is the fixed 1 ms ramp. Non-finite input samples are treated as 0 and samples beyond +-1e6 are clamped.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gain_reduction` | output | cv_uni | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `input_gain` | Input Gain | 0 to 24 | 0 | dB | linear |  |
| `ceiling` | Ceiling | -24 to 0 | -0.3 | dB | linear |  |
| `release` | Release | 1 to 1000 | 50 | ms | log |  |

Tests: with +24 dB input gain, sine, noise and impulse trains never exceed the ceiling (every sample, four rates); a signal below the ceiling comes out exactly delayed by the latency with `gain_reduction` 0. See `DESIGN.md` for the method.

Readouts (display only, never audio): `in_l`, `in_r`, `out_l`, `out_r` are peaks in dBFS (-60 to +30) and `gr` is the reduction in dB (0 to 60). Each holds its peak for 45 ms and then falls with a 120 ms time constant, so a peak shorter than the telemetry interval is still seen.

No state is saved beyond the parameters.
