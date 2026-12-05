<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Envelope Follower design

MIX-7 (A260, proposal 0038 section 3.7). The descriptor is the MIX-0 descriptor and is unchanged: ID
`essentials.envelope_follower`, every port and parameter, in order. IDs are permanent.

**Original code.** No outside source was copied. The method is the textbook one-pole ballistics form
(`c = 1 - exp(-1 / (tau * rate))`) and a peak hold with an attack smoother. There is no paper or cookbook
formula to cite.

## Method

Mono input `in`, no audio output. Both detector chains run every sample, and `mode` chooses between them.

1. **Level.** Peak: `a = |x|`. RMS: `m += c_w (x^2 - m)` with a fixed 5 ms window (`c_w` from
   `tau_w = 5 ms`), then `a = sqrt(m)`. The 5 ms window is what keeps the 2 kHz ripple of a 1 kHz sine out of
   the RMS reading: about 0.8 % after the square root.
2. **Release hold.** `h = a` when `a > h` (instant attack), otherwise `h += c_r (a - h)`, with `c_r` from the
   Release knob. Instant attack makes the peak reading exact (a sine settles to its amplitude); the release
   knob sets how long the hold takes to fall.
3. **Attack smoother.** `e = e + c_a (h - e)` while `h > e`, otherwise `e = h`. `c_a` comes from the Attack
   knob. Falls follow the hold exactly, so the release time constant is the knob, and a rise is smoothed by
   the attack.
4. **Mode.** `b += c_m (mode - b)` with `c_m` for 10 ms. The level is `e_peak (1 - b) + e_rms b`. Mode 0 is
   bit-exact peak (`b` stays 0). Mode changes crossfade without a step.
5. **Gain and output.** `out = clamp(level * 10^(gain/20), 0, 1)`. `gate = out > threshold ? 1 : 0`.

Time constants are in samples: a step reaches 63 % after `attack_ms * rate / 1000` samples, and a release
falls to 37 % after `release_ms * rate / 1000` samples.

## Numeric types and state

- **Coefficients** are computed in `double` (`-expm1(-1000 / (ms * rate))`) and stored as `float`. This is
  what keeps a 5000 ms release accurate at 192 kHz, where `1 - c` is about 1e-6.
- **Configuration** `rate_` is a `double`. It is set in `prepare` and is not state.
- **Audio state** is `float` only: the RMS window, the two holds, the two smoothers, the mode blend.
  Saved state is nothing beyond the parameters. `reset()` zeroes all of it.
- Decaying state is flushed to zero below 1e-30, away from denormals.

## Inputs and parameter handling

- **Non-finite input** reads as 0. **Input magnitude** is clamped to 1e4, so the squared window stays finite.
  The output is therefore always finite and in [0, 1].
- **Non-finite parameter** values fall back to the default, and every parameter is clamped to its range
  before use.
- **Coefficient cache.** Coefficients are recomputed only when the attack or release value changes, and the
  gain conversion only when the gain changes. Each parameter is read per sample, so a modulated knob moves
  smoothly and nothing is stepped per block.

## Known floor

A float state stalls about 2e-6 short of a constant target, because the attack step falls below one ulp.
That is about -110 dBFS. The CONSTANT-input test allows 2e-5 for this reason.

## Latency

None. The module has no look-ahead and no delay line, so the output is aligned with the input.

## Tests

`tests.cpp` covers every 3.7 row and the section 2 rows, with the reference written independently in double
from the formulas above. It also runs the build-guide matrix: rates 44.1, 48, 96 and 192 kHz, frame sizes
1, 17 and 256 (exact equality across block sizes), reset recovery, CONSTANT and unpatched inputs, extremes,
non-finite input and knobs, a per-sample gain sweep, a mode switch, and no allocation in `process`.
