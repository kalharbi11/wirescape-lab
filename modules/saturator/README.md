<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Saturator

Module ID: `essentials.saturator` (ABI 2, version 1). Category: Effects. Proposal 0038 (A260), section 3.5.

2x oversampled waveshaper with a fixed half-band filter, a tilt tone control and a dry/wet mix. Signal flow per side: drive, 2x upsample, shaper, 2x downsample, tone, output gain, mix with the dry signal.

- `shape`: 0 Soft (`tanh`), 1 Hard (clip at +-1), 2 Warm (asymmetric soft clip, `tanh(x + 0.25)` re-centred and scaled to unity small-signal gain, then a 10 Hz DC blocker). Changing the shape crossfades over 5 ms.
- `drive` (0 to 36 dB) is gain before the shaper. `output` (-24 to 12 dB) trims the saturated signal only.
- `tone` is a tilt EQ around 1 kHz after the shaper: at +1 the highs are +6 dB and the lows -6 dB, at -1 the reverse, 0 is flat.
- `mix` blends dry and saturated signal linearly. Dry is the input delayed by the oversampler's latency, so the two stay in phase.
- Drive, tone, output and mix are smoothed (10 ms one-pole), so sweeps do not zipper. A new instance starts on its parameter values without a ramp.
- An unpatched `right` input reads `left` (dual mono). Non-finite input samples read as 0, and inputs are limited to +-1e6.

**Latency: 23 samples at every sample rate** (the up and down half-band filters, 47 taps each). At mix 0 the output is the input delayed by exactly 23 samples, bit for bit. The module does not report its latency to the host.

**Aliasing.** With 2x oversampling, a sine that is driven hard into the shaper still aliases: a 5 kHz sine at 36 dB drive (48 kHz) has no non-harmonic component above -60 dBFS for input peaks up to about 0.01 (-40 dBFS) on all three shapes, but a full-scale input (a nearly square wave) aliases at about -22 dBFS. Use less drive on bright, loud material.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `drive` | Drive | 0 to 36 | 6 | dB | linear |  |
| `shape` | Shape | 0 to 2 | 0 | - | linear | stepped: 0 Soft, 1 Hard, 2 Warm |
| `tone` | Tone | -1 to 1 | 0 | - | linear |  |
| `output` | Output | -24 to 12 | 0 | dB | linear |  |
| `mix` | Mix | 0 to 1 | 1 | - | linear |  |

Tests (see `tests.cpp`): reference math at 44.1, 48, 96 and 192 kHz for all three shapes, block-size independence, normalling, mix 0 as delayed dry, tone tilt against its analytic response, the aliasing row, no DC from Warm, smoothing of every parameter, non-finite input and parameters, reset, CONSTANT inputs, no allocation.

No state is saved beyond the parameters.
