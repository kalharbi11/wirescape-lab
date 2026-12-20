<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Essentials VCA — experimental ABI 2

Offline engine2 port only; stable essentials.vca identity, GPL-3.0-only. The ABI1 app still uses its original module. DSP: dsp.h; registration: module.cpp. Tests are maintained together in native/tests2/module_tests.cpp (reference, matrix, reset, scalar/no-exception builds) and integration_tests.cpp (graph/voice proof), rather than duplicated per module.

## Two modulation sources
`CV 1` (port `gain_cv`) and `CV 2` (port `cv2`) both control the level; `cv2_amount` (0 to 1) scales CV 2, and Gain multiplies the result. `combine` says how they join:

| `combine` | Level | Use it for |
|---|---|---|
| 0 Add (default) | `max(0, CV1 + amount * CV2)` | two slow LFOs, or an envelope plus a drone level, as on a Doepfer-style VCA |
| 1 Multiply | `max(0, CV1 * (1 - amount + amount * CV2))` | an envelope with a tremolo: silence stays silent |

With CV 2 patched and CV 1 free, CV 2 alone sets the level. With CV 2 free, the module is exactly the VCA it was before CV 2: `CV1 * Gain`, negative CV and negative audio (a CV) included. Patching CV 2 and switching `combine` glide over 5 ms.

## Notes
Audio * gain_cv * Gain, without clipping. Unpatched gain_cv=1. Mono values broadcast to voices; output CONSTANT only when all factors are constant. f4 processes four voice lanes with scalar fallback/tails. The host smooths normalized base Gain over5ms; multiplication uses float values, so automated transitions may round differently from ABI1 double ramp multiplication.

See [spec](../../../docs/specs/ABI2_SPEC.md) and [review](../../../docs/reviews/M1_FOUNDATION_SLICE_REVIEW.md) for evidence and limitations. No hardware/plugin adapter claim.

## Low-pass gate modes
`mode` turns the VCA into a vactrol low-pass gate, modelled on the Buchla 292 (concept: the Make Noise LxD). The level that CV 1, CV 2, Combine and Gain make (as in the table above) lights the vactrol instead of setting the gain directly.

| `mode` | What it does |
|---|---|
| 0 VCA (default) | the plain VCA above, unchanged |
| 1 Vactrol | amplitude only, with the vactrol's slow, uneven response |
| 2 Combo | amplitude and brightness together: the classic plucky gate |
| 3 Low-pass | mostly brightness: a vactrol filter that only goes quiet when nearly closed |

`decay` (0.06 to 1.5 s) sets how slowly the vactrol lets go: roughly the time the sound takes to fall 40 dB after the level drops (a little longer in Combo). `strike` takes a trigger or gate: each rising edge lights the vactrol for 5 ms, so with Gain at 0 every trigger is a pluck. Strike does nothing in VCA mode. Switching to or from VCA fades over 10 ms.

Credits: the gate is our own code from J. Parker and S. D'Angelo, "A digital model of the Buchla lowpass-gate", DAFx-13 (2013): the circuit's transfer function, component values and vactrol resistance curve. The core is `dsp/lpg.h`, also used by Quad VCA. Details in DESIGN.md.
