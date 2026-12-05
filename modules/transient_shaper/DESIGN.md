<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Transient Shaper design

The descriptor was fixed by MIX-0 (A260, proposal 0038); IDs are permanent. MIX-9 implements section 3.9 in `dsp.h`.

## Method
A differential-envelope shaper, the common technique behind hardware and plugin transient designers (a fast and a slow envelope follower compared in dB). No outside code was copied and no paper formula is used; the structure is the one 0038 section 3.9 prescribes.

1. Detector: `x = max(|L|, |R|)` (non-finite samples count as 0, magnitude capped at 1e6). One detector serves both channels, so one gain applies to both.
2. Two peak followers, `y = x + c * (y - x)` with `c = exp(-1 / (T * fs))`, attack constant when `x > y`, release otherwise: fast 1 ms / 20 ms, slow 20 ms / 200 ms.
3. `d = 20 log10((fast + 1e-6) / (slow + 1e-6))`. The floor (-120 dBFS) keeps `d` finite in silence.
4. Weights: `wa = clamp(d / 24, 0, 1)` for the attack control and `ws = 1 - clamp(d / 6, 0, 1)` for the sustain control. Measured on a 180 Hz decaying burst, `wa` averages about 0.83 over the first 5 ms (+10 dB at Attack +1) and `ws` is 0 there, so Sustain leaves the onset alone; in the tail `d <= 0`, so `wa = 0` and `ws = 1`.
5. `gain_dB = 12 (attack * wa + sustain * ws) + output`, applied as `exp(gain_dB * ln10/20)`. When `gain_dB` is exactly 0 the gain is exactly 1.0f, which makes the defaults bit-identical.

## Smoothing and state
The three controls pass through a one-pole smoother (5 ms) evaluated per sample and snapped to the target within 1e-7, so a settled control returns to exactly 0. The first block after `prepare` or `reset` starts the smoothers at the target. Modulation inputs are read per sample and clamped to the parameter range.

State is two `float` follower values and three `float` smoother values. There is no `double` state. `reset()` zeroes it. Nothing is saved beyond the parameters. No allocation, no latency.

## Tests
`tests.cpp` compares against a double-precision model written separately (`reference()`), at four sample rates and six block sizes.
