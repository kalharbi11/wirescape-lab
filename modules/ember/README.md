<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Ember

Module ID: `essentials.ember` (ABI 2, version 1). Category: Effect. Workshop module (not yet in the lab).

A stereo character box: drive into one of eight circuits, with tone shaping before and after the circuit,
a resonant filter, a two-band EQ, an envelope follower that can push the drive and the filter, and
auto-gain, so turning Drive changes the character more than the level. The design and every source are in
`DESIGN.md`.

Signal flow per side: 4x upsample, drive, emphasis tilt, circuit (pre-network, shaper with first-order
ADAA, post-network), de-emphasis, DC blocker, auto-gain, filter, EQ, width, mix with the equally delayed dry
signal, output, 4x downsample.

- `circuit`: 0 Clean, 1 Tape, 2 Iron, 3 Tube, 4 Diode, 5 Clip, 6 Fuzz, 7 Fold, roughly from clean boost to
  wrecked. Changing it crossfades over 20 ms. `character` (0..1) is each circuit's own control: Clean
  bias (2nd harmonic), Tape speed (darker and bumpier), Iron low-end weighting, Tube bias and grid blocking,
  Diode tone, Clip asymmetry, Fuzz starve (gating), Fold toward a rectified fold (octave up).
- `drive` (0..40 dB) is gain into the circuit. `emphasis` (-1..+1) tilts the circuit's input by up to ±18 dB
  about 700 Hz and undoes it after: positive distorts the highs more (crisper), negative the lows (fatter).
- `filter_type`: 0 Off, 1 Low-pass, 2 Band-pass, 3 High-pass, 4 Notch, 5 Peak (types crossfade).
  `cutoff` 20 Hz..20 kHz (log), `resonance` 0..1 (Q 0.6..12). The filter is after the circuit.
- `low` / `high` (±12 dB): shelves after the filter, with corners voiced per circuit.
- Envelope follower: `env_attack` 0.5..200 ms, `env_release` 5..2000 ms, linked peak, -48..0 dBFS → 0..1.
  `env_drive` adds ±24 dB of drive at full envelope, and `env_filter` moves the cutoff ±6 octaves. The value
  is also on the `env` output (CV, 0..1).
- `auto_gain` (0..1): a static per-circuit table plus a slow (1 s) K-weighted loudness trim, ±12 dB. The
  filter and EQ are not compensated (they are tone controls).
- `width` (0..2): mid/side width of the wet signal. `output` (-24..12 dB) and `mix` (dry/wet).
- All continuous parameters are smoothed (10 ms). An unpatched `right` input reads `left`, and both outputs
  then carry the same signal. Non-finite input samples read as 0, inputs are limited to ±1000, and a
  non-finite output sample becomes 0.
- Readouts: `in_level`, `out_level` (peak dB, 300 ms fall) and `envelope`.

**Latency: 37 frames at every sample rate**, reported to the host through `latency_frames` (true group delay
36.625 frames: two half-band stages plus the ADAA half-sample). At mix 0 the output is the input through the
same oversampling filters, so wet and dry stay in phase at any mix.

**Aliasing.** 4x oversampling plus first-order ADAA on every shaper. A 5 kHz full-scale sine at 36 dB drive
aliases at -45 to -79 dBFS across circuits (`essentials.saturator`: about -22 dBFS).
**CPU:** about 2-5% of one laptop core per stereo instance at 48 kHz, depending on the circuit and filter
(the saturator: 0.8%). Measurements: `app/local/ember/reports/`.

| Port | Direction | Hint | Poly | Notes |
|---|---|---|---|---|
| `left` | input | audio | sum | |
| `right` | input | audio | sum | unpatched: reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `env` | output | cv_uni | poly | envelope follower, 0..1 |

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `drive` | Drive | 0 to 40 | 8 | dB | linear | |
| `circuit` | Circuit | 0 to 7 | 3 | - | linear | stepped |
| `character` | Character | 0 to 1 | 0.5 | - | linear | |
| `emphasis` | Emphasis | -1 to 1 | 0 | - | linear | |
| `filter_type` | Filter | 0 to 5 | 0 | - | linear | stepped |
| `cutoff` | Cutoff | 20 to 20000 | 1200 | Hz | log | |
| `resonance` | Resonance | 0 to 1 | 0.3 | - | linear | |
| `low` | Low | -12 to 12 | 0 | dB | linear | |
| `high` | High | -12 to 12 | 0 | dB | linear | |
| `env_attack` | Env Attack | 0.5 to 200 | 5 | ms | log | |
| `env_release` | Env Release | 5 to 2000 | 150 | ms | log | |
| `env_drive` | Env > Drive | -24 to 24 | 0 | dB | linear | |
| `env_filter` | Env > Filter | -6 to 6 | 0 | oct | linear | |
| `auto_gain` | Auto Gain | 0 to 1 | 1 | - | linear | |
| `width` | Width | 0 to 2 | 1 | - | linear | |
| `output` | Output | -24 to 12 | 0 | dB | linear | |
| `mix` | Mix | 0 to 1 | 1 | - | linear | |

Presets (`presets.json`): Warm bus, Tape crisp, Tube drums, Fuzz wreck, Filtered grit, Clip snap, Folded
bells, Clean boost, Ducked dirt, Wide grit.

Tests (`tests.cpp`): descriptor and the engine's range table, latency at 44.1/48/96/192 kHz, mix 0 as the
delayed dry signal, silence in gives exactly silence out, finite output on DC, full-scale square, huge and
NaN/Inf input, block-size independence and reset (bit-exact), mono normalling, click-free circuit and filter
type switches, filter stability at maximum resonance over a full cutoff sweep, the envelope output, auto-gain
range, smooth Character modulation (Clip, Fold), Diode lows independent of emphasis, clean mono-to-stereo
repatch, switching back mid-fade, no allocation in `process`. Demos: `demos/*.json` (render evidence and the demo matrix pass).

No state is saved beyond the parameters.
