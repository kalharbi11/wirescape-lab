<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sound Field

Module ID: `essentials.sound_field` (ABI 2, version 1). Category: Synth Voice. Workshop module (not yet in the lab).

A surface you play. Nature recordings lie on it as tiles, and four clouds of grains move over them, pulling out
moments, stretching them into beds and blending whatever lies underneath. It sounds by itself when you add it.

- **Move** a cloud to choose what plays: left to right across a tile is time in the recording, and tiles fade at their
  edges, so going from one to the next is a crossfade. Overlap two tiles and one cloud plays both.
- **Reach** is the size of the cloud: a small one holds on to one moment, a wide one wanders through several.
- **Size** and **Density** are the character. Long, dense grains give a smooth bed. Density under 1 leaves gaps: single
  calls with air between them. Short grains with a small reach turn one moment into a held tone.
- **Drift** keeps the clouds wandering slowly without being touched.
- **Play** has three positions. *Always*: a cloud with no sound under it (a gap between tiles, or a Live tile with
  nothing recorded) plays the tile nearest to it, and the clouds start at full strength at once. *Tiles*: clouds sound
  only where a tile holds something, so the gaps are silent places to move into. *Off*: the clouds fade out and the
  space rings on. Modules added in Studio start on Always; patches saved before Play existed load as Tiles. Density
  under 1 still leaves its gaps, because that is what it is for.
- **Level CV** scales the whole output: 0 is silent, 1 (and unpatched) is full. For fades, envelopes and slow LFOs.
- **Live tile:** patch a signal into Live L (and R) and the tile keeps its last 12 seconds for the clouds to play. With
  a cable in Record it records only while that is high. The tape empties when the patch is reloaded.

| Port | Direction | Hint | Unpatched |
|---|---|---|---|
| `live_left` | input | audio | 0 |
| `live_right` | input | audio | reads `live_left` |
| `record` | input | gate | records all the time while a live signal is patched |
| `level_cv` | input | cv 0 to 1 | 1. Negative reads as 0, above 1 as 1 |
| `left`, `right` | output | audio | |

Inputs sum their voices and the output is one stereo voice.

| Parameter | Range | Default | Notes |
|---|---|---|---|
| `c1_x`, `c1_y` (and `c2_` to `c4_` for each cloud parameter) | 0 to 1 | | place, left to right and top to bottom |
| `c1_reach` | 0.005 to 0.5 | .07 .06 .04 .03 | radius in field widths, log |
| `c1_size` | 0.03 to 6 s | 2.2 3 1.2 0.4 | grain length, log |
| `c1_density` | 0.25 to 12 | 4 4 3 3 | grains at once, log |
| `c1_pitch` | -24 to 24 st | 0 -12 0 0 | |
| `c1_spread` | 0 to 1 | .7 .5 .8 .8 | stereo width |
| `c1_level` | 0 to 1 | .8 .55 0 0 | squared, so it feels even |
| `t1_source` (to `t7_source`) | 0 up | 2 to 7, then 1 | 0 Empty, 1 Live input, 2 and up the recordings in the order of `recordings/recordings.json`. Stepped, not modulatable |
| `t1_x`, `t1_y` | 0 to 1 | | the tile's centre; a tile is 0.30 wide and 0.26 high |
| `drift`, `drift_rate` | 0 to 1, 0.005 to 0.5 Hz | 0.25, 0.03 | |
| `scatter` | 0 to 1 | 0.25 | randomness in timing and size |
| `reverse` | 0 to 1 | 0 | chance that a grain plays backwards |
| `tone` | -1 to 1 | -0.15 | left darker, right thinner |
| `space` | 0 to 1 | 0.3 | a small built-in reverb |
| `level` | -40 to 12 dB | 0 | |
| `play` | 0 Off, 1 Tiles, 2 Always | 1 (Studio adds new modules with 2) | stepped, not modulatable |

Everything except the tiles' sounds and Play can be modulated. Nothing is saved beyond the parameters. Readouts `g1` to `g4` and
`p1` to `p4` carry packed positions for the Studio pane ([DESIGN.md](DESIGN.md)).

## Adding your own recordings
See [recordings/README.md](recordings/README.md). Only add sounds you may give away: the web app is public. New ones go
at the end of the list, because patches store a recording's number.

## Credits
Recordings, all Creative Commons 0 (public domain dedication), from freesound.org, cut and levelled for this module:

| Name | Recorded by | Page |
|---|---|---|
| Blackbird | Sacha.Julien | https://freesound.org/people/Sacha.Julien/sounds/725332/ |
| Song thrush | richwise | https://freesound.org/people/richwise/sounds/795708/ |
| Tawny owl | Patrick_Corra | https://freesound.org/people/Patrick_Corra/sounds/745208/ |
| Waterfall | Nox_Sound | https://freesound.org/people/Nox_Sound/sounds/511075/ |
| Wind in leaves | Kinoton | https://freesound.org/people/Kinoton/sounds/347557/ |
| Forest song | unfa | https://freesound.org/people/unfa/sounds/160280/ |

CC0 text: https://creativecommons.org/publicdomain/zero/1.0/. The exact changes are in `recordings/recordings.json`.

The idea of clouds over floating sounds comes from Borderlands Granular by Christopher Carlson, and evenly crossfading
grains from Robert Henke's notes on Granulator. The code is our own; [DESIGN.md](DESIGN.md) has the full list.

## Tests and tools
`tests.cpp` (44.1, 48, 96 and 192 kHz): even loudness from density 3 to 12; the right place in the recording and silence
outside tiles; pitch, forwards and backwards; no steps faster than the recording's own while controls are thrown about;
grains stay clear of the record head (16,000 random cases); the space dies away; block-size invariance; reset; Always
sounds in every gap and starts at once; Play switches without clicks; Level CV; the live
tape; readouts; random extremes with non-finite input; no allocation.
`sound_field_render` (`render.cpp`) renders to a file and times the module. `app/local/sound_field_check.py` runs the demos
in the real engine with no device. The listening pack is made by `app/local/sound-field/listen.py`.
