<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Quad VCA / low-pass gate

Module ID: `essentials.quad_vca` (ABI 2, version 2). Original four-channel, polyphonic processor. Each channel can be a linear VCA or a vactrol low-pass gate (LPG) modelled on the Buchla 292.

| Port | Hint | Poly | Unpatched |
|---|---|---|---|
| `in1` | audio | 1–16 voices | silence |
| `in2`…`in4` | audio | 1–16 voices | preceding channel's **input**, not output |
| `cv1`…`cv4` | unipolar CV | 1–16 voices | 1 (knob only) |
| `out1`…`out4` | audio | 1–16 voices | four independent outputs |
| `mix` | audio | 1–16 voices | sum of four outputs, clamped to ±4 (not normalized) |

| Parameter | Range | Default | Meaning |
|---|---|---|---|
| `level1`…`level4` | 0–1 | 1 | per-voice, modulatable gain; multiplied by `cvN` |
| `mode1`…`mode4` | 0 or 1 | 0 | 0 = VCA, 1 = LPG; stepped, modulatable |
| `response` | 0–1 | 0.4 | LPG release, exponential from about 60 ms to 1.5 s (time to fall about 40 dB; Combo runs about 1.5x that) |

VCA output = input × clamp(level × CV, 0, 1). LPG (since version 2): the shared vactrol gate of the VCA module (`../vca/dsp/lpg.h`) in its Combo shape: the control lights a modelled vactrol (about 12 ms rise, a fall set by Response), and the vactrol's resistance sets both the level and the brightness of the 292's filter. Credit: J. Parker and S. D'Angelo, "A digital model of the Buchla lowpass-gate", DAFx-13; details in `../vca/DESIGN.md`. A single source at `in1` fans out to all four channels; connect four distinct envelopes to `cv1`…`cv4` to animate them independently. The host sets the voice count from the widest patched input (maximum 16); mono signals broadcast. Reset clears all follower/filter state. No state is saved beyond the patch's parameters.

## Batch B mode modulation

`mode1`–`mode4` accept modulation cables independently. They remain shared (not per-voice) stepped controls with the original defaults, and the existing 10 ms per-voice crossfade reads effective values at sample cadence when varying. Constant mode inputs use the existing settled VCA/LPG fast paths. The VCA/LPG filter/fade histories are not serialized; parameters remain part of the patch. No new continuous-parameter flags or DSP changes.
