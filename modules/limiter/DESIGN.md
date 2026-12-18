<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Limiter design

Proposal 0038 (A260) section 3.3. The ports and parameters are the MIX-0 ones and do not change; the readouts were added later for the panel's meters.

## Method
A feed-forward look-ahead peak limiter built from three stages, all on one gain shared by both channels. Let `N = round(0.001 x rate)` (at most 192) and `W = N + 1`.

1. **Required gain.** The input, after the input-gain stage, is delayed by `N` samples. For each incoming sample the linked peak is `p = max(|L|, |R|)` and the required gain is `need = 1` when `p <= ceiling`, otherwise `ceiling x (1 - 4e-7) / p`. The 4e-7 margin absorbs float rounding of the averaged gain and of the final product, so no output sample exceeds the ceiling and the code has no final clip.
2. **Running minimum.** `m[n] = min(need[n-W+1 .. n])`, kept with a monotonic deque (amortised O(1), fixed arrays).
3. **Release follower.** Instant attack, exponential release toward 1: `e[n] = m[n]` if `m[n] < e[n-1]`, else `m + c x (e[n-1] - m)`, with `c = exp(-1 / (release x rate))`. Always `e <= m`.
4. **Attack smoothing.** The applied gain is the moving average of `e` over the last `W` samples. The output sample at `n` is the input of `n - N`, whose `need` lies inside the window of every `m[k]`, `k` in `n-W+1 .. n`; so each `e[k] <= m[k] <= need`, hence the mean is `<= need`. This is the guarantee. The attack therefore ramps over about 1 ms, with no overshoot.

Peak limiting by a running minimum followed by a moving average is the common look-ahead scheme (see for example Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design", JAES 60(6), 2012, for the dB-domain gain computer and release smoothing used in the compressor family). The specific arrangement here was derived from the guarantee above; no outside code was used.

## Details
- **Parameters.** `input_gain` and `ceiling` glide in dB with a one-pole of 5 ms time constant and snap onto the target within 1e-5 dB, so the defaults are exact (`0 dB` gain is exactly 1, and a signal under the ceiling gives `applied == 1.0` and is delayed bit-exactly). The very first sample after `reset()` takes the target values with no glide. While `ceiling` moves, the guarantee holds against the ceiling in force when each sample entered the delay line. `release` is recomputed when it changes.
- **Bounds.** Non-finite input samples become 0 and finite ones are clamped to +-1e6 (about 120 dB over full scale) before gain. A right input that is not patched reads left.
- **gain_reduction.** `-20 log10(applied) / 24`, clamped to 0..1, 0 exactly when `applied == 1`.
- **Latency.** `latency_frames()` reports `N`. The engine has no compensation.
- **Memory.** Fixed `std::array` buffers of 256 entries (enough for 192 kHz plus one); no heap, no allocation in `process`.
- **`double` state.** The release follower `e`, its 256-entry history ring, the running window sum and the release coefficient are `double`. A float follower mis-times long releases at high rates (`1 - c` near the float epsilon). The window sum is an incremental add/subtract; a count of entries below 1 re-seeds it to exactly `W` whenever the window is all ones, so the sum cannot drift into the passthrough state.
- **State.** Nothing is saved beyond the parameters (`save_state` reports unsupported).

## Tests
`tests.cpp` compares against a brute-force model that shares no code with `dsp.h` (direct minimum, direct average, plain `double` math), checks the settled level against the analytic ceiling, the release time constant, exact delay below the ceiling at four rates and three block sizes, linking, non-finite input, `reset()`, block-size independence, parameter jumps, and zero allocation.
