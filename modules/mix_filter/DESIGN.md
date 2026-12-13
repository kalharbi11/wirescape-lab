<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Mix Filter design

Original code. No code was copied. The coefficient formulas are derived below from the textbook
sources cited here.

## Method

Two cascaded Butterworth-type filters, high-pass then low-pass, each built from second-order sections.

- **Section Qs** (Butterworth, the pole angles of an all-pole prototype): 2nd order, Q = 1/sqrt(2) = 0.70711;
  4th order, Q = 1/(2 cos(pi/8)) = 0.54120 and Q = 1/(2 cos(3 pi/8)) = 1.30656. Source: S. Butterworth,
  "On the Theory of Filter Amplifiers", Experimental Wireless and the Wireless Engineer, 7 (1930).
- **Digitising:** the bilinear transform with frequency prewarping, so the analog corner lands on the
  requested cutoff. Given cutoff f and sample rate fs, K = tan(pi f / fs). Source: Zolzer, *DAFX*, 2nd ed.,
  section 2.3 (bilinear transform). Coefficients for one section with quality q:
  - norm = 1 / (1 + K/q + K^2)
  - high-pass: b0 = norm, b1 = -2 norm, b2 = norm
  - low-pass: b0 = K^2 norm, b1 = 2 K^2 norm, b2 = K^2 norm
  - a1 = 2 (K^2 - 1) norm, a2 = (1 - K/q + K^2) norm
  These follow from H(s) = s^2/D(s) or wc^2/D(s) with D(s) = s^2 + (wc/q) s + wc^2, substituted with
  s = c (1 - z^-1)/(1 + z^-1), c = wc / K, and normalised.
- **Cutoff clamp:** f is clamped to 0.45 x fs before K is computed. The low end is the parameter range: HP from
  20 Hz, LP from 40 Hz (lowered from 1000 Hz so a sub feed, about 90 Hz, fits). At 40 Hz and 96 kHz, K is about
  1.3e-3 and the poles sit about 1e-3 to 2.4e-3 inside the unit circle; the double-precision TDF-II sections stay well
  conditioned there (`test_low_lp_40_stable`).
- **Structure:** transposed direct form II, one biquad per section. While either filter is
  active, each filter runs both of its sections, so their state stays warm when `slope` switches; the outputs
  select the section outputs. While both filters are bypassed (both mixes 0) the eight biquads are skipped and
  all their state is cleared, so a filter that enters starts from rest.

## Bypass, entry band and smoothing

- The control is `log(f)` (natural log, double). Each sample it moves toward the target by a one-pole
  with alpha = 1 - exp(-1 / (0.005 fs)), a 5 ms time constant, and snaps to the target when within 1e-9.
- Bypass: the high-pass is exact (dry, bit-identical) when its smoothed log frequency is at or below
  log(20); the low-pass is exact at or above log(20000). Within the entry band, 5% above 20 Hz and below
  20 kHz (kFade = ln 1.05), the wet output is mixed in linearly in log frequency:
  `mix = clamp((log f - log f_min) / ln 1.05, 0, 1)`. The entry band scales the start-up transient of a filter
  entering from rest (`test_bypass_entry_is_quiet`). Reason: without the band, a 20 kHz low-pass (20 degrees
  of phase at 5 kHz) would step the output when it switches in; the test `test_sweep_has_no_steps` checks this.
- Coefficients are redesigned only when a smoothed frequency or `slope` changes. A constant patch
  computes them once.
- The `tan` and `exp` calls run only on redesign, never on a steady block.

## State and the `double` rule

Nothing is saved beyond the parameters (no `save_state`). Internal state, all `double`:

- per channel, per section: two transposed-DF-II delay values (`z1`, `z2`), 4 sections x 2 channels = 16 doubles;
- per filter section: five coefficients (`b0`, `b1`, `b2`, `a1`, `a2`), 4 sections = 20 doubles;
- smoothing: the log frequencies `hp_log_`, `lp_log_`, their targets, the design points `hp_design_`,
  `lp_design_`, and the cached param values (`float`).

`double` is used because a 20 Hz high-pass at 192 kHz has poles near z = 1, where float coefficients lose
precision. `reset()` clears all of the state.

## Non-finite and extremes

Non-finite input samples are read as 0. A non-finite output (not reachable with stable coefficients, but
guarded) resets that channel. The output is clamped to the float range before the cast. Out-of-range or
non-finite parameter values are clamped to the range, and a non-finite frequency falls back to its bypass value.

## Latency

Zero. Recursive filters add no delay.

## Tests

The reference in `tests.cpp` is written separately from this file. It multiplies out the analog section
polynomials by hand in the bilinear variable, and it checks the magnitude against the closed form
`|H| = 1 / |1 - W^2 + jW/q|` (high-pass numerator W^2), with W = tan(pi f / fs) / tan(pi fc / fs). The
gains are read by a lock-in on a sine, after 0.5 s of settling, over 50 periods.

## Known limit

The octave-rolloff row holds to 1 dB only where the bilinear warp of the octave point is small. Above about
2 kHz at 44.1 kHz the octave point is warped, and the rolloff at 2 fc is short of nominal (about 1.8 dB at a
4 kHz corner at 44.1 kHz). Prewarping keeps the -3 dB point exact; it cannot also keep the octave exact.
