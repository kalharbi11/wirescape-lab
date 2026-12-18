<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Channel Mixer

Module ID: `essentials.channel_mixer` (ABI 2, version 1). Category: Mixing. Workshop module (not yet in the lab).

Joins up to eight mono or stereo sources into one stereo output, with a level, a pan and modulation for each channel.
One module does what chains of two-input mixers, VCAs and pan modules did.

- **Mono or stereo, by what you plug in.** One cable (L or R) is a mono source, heard in both sides and placed by Pan.
  Two cables are a stereo source: one level for both sides, and Pan turns down the far side.
- **Fading.** Patch an envelope, macro or LFO into a channel's **Level** jack: 0 is silent, 1 is the fader's own level. Values outside
  0 to 1 are clamped, so give a bipolar LFO Offset 0.5 and Depth 0.5. Or drop cables on the fader itself: those add to
  its position, each with its own amount, and several can be used at once. Both work together.
- **Panning.** Drop any signal on Pan (or its jack), mono or stereo source.
- **Four channels, up to eight.** + on the card adds one, − removes the last one if nothing is plugged into it. The
  count is the parameter `channels`, saved with the patch and undoable. It only changes the card: a patched channel always plays.
- Meters after each fader and after the master, on the fader's scale: ochre from -6 dB, rust above 0 dB. They measure, nothing is limited.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `in1_l` `in1_r` .. `in8_l` `in8_r` | input | audio | poly, voices are added up | 0; one cable alone is mono |
| `level1_cv` .. `level8_cv` | input | cv_uni | poly | 1 (open) |
| `left` `right` | output | audio | one channel | |

| Parameter | Range | Default | Notes |
|---|---|---|---|
| `level1` .. `level8` | -60 to 6 dB | 0 | fader taper, -60 is silence; modulatable |
| `pan1` .. `pan8` | -1 to 1 | 0 | modulatable |
| `master` | -60 to 6 dB | 0 | modulatable |
| `channels` | 4 to 8 | 4 | strips on the card; not modulatable |

The output is a mixed-down stereo bus. To mix oscillators *before* a per-note filter or envelope, use the small Mixer, which
keeps the voices apart. A polyphonic envelope in a Level jack shapes each voice of a polyphonic source; a mono source follows the loudest voice.

Readouts (for the card): `m0`..`m5` pack three 8-bit levels each (1L 1R 2L .. 8R OutL OutR; 0 to 255 = -60 to +12 dB),
`f0` `f1` four 6-bit fader positions each.

Demos: `demos/fade-and-pan.json`, `demos/stereo-pan-and-macro-fade.json`. Tests: `abi2_channel_mixer_tests`.
