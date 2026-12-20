<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Wavefolder

Module ID: `essentials.wavefolder` (ABI 2, version 1). Category: Effect. Workshop module (not yet in the lab).

A polyphonic wavefolder with five folding curves. Patch a voice (a sine or triangle oscillator works best) into
`in`, and optionally a second source into `in_b`; they are summed, `in_b` scaled by `b_level`. `fold` pushes
the sum into the folds, `symmetry` shifts it so one side folds first (even harmonics, a rectified, octave-up
sound at the ends), and `blend` mixes the folded sound with the clean input, in phase.

- `mode`: 0 West, 1 Serge, 2 Lockhart, 3 Triangle, 4 Sine. A change crossfades over 20 ms.
  - West: five parallel folding cells after the classic west-coast timbre circuit; bright, buzzy folds.
  - Serge: diode stages in series; rounder folds that get denser.
  - Lockhart: transistor stages in series; soft folds whose later peaks shrink, warm and vocal.
  - Triangle: ideal straight-line folds; the plainest, most even sweep.
  - Sine: the input through a sine; the smoothest, glassy.
- `fold` (0..1): input gain 1x to 12x. At 0 a full-scale input just reaches the first fold (Triangle
  passes it unchanged); at 1 it folds about six times a side.
- `symmetry` (-1..1): offset into the folder, in fold widths. The DC it makes is blocked on the folded path (5 Hz).
- `blend` (0..1): dry to folded. `b_level` (0..1): level of `in_b`. `output` (-24..+12 dB).
- Every curve is normalised so its largest peak is 1, so the level stays about the same at any `fold`.
- Every continuous control is modulatable (patch a modulation cable onto it; the amount is the attenuverter).
  `fold` and `symmetry` follow a cable sample by sample, so audio-rate modulation works. `mode` is a stepped
  selector: set it, automate it or pick a preset, but it takes no cable (a mode change crossfades over 20 ms).
- Polyphonic: every voice folds separately. Non-finite input reads as 0, inputs are limited to ±8.

**Latency: 37 frames at every sample rate**, reported to the host. **Aliasing:** 4x oversampling plus
first-order antiderivative antialiasing (ADAA) on every curve: a 4.1 kHz full-scale sine at full fold aliases
38 dB (Triangle) to 73 dB (Sine) under its harmonics. **CPU:** about 0.6 to 0.9% of one core per voice at 48 kHz.

| Port | Direction | Hint | Poly | Notes |
|---|---|---|---|---|
| `in` | input | audio | poly | |
| `in_b` | input | audio | poly | summed with `in`, scaled by `b_level` |
| `out` | output | audio | poly | |

| Parameter | Name | Range | Default | Unit | Notes |
|---|---|---|---|---|---|
| `mode` | Mode | 0 to 4 | 0 | - | stepped: West, Serge, Lockhart, Triangle, Sine |
| `fold` | Fold | 0 to 1 | 0.35 | - | audio-rate OK |
| `symmetry` | Symmetry | -1 to 1 | 0 | - | audio-rate OK |
| `blend` | Blend | 0 to 1 | 1 | - | |
| `b_level` | B Level | 0 to 1 | 1 | - | |
| `output` | Output | -24 to 12 | 0 | dB | |

Presets: West coast, Serge bite, Lockhart soft, Triangle folds, Sine glass, Octave lean, Parallel warmth.
Demos: `demos/default.json` (a sine voice into West), `demos/swept-fold.json` (an LFO sweeping Lockhart's fold).

## Files, and reusing the core
Laid out the way core2 lays out a module, so the move to core2 is mechanical (see DESIGN.md "Core2"):
- `dsp/fold.h`: the kernel. Standard library only (no SDK), no statics, no allocation.
- `dsp.h` + `module.cpp`: the adapter (descriptor, rows to kernel controls, memory from the host).
- `tests/kernel_tests.cpp` (kernel only), `tests/adapter_tests.cpp`, `tests/c6_scenario.cpp` (core2's
  bit-for-bit comparison, run by `app/local/wavefolder/core2_trial.sh`). `AUDIT.md`: sources and licence.

A complex oscillator (or Ember's Fold circuit) can include `dsp/fold.h`, put one `fold::Tables` and one
`fold::Taps` in host memory, `build()` them in `prepare`, then run a `fold::Voice` per voice
(`tick(tables, taps, input, controls)`), or use a `fold::Table` with `fold::Adaa` directly when it already
runs oversampled.

## Credits
- West curve: Fabián Esqueda, Henri Pöntynen, Vesa Välimäki and Julian D. Parker, "Virtual Analog Buchla 259
  Wavefolder", DAFx-17 (cell constants as published). The idea of a west-coast folder module, and the
  Fold / Symmetry / Blend / two-input layout, come from the Dannysound Timbre kit, concept only (no code).
- Serge and Lockhart curves: Fabián Esqueda, Henri Pöntynen, Julian D. Parker and Stefan Bilbao, "Virtual
  Analog Models of the Lockhart and Serge Wavefolders", Applied Sciences 7(12):1328, 2017.
- ADAA: Julian D. Parker, Vadim Zavalishin and Efflam Le Bivic, "Reducing the Aliasing of Nonlinear
  Waveshaping Using Continuous-Time Convolution", DAFx-16; Stefan Bilbao, Fabián Esqueda, Julian D. Parker and
  Vesa Välimäki, "Antiderivative Antialiasing for Memoryless Nonlinearities", IEEE SPL 2017.
- Checked against: chowdsp_utils `chowdsp_WestCoastWavefolder.h` (Jatin Chowdhury, GPL-3.0), constants only.
- Half-band filter: the workshop's own Ember module.
Product names appear here as credits only. Full details: `DESIGN.md`.
