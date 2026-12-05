<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Gate design

Original code (MIX-4, A260, proposal 0038 section 3.4). No outside code is used. The descriptor is the one MIX-0 registered; IDs are permanent.

## Method
1. **Detector.** `d = |sidechain|` when the sidechain is patched, otherwise `max(|L|, |R|)` (right normalled to left). Non-finite samples read as 0. The envelope is a peak follower: `env = max(d, env * a)` with `a = exp(-1 / (0.020 s * rate))`. Attack is instant; the 20 ms release smooths the zero crossings of low tones.
2. **State machine with hysteresis and hold.** `open_level = 10^(threshold / 20)` and `close_level = open_level * 10^(-6/20)`. `env >= open_level` opens and reloads the hold counter. While open, `env >= close_level` reloads the counter; below it the counter counts down `hold` samples, and at 0 the gate closes. Hold therefore starts when the level leaves the hysteresis band, not at the last peak. Fixed 6 dB hysteresis as the proposal specifies.
3. **Gain in dB.** The target is 0 dB when open and `-range` dB when closed. A one-pole moves the gain toward it, with coefficient `exp(-1 / (t * rate))` and `t = attack` when the target is above the gain, `t = release` otherwise. Smoothing in dB is the usual choice for gates and expanders (see Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design", JAES 60(6), 2012, for the dB-domain smoothing idea used in the compressor of the same set). When the gain is within 0.001 dB of the target it snaps to it, so an open gate is exactly 0 dB, the factor is exactly 1.0 and the output equals the input bit for bit. With `range` 0 the target is always 0 dB, giving the same identity from the first sample.
4. **Output.** `out = in * 10^(gain_db / 20)` on both channels with one gain. `gate` is 1 while the state is open (hold included).
5. **Parameters.** `threshold` and `range` pass through a 5 ms one-pole per sample (range snaps to the target within 1e-4 dB so range 0 is exact). `attack` and `release` coefficients are recomputed only when the value changes. `hold` is read when the counter reloads. The first block starts with the gate closed and the gain at `-range`, without a ramp from 0 dB. Non-finite parameters read as the range minimum; others are clamped to their range.

## State
`float` only: envelope, gain (dB), smoothed threshold and range, hold counter, open flag. **No `double` state.** `double` is used only in `prepare()` and when a time coefficient changes. Nothing is saved beyond the parameters. There is no heap, no look-ahead buffer and no latency.

## Tests
`tests.cpp` takes its expected values from formulas in the test (dB conversion, 63% time constants, the 6 dB band), never from `dsp.h`. Every behaviour test runs at 44.1, 48, 96 and 192 kHz.
