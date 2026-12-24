<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Shape LFO design (workshop brief H)

**Why a new module.** LFO's IDs and meanings are frozen (Hz 0.01–20, a `sync` switch plus a continuous
`beats` knob, a reference-tested sine, a host phase tap tied to its type). Shape LFO starts clean: ABI2
`dsp.h`, `wsbeat::BeatClock` like Random, readouts telemetry for the display, and no engine, host or
protocol change. Original Wirescape code, GPL-3.0-only.

## Structure
- `shape_lfo::kDivisionBeats` / `kDivisionLabels`: the 21 divisions, slowest first (bars = 4 beats, as
  `beat_clock.h`). Studio's pane holds the same labels in one TypeScript constant.
- `shape_lfo::shape_value(shape, p, skew)`: the pure function for shapes 0–4 that the tests and the
  TypeScript mirror follow. Shapes 5–6 go through `pattern_value` (they need the pattern).
- `snap(v, levels)` and `pack6(v)`: the Levels formula and the 6-bit readout code from the brief.

## Clock and phase
- The beat clock is stepped every sample in both modes, exactly as Random (cable or transport, free
  running at the BPM while stopped, 120 BPM without a transport), so switching to Sync lands on the grid.
- Sync: `x = beat / beats[division] + phase/360`; Free: `x = acc + phase/360`. `p = x − floor(x + 1e-9)`,
  clamped to `[0, 1)`. Step `k = min(n − 1, floor(p·n + 1e-9))`, `n = steps` for shapes 5–6, else 1.
- Free: `acc` (double, cycles in `[0, 1)`, without the phase offset) is read, then advanced by
  `rate / sample_rate` (output before advance, as LFO). Sync uses the beat after this sample's step (as Random).
- **Sync → Hz** sets `acc = fract(beat / length)` from this sample's beat, so the phase (and the phase
  offset) continue without a jump. **Hz → Sync** uses the grid phase at once.

- **Slower** (`slow`) is a divider on top of both rates, not a wider `rate` range or new divisions: widening would
  rescale every saved modulation of `rate` and `division`. 2^slow is exact, so `slow` 0 is bit-identical to the module
  without it. Changing it while free keeps the phase; synced, it goes to the new grid at once, like `division`.

## Random steps
- `pattern` is 16 continuous values from `ws::Random::bipolar()`, drawn at every (re)seed, slot 0 first.
- **Entry:** the playhead enters step `k` when `k` differs from the previous sample's, or when the cycle
  wrapped (`p` fell by more than 0.5 since the previous sample). On entry, `u` is drawn first; only if
  `u < change` is a new value drawn for slot `k`. Then the `step` pulse fires.
- `levels` snaps at the output and in the readouts only; the stored pattern stays continuous.
- Smooth random: S-curve `u²(3 − 2u)` from snapped `pattern[k]` to snapped `pattern[(k + 1) % steps]`.

## Decisions not fixed by the brief
- **`u`** is the top 24 bits of one generator step scaled to `[0, 1)` (one `next()`, like `bipolar()`). It is
  drawn at every entry of a random shape, also when `change` is 0; the pattern is then untouched.
- **What counts as an entry:** any change of `k` counts, including one caused by a transport locate, a
  division or phase change, or phase modulation. A backward jump of more than half a cycle also counts as a
  cycle start. Simplest rule; documented, not filtered.
- **Changing `steps`, or switching between shapes 0–4 and 5–6** (a change of `n`), re-indexes the step
  without an entry: no redraw and no pulse, unless the cycle wrapped in the same sample (a cycle start still
  enters, review finding).
- **The first sample after a reset** (module reset or the `reset` input) is not an entry, so the restarted
  pattern plays as seeded. The `reset` input fires a `step` pulse there; power-on does not (as Random).
- **A seed change** re-seeds and redraws the pattern at that sample and keeps the step index (no entry).
- **Smooth random with `change` > 0:** a slot redrawn at its entry makes a jump at that step's start (the
  glide before it was heading to the old value). The brief redraws "that slot"; kept literal.
- **`step` pulse** is 1 ms (`ceil(rate / 1000)` samples), as Random.
- **Readouts** are written at the end of every non-empty `process()`. `pos` is `k` for shapes 5–6, else 0.
  `cycle_s` is `beats × samples_per_beat / rate` when synced (the measured clock period with a cable, else
  the tempo), `1 / rate` when free, clamped to 0..20000. The pattern words use the last sample's `levels`.
- **`phase`** (output and readout) is clamped just below 1 in float, as LFO.
- **Mono outputs** (one channel), as Random. A mono patch to both buses gives left = right.
- **Tests** use a module-local copy of the lab fixture (`test_fixture.h`, as `rhythm_lanes` does): the lab
  fixture holds 8 parameters, this module has 14, and the tests need readout slots and a transport.

## Realtime and portability
No allocation, locks, I/O, exceptions or logging in `process` or `reset`; fixed state (one voice).
`double` for the beat clock, the free accumulator and the previous phase; every parameter read goes
through `finite_or` or a clamped `lround`. A non-finite beat (a transport with an infinite BPM) gives phase 0,
never a NaN index; a test covers it.

## State v1
Little-endian u32 words, in this order: version 1; the beat clock's five f64 fields, three u64 counters
and flags; the Random state (u64 state, u64 sequence, odd); `acc` and the previous phase (f64); the 16
pattern values (f32); the last step index (i32, −1 = none), the last step count, the trigger count, the
seed used, the mode (0 unknown, 1 free, 2 sync), the last `out` value (f32), `started` and `reset_high`.
The loader validates everything before committing; other versions return `WS2_UNSUPPORTED`.
