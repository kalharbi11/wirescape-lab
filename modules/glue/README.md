<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Glue

Module ID: `essentials.glue` (ABI 2, version 1). Category: Dynamics. Workshop module (not yet in the lab).

A stereo bus compressor in the VCA console-bus family (the SSL G layout: stepped ratio, attack and release with an
Auto release), plus a second voice, **Slam**, for squashed, pumping, crunchy drums. Our own design; the sources
behind each choice are in [DESIGN.md](DESIGN.md).

- **Glue** voice: soft 6 dB knee, part feedback (the reduction widens the knee as it deepens), a two-stage Auto
  release (fast after short peaks, up to about 1.7 s after sustained compression), gentle even-leaning drive.
- **Slam** voice: hard 1 dB knee, pure feed-forward, a quicker Auto release (50 ms to 0.5 s) that pumps in time with
  a beat, and a harder drive that rises steeply with gain reduction.

Behaviour:
- Both channels get the same gain. The detector reads the louder of L and R after the sidechain high-pass, or
  `sidechain` when it is patched. An unpatched `right` reads `left` (dual mono).
- Attack is the time for the gain reduction to reach 63% of a step, release the time to fall to 37%. Auto replaces
  the release time with a program-dependent one.
- `range` is a soft ceiling on the gain reduction (a 3 dB rounded corner), not a ratio change.
- `colour` adds harmonic drive that grows with level and with gain reduction. At `colour` 0 the gain path is the only
  nonlinearity (about 0.01% THD from gain ripple on a 100 Hz tone at Auto release).
- `mix` blends the dry input with the compressed, made-up signal; at `mix` 0 the output equals the input exactly.
  At `ratio` 1:1, `colour` 0 and `makeup` 0 it is also exact.
- Threshold, makeup, mix, SC HPF, range, colour and voice glide over about 5 ms, so sweeps and modulation don't
  zipper. Ratio, attack and release are stepped.
- Non-finite input is read as 0, extreme parameters are clamped, and the output is always finite. No latency (no
  look-ahead).
- The card shows a gain-reduction bar (readout `gr`, 0 to 24 dB, the block's deepest reduction).

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | normalled: an unpatched `right` reads `left` |
| `sidechain` | input | audio | sum | 0 (detector reads the main input) |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gain_reduction` | output | cv_uni | poly | 0 to 1 = 0 to 24 dB, linear in dB |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1 and are modulatable):

| Parameter | Name | Range | Default | Unit | Notes |
|---|---|---|---|---|---|
| `threshold` | Threshold | -40 to 0 | -16 | dB | |
| `ratio` | Ratio | 0 to 5 | 3 (4:1) | | 1:1, 1.5:1, 2:1, 4:1, 10:1, 20:1 |
| `attack` | Attack | 0 to 5 | 4 (10 ms) | | 0.1, 0.3, 1, 3, 10, 30 ms |
| `release` | Release | 0 to 4 | 4 (Auto) | | 0.1, 0.3, 0.6, 1.2 s, Auto |
| `makeup` | Makeup | -12 to 24 | 0 | dB | |
| `mix` | Mix | 0 to 1 | 1 | | dry to wet |
| `sc_hpf` | SC HPF | 20 to 500 | 20 | Hz | log taper; 12 dB/oct on the detector only |
| `range` | Range | 1 to 40 | 40 | dB | ceiling on gain reduction |
| `colour` | Colour | 0 to 1 | 0.25 | | drive amount |
| `voice` | Voice | 0 to 1 | 0 | | Glue, Slam |

Presets (`presets.json`): Mix bus glue, Drum bus punch, Psych drum squash (Slam), Parallel smash (Slam, mix 0.4),
Warm drive (no compression, colour only).

Demos (`demos/`): a clock-driven sine kick and noise hats into Drum bus punch, and into Psych drum squash.

Tests (`tests.cpp`, at 44.1, 48, 96 and 192 kHz): the settled static curve against an independent bisection
solution of the feedback equation within 0.25 dB; exact passthrough at ratio 1:1 and at mix 0; attack and release
times within 10% and 5%; Auto release short after a 30 ms burst and long after a 2 s one (both voices); sidechain
takeover and HPF; range ceiling, GR CV and readout agree; colour THD rises with gain reduction; parameter steps
don't click; block-size invariance; reset; every min/max parameter combination plus non-finite input stays finite;
denormal tails flush to 0; no allocation in `process`.

Measurements, renders and the listening pack: `app/local/glue/` (workshop only).

No state is saved beyond the parameters.
