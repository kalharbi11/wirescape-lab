<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sound Field: design

`essentials.sound_field` is a playable surface: recordings lie on it as tiles, and four clouds of grains move over
them. The code is our own; no outside code was copied. The recordings are other people's, see
[recordings/README.md](recordings/README.md) and `recordings/recordings.json`.

Code: `kernel.h` (everything that makes sound, no SDK, no allocation, recordings as plain `{samples, frames, rate,
channels}` views, so that a file loader can feed it later), `dsp.h` (ABI 2 adapter), `recordings.py` and
`recordings.cmake` (WAV files to compiled-in data at build time), `render.cpp` (offline tool, no device).

## Where the ideas come from
| Idea | Source |
|---|---|
| Sounds lying on a surface as rectangles; clouds that play whatever they cover, overlapping sounds blending | Borderlands Granular by Christopher Carlson (described in Carlson and Wang, "Borderlands: An Audiovisual Interface for Granular Synthesis", NIME 2012). The idea only: its source code (GPL-3.0) wasn't read or used |
| Evenly spaced, crossfading grains first, randomness added on top | Robert Henke's public notes on his Granulator instrument |
| Grain clouds described by size, density, pitch and place | Curtis Roads, *Microsound*, MIT Press, 2001 |
| Feedback delay network with a lossless mix and per-line decay | Jot and Chaigne, AES 90th Convention, 1991; diffusion by all-passes: Schroeder 1962 |
| Trapezoidal state-variable filter | Andrew Simper's published derivation (Cytomic technical papers) |
| PCG32 random numbers | Melissa O'Neill, 2014 |

## Grains
- **Window:** raised cosine over the whole grain, so nothing starts or stops abruptly at any size or density.
- **Spacing:** one grain every `size / density` seconds, so `density` is "how many sound at once". From about 3 up, the
  sum is level; under 1 there are gaps, which is how to get single, spaced-out calls. `scatter` loosens the spacing by up
  to 90% and the size by up to 35%.
- **Loudness:** grains reading different places add like noise (a raised cosine carries 3/8 of steady power), so each
  grain is scaled by `1 / sqrt(max(1, 3/8 density))`. Tested: steady noise comes out within 1 dB from density 3 to 12.
  On a pitched recording with a tiny `reach`, grains can line up and be louder than that.
- **Place:** a random point in the cloud's disc. If the disc only partly covers a tile, up to five points are tried and
  the best one is used. Without this, grains that miss tore holes of up to 15 dB in the texture.
- **Centre:** the middle of a grain, where it is loudest, lands on the point. The grain starts half its length earlier.
- **Tile edges:** gain falls smoothly over the outer 30% of the height and 8% of the width, so moving between tiles is a
  crossfade.
- **Interpolation:** four-point cubic. Recordings are 22.05 kHz, so nothing above 11 kHz is in them; at high pitch
  settings some content above the output's range folds back. It sits low and the tone control covers it.
- 128 grains at most. When all are busy a new grain is skipped, and a sounding one is never cut.

## Playing all the time
With `play` on Tiles a cloud is silent wherever no tile holds a sound: between tiles, and over a Live tile with nothing on
it. Drift can carry a cloud in and out of such a place, so the same patch can sound one minute and not the next. A
grain's rise adds to it: at 3 s per grain the first one takes about a second to be heard.
Always changes three things, and nothing for a cloud that already lies well on a sound:
- A grain that found less than 0.35 of a tile's gain goes to the tile nearest to its cloud. The cloud's scatter is kept
  and folded into the well-covered inside of that tile, so grains don't pile up on one spot.
- A Live tile counts only if its tape holds something above -60 dB, so a patched but silent cable doesn't silence a cloud.
- A cloud that begins (module start, level up from 0, Play on) starts as many grains as its density asks for, already
  under way. The cloud's own level glide, 30 ms, hides their entry.
It can't help when every tile is empty, when all clouds are at level 0, or in the gaps that a density under 1 asks for.
The parameter's default is Tiles because old patches don't store it; Studio writes Always into new modules (`App.ts`).

## Level CV
A port, not a parameter: it reaches true silence, which `level` (-40 dB) doesn't, and needs no amount knob. Smoothed over
2 ms and applied last, after the output bend, so it only ever turns down.

## Drift
Each cloud wanders on three sines per axis whose rates never line up, up to 0.22 of the field at full `drift`. The
start of each figure comes from the engine's seed and the module's instance, so a patch replays the same way.

## Live tape
12 s of stereo, 16-bit, at the engine's rate. The record head keeps going round while `record` is high (or always, when
a live signal is patched and `record` isn't). The head is the one place where old sound meets new, so every grain is
placed so that it can't reach the head during its life, whether the head moves or stands still
(`LiveTape::keep_clear`); grains too long for that are shortened. Takes fade in and out over 5 ms. The tape isn't saved:
a reload or a reset (also Panic) empties it. The wipe is spread over 0.4 s, because a reset can run on the render thread.

## Tone and space
`tone` is one knob: left lowers a low-pass from 18 kHz to 400 Hz, right raises a high-pass from 40 Hz to 2 kHz, both
12 dB per octave. The default sits slightly left. `space` adds a small room of our own (four all-passes a side into eight
modulated, damped delay lines); more of it also lasts longer, 2.5 s to 9 s. The output bends above 0.7 and never passes 1.

## Studio readouts
A module has at most eight readouts, so positions are packed into whole numbers below 2^24, which a float holds exactly:
`x | y << 11 | extra << 22`, with x and y from 0 to 2047. `g1` to `g4` are each cloud's newest grain, `extra` counting
grains modulo 4. `p1` to `p4` are where the clouds are now; `extra` of `p1` is bit 0 recording, bit 1 tape holds sound;
`extra` of `p2`, `p3` and `p4` are the low, middle and high two bits of the record head's place (0 to 63).

## Limits that are choices
- Tiles have one size, and their number is fixed at seven: an ABI 2 module has at most 64 parameters and this one uses 61.
  Any number of recordings can be built in, because a tile picks its recording.
- A grain keeps the pitch, place and width it started with. Level, tone and space act on sounding grains.
