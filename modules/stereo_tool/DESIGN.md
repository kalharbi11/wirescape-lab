<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Stereo Tool design

Original code. The method is proposal 0038 section 3.6 (gain, balance, width, mono, polarity) and the
standard mid/side identity M = (L + R) / 2, S = (L - R) / 2. No paper, cookbook or outside code is used,
so there is no source to cite and no licence entry is needed.

MIX-0 (A260, proposal 0038) fixed the descriptor: ID `essentials.stereo_tool`, every port and parameter,
in order. MIX-6 changed only `dsp.h`, `tests.cpp`, `README.md`, `DESIGN.md` and `demos/**`. The descriptor
and the S0 snapshot are unchanged.

## Method
- **Chain per sample:** gain (10^(dB/20)), balance (L x min(1, 1 - b), R x min(1, 1 + b)), width
  (L' = M + w S, R' = M - w S), mono ((1 - m) x X + m x (L' + R') / 2 on both outputs), then polarity
  (multiplication by 1 - 2 x invert).
- **Exact at neutral settings.** Each stage is written so that its neutral value is exact in IEEE float:
  gain 0 dB is a factor of 1, balance 0 is a factor of 1, width 1 takes the branch that returns the inputs,
  mono 0 gives (1 - 0) x X + 0 x mid = X, and polarity 0 is a factor of 1. So defaults are bit-identical,
  which the tests check with `==`.
- **Width 0** computes M + 0 x S and M - 0 x S, the same value, so L == R exactly.
- **Smoothing.** Each of the seven controls (gain, balance L, balance R, width, mono, invert L, invert R) has
  a one-pole smoother with a 10 ms time constant, coefficient 1 - exp(-1 / (0.010 x rate)) computed once in
  `prepare`. Targets are read per sample, so modulation works at audio rate. A smoother within 1e-9 of its
  target lands exactly on it, so settled values are exact.
- **Priming.** The first sample after `prepare` or `reset` sets every smoother to its target, so there is no
  glide from the defaults after a reset.
- **Gain cache.** The linear gain is recomputed only when the dB value changes.
- **Non-finite safety.** Inputs that are NaN or infinite are read as 0. Any non-finite output is replaced by 0.
  Smoother targets fall back to the default when a parameter value is not finite.
- **Stepped controls.** Mono and the polarity switches are compared with 0.5. Their smoothers make a switch
  a 10 ms crossfade.

## Double state
The smoother values and targets (seven each), and the smoothing coefficient, are `double`. Reason: with
`float` state, a glide toward a target near 16 (gain +24 dB) stalls about 5e-4 short, because the step
`smooth x d` rounds to zero in float at that magnitude. The first test run at 96 kHz caught this. The output is converted to `float` once per sample. The coefficient and targets are computed in
`double` (`std::exp`, `std::pow`) and then stored. No other double state exists; there is no audio state.

## Realtime
- `process` and `reset` do no allocation, locking, I/O or logging. `pow` runs only when the gain value changes.
- Latency: 0 frames.
- CPU is not measured here (MODULE_BUILD_GUIDE:81).
