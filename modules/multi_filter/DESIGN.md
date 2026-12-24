<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Multi Filter: design

Original code. `filter.h` is one side of one voice with no SDK dependency; `dsp.h` holds the controls and the adapter.

## Why a new module
- `essentials.vcf` has permanent outputs `low12` and `low24`; band and high outputs would have to run and be cabled separately, and its
  curve and level are fixed by reference tests. `essentials.ladder` is a low-pass by structure and its cutoff knob is linear.
  `essentials.mix_filter` sums the voices and has no resonance. All three stay as they are, so old patches don't change.
- Projects looked at on 2026-12-17, licence read in each repo:

| Project | Licence | Why not ported |
|---|---|---|
| `surge-synthesizer/sst-filters` `67fcbae` | GPL-3.0-or-later | Best collection, but built around its own four-wide SSE state, coefficient maker and block ramps; one idea used, see below |
| `reales/OB-Xd` `3755925` | now "Freeware", no GPL text in the repo | Not usable from there; the older GPL filter lives on in `sst-filters` |
| `VCVRack/Fundamental` `ce33264`, VCF | GPL-3.0-or-later | A ladder, oversampled; low and high only |
| `bogaudio/BogaudioModules` `656eaae` | GPL-3.0-or-later (code) | Clean stacked biquads, strong on steep slopes, not on colour |
| `mtytel/vital` `636ca0e` | GPL-3.0-or-later | Good sound, tied to its own poly engine |
| `electro-smith/DaisySP` `2c72eaf`, Svf | MIT | Simple Chamberlin filter, cutoff limited to a third of the sample rate |

  A state-variable filter gives all three modes from the same two integrators, needs about 40 lines, and lets us choose the colour.

## Signal flow (per voice and side)
```
in -> drive (antialiased) -> resonant stage -> [second, flat stage at 24 dB] -> out
```
**Filter.** Trapezoidal state-variable filter: A. Simper, "Solving the continuous SVF equations using trapezoidal integration
and equivalent currents" (Cytomic, 2013); V. Zavalishin, *The Art of VA Filter Design*. With `g = tan(pi fc / fs)` and damping `k = 1/Q`:
`high = (x - (k+g) s1 - s2) / (1 + g (g + k))`, `band = g high + s1`, `low = g band + s2`. `tan` is a Pade 5/4 approximation (error below 2e-5 up to
0.45 fs), cheap enough to run per sample, so cutoff modulation has no control-rate steps. States are doubles (20 Hz at 192 kHz).

**One filter, three modes.** Low, band and high are read from the same states, so no mode runs another filter and all cost the same.
Switching fades the three read-outs. The states carry on, so there is no restart. 12 dB skips the second stage; it fades in and out.

**Slope and Q.** At resonance 0: Q 0.707 (12 dB), or 1.307 and 0.541 (24 dB), both Butterworth. Resonance raises the first
stage only, in even steps of log Q up to 25. The second stage stays flat and also smooths the first one's harmonics.

**Self-damping resonance.** `k` grows with `s1^2` (at most by 2), scaled by the resonance knob: quiet notes ring, loud ones are held at about 12 dB of
gain or less. The idea is the diode pair in the OB-Xd filter (Vadim Filatov), read in `sst-filters` `OBXDFilter.h`; our curve is different and no code was copied.
It only ever adds damping, so it can't make the filter less stable.

**Drive.** `u / sqrt(1 + u^2)` with first-order antiderivative antialiasing (J. Parker, V. Zavalishin, E. Le Bivic, "Reducing the Aliasing of
Nonlinear Waveshaping Using Continuous-Time Convolution", DAFx-16). For this curve the quotient is `(u + u1) / (sqrt(1+u^2) + sqrt(1+u1^2))`: no division by
zero, one square root. It averages neighbouring samples, so it dulls the very top a little (about 2 dB at 10 kHz, 48 kHz rate). It fades in over
the first 5 % of the knob; at 0 it is skipped. Level-matched for a 0.5 peak.

**Band level.** Unity at the centre for resonance 0; narrower bands get louder at the centre as `(1/Q)^-0.4`, so pads don't vanish.

**Control rate.** Everything but `cutoff` is read every 16 samples, smoothed with two 6 ms one-poles and ramped in between, on a counter each
voice keeps itself: output is identical for any block size. `pitch` ramps over 16 samples.

**Saving CPU.** While `right` is unpatched and both sides have the same cutoff, only the left side runs. The right side starts from the left
one's state, and stops again when the two have converged (within 1e-9). With constant-zero input and settled states the output is constant zero.

**Drift.** Two smooth random paths per voice (points 4-11 s apart), 70 % shared by both sides and 30 % opposed, up to 1.2 octaves. Ours.

## Tests
`tests.cpp`: closed-form Butterworth curves for each mode and slope at 44.1-192 kHz (0.1 dB), resonance and drive limits, aliasing, every mode and slope
switch and every control step checked for clicks, voices, the one-sided shortcut, tracking, spread, drift, sleep, block sizes, reset, hostile input, no allocation.
