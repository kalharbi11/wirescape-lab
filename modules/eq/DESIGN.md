<!-- SPDX-License-Identifier: GPL-3.0-only -->
# EQ design

`essentials.eq` (A260, proposal 0038 section 3.1). The descriptor was fixed by MIX-0 and is not changed here; IDs are permanent.

## Method
Three biquads in series per channel, then output gain:
1. low shelf, shelf slope S = 1 (`low_freq`, `low_gain`);
2. peaking band (`mid_freq`, `mid_gain`, `mid_q`);
3. high shelf, S = 1 (`high_freq`, `high_gain`);
4. `output` gain in dB.

The coefficients are the shelf and peaking formulas of Robert Bristow-Johnson, "Cookbook formulae for audio EQ biquad filters" (Audio EQ Cookbook), with A = 10^(dB/40), w0 = 2 pi f / fs, and alpha = sin(w0)/2 * sqrt(2) for the shelves at S = 1 and sin(w0)/(2Q) for the peak. They are the analog prototypes mapped with the bilinear transform with the centre/corner frequency pre-warped. They are written out in `dsp.h` from the published formulas; no code was copied.

## Structure
- **Direct form I** in `double`. Its history is input and output samples, so changing coefficients while the signal runs leaves a consistent state (a transposed form II state is not, and is known to click under modulation).
- **Exact bypass.** A band whose smoothed gain is exactly 0 dB is skipped. Its history keeps following the signal, so switching it back on is seamless. With all bands at 0 dB and output at 0 dB the output equals the input bit for bit.
- **Settled fast path.** A block in which every parameter is CONSTANT and equal to the value already applied, nothing is still smoothing, every band is bypassed and the output gain is unity is copied whole: the input (non-finite samples as 0) goes straight to the output, and each band's history is set to the last two input samples, exactly as the per-sample loop would leave it. At the default parameters this makes the EQ no more expensive than the MIX-0 passthrough stub (the M1 paired Instruction rows `module/essentials.eq/*` stay within +1 %). `tests.cpp` checks the fast path against the per-sample loop bit for bit, including a band switching on after a bypassed stretch.
- **Smoothing.** The 8 parameters are smoothed per sample with a one-pole filter, time constant 5 ms at every rate, in the domain that is linear to the ear: ln(Hz) for frequencies, dB for gains, ln(Q). The smoothed value snaps to the target when within 1e-5, which also gives the exact 0 dB. Coefficients of a band are recomputed only on samples where one of its smoothed parameters moved (and once at the first block), not per block and not at rest. Raw parameter reads are cached, so the logarithm is taken only when a value changes.
- **Safety.** Non-finite input samples read as 0. Frequencies clamp to 0.45 x rate. A result that is not finite or exceeds 3e38 clears that channel's history and outputs 0. Tiny results (below 1e-30) flush to 0 so there are no denormals.
- **No heap**, no allocation in `process`.

## State
All filter history is `double` (per channel, per band: x1, x2, y1, y2), and so are the coefficients, the smoothed parameters and the output gain. Nothing is saved: the parameters are the whole saved state. `reset()` clears the history, the smoothing and the parameter cache; the next block starts from the current parameter values with no glide.

## Tests
`tests.cpp` evaluates the reference response from the analog prototypes in `long double` complex arithmetic with the bilinear map `s -> j tan(w/2)/tan(w0/2)`, a different route from the digital coefficients in `dsp.h`.
