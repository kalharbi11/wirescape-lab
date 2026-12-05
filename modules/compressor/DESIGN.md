<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Compressor design

Proposal 0038 (A260) section 3.2. The descriptor was fixed by MIX-0 and is unchanged; IDs are permanent.

## Method
1. **Detector.** Level = max(|L|, |R|) (right normalled to left), or |sidechain| when it is patched. Non-finite samples read as 0. Converted to dB with a floor at 1e-9 (-180 dB).
2. **Gain computer.** Static compression curve with a quadratic soft knee, Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis", JAES 60(6), 2012, eq. 4. The code computes the reduction x - y directly: 0 below `T - W/2`, `(1 - 1/R)(x - T + W/2)^2 / (2W)` inside the knee, `(1 - 1/R)(x - T)` above it. Knees under 1e-4 dB use the hard branch.
3. **Smoothing.** The "decoupled" peak detector of the same paper, applied to the reduction in dB: a release stage `held = max(target, rel*held + (1-rel)*target)` followed by an attack stage `red = att*red + (1-att)*held`, with `coef = exp(-1/(t*fs))`. The release stage holds peaks, so a sine settles on its peak level instead of rippling at twice its frequency. A step reaches 63% after the attack time and decays to 37% after the release time. Coefficients are recomputed only when the attack or release value changes.
4. **Gain.** `10^(-red/20)` times makeup, then a dry/wet blend by `mix`. The output is `l*(gain*mix) + l*(1-mix)`, which is exactly `l*gain` at mix 1 and exactly `l` at mix 0.
5. **CV.** `gain_reduction = clamp(red / 24, 0, 1)`.
6. **Parameter smoothing.** Threshold, ratio, knee, makeup and mix pass through a one-pole smoother of 5 ms, snapped to the target when within 1e-6. The first block after `prepare()` or `reset()` starts at the target values.

Sources: the paper above only. No outside code was copied.

## State
- `held_` and `reduction_` are `double` (dB of reduction), flushed to 0 below 1e-12 so the release tail does not reach denormals.
- Five `float` parameter smoothers, the cached attack and release coefficients (`double`), and a primed flag. Nothing is saved beyond the parameters. No heap, no OS calls.
