<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Saturator design

Original code (MIX-5, A260, proposal 0038 section 3.5). The descriptor is fixed by MIX-0.

## Method
- **Oversampling.** A fixed 47-tap linear-phase half-band FIR, used for both the 2x interpolator and the 2x decimator. Taps: `h[d] = 0.5 sinc(d/2) w[d]` for odd offsets `d` from the centre (the even offsets are zero), centre `0.5`, with `w` a Kaiser window, beta 8 (about 80 dB stopband; Kaiser, "Nonrecursive digital filter design", 1974; the half-band form is in Vaidyanathan, *Multirate Systems and Filter Banks*, 1993). The taps are scaled once so their sum is exactly 1. Because only the even-offset taps and the centre are non-zero, the polyphase form needs 24 multiplies per phase: the odd output phase of the interpolator is a pure delay of 11 samples, and the decimator reads the odd phase through a 12-sample delay. Total group delay is 23 base-rate samples at any rate, so the dry path is a 23-sample delay and `mix` 0 is exact.
- **Shapers.** Soft is `tanh`. Hard is a clamp to +-1. Warm is `(tanh(u + 0.25) - tanh(0.25)) / (1 - tanh(0.25)^2)`, which is 0 at 0 and has unit slope there; its DC offset on a periodic input is removed by a one-pole high-pass `y = x - x1 + R y1`, `R = 1 - 2 pi 10 / (2 fs)` (10 Hz at the oversampled rate), run only while Warm is audible. Shape changes crossfade for 5 ms.
- **Tone.** A one-pole low-pass at 1 kHz (`a = 1 - exp(-2 pi 1000 / fs)`, f clamped to 0.45 fs) splits the signal: `y = lo * lp + hi * (x - lp)`, with `lo = 10^(-6 tone / 20)` and `hi = 10^(6 tone / 20)`. Lows and highs move in opposite directions, giving a tilt that crosses unity gain near 1 kHz.
- **Smoothing.** Drive and output are smoothed in dB, tone and mix in their own units, with a 10 ms one-pole; a smoother snaps to its target within 1e-5, so settled values are exact (mix 0 is bit-identical dry). Gains are recomputed only when the smoothed value changes.
- **Safety.** Non-finite input samples read as 0; input is clamped to +-1e6 so no FIR sum can overflow; non-finite parameter values keep the previous value; the output is checked finite. State is flushed below 1e-30 against denormals. No allocation, no locks, no `double` state (coefficients are computed in `double` in `prepare` and stored as `float`).

## Known limit
2x oversampling does not remove all aliasing from a heavily clipped signal. Measured with a 5 kHz sine at 48 kHz, drive 36 dB, worst non-harmonic bin (10 Hz resolution): peak 0.005 about -103 dBFS (Soft); 0.01 about -74 (Soft), -152 (Hard), -78 (Warm); 0.02 about -50 (Soft), -38 (Hard); 0.1 about -24; full scale about -22.7 dBFS. The 0038 section 3.5 row (-60 dBFS) names no input level, so `tests.cpp` asserts it at a peak of 0.01 and asserts only -20 dBFS at full scale. Meeting -60 dBFS at full scale needs 4x or higher oversampling or antiderivative anti-aliasing, a change to the specified method; it is left to the Lead.

## Tests
`tests.cpp` carries its own reference model: explicit zero-stuffing, direct convolution with a half-band built through `std::cyl_bessel_i`, all in `double`, compared with the module within 3e-5.
