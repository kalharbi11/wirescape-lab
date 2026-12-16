<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Ensemble (`essentials.ensemble`)

A stereo chorus and string ensemble. Put it after a plain synth: it thickens, widens and moves the sound, and
it rounds off the top the way old bucket-brigade (BBD) delay chips did. Turned up, it goes from lush to seasick
to a smeared cloud.

## Ports
| Port | Kind | Notes |
|---|---|---|
| In `left`, `right` | audio, summed if several cables or voices | An unpatched `right` reads `left`, so a mono source comes out stereo |
| Out `left`, `right` | audio, one channel each | No added latency on the dry sound |

## Controls
IDs, order and meaning are permanent. All can be modulated and automated.

| ID | Range, default | What it does |
|---|---|---|
| `mode` | 0-4, 3 | 0 Chorus I, 1 Chorus II (deeper sway per second), 2 Chorus I+II (fast, vibrato-like), 3 Strings (three lines), 4 Orchestra (six lines, the biggest) |
| `depth` | 0-1, 0.5 | How far the pitch sways. Halfway is the classic amount; the top is about seven times that |
| `speed` | 0.1-6 x, 1 | How fast it sways, relative to the mode's own speed |
| `shimmer` | 0-1, 0.35 | A fast vibrato on top of the slow sway: the string-machine shiver |
| `drift` | 0-1, 0.3 | Random slow wander of every line, so the motion never quite repeats |
| `size` | 0.5-4 x, 1 | How far apart the lines are in time: tight, or a large and darker group. Moving it bends the pitch |
| `warmth` | 0-1, 0.4 | Darker wet sound with more saturation. 0 is the clean chip |
| `bloom` | 0-1, 0 | The lines feed each other: a flange at small sizes, a smeared cloud at large ones |
| `width` | 0-2, 1 | Stereo width of the wet sound. It never changes the mono sum |
| `mix` | 0-1, 0.5 | Dry to wet, equal power. The lowest notes (below 110-220 Hz, by mode) stay as they came in, at any mix |

Saved state: only the parameters. Because `mix` 1 keeps the input's lows, a parallel (send) patch adds that much bass.

## Good to know
- Classic two-phase sound: preset **Classic one** or **Classic two** (they turn `shimmer` and `drift` off).
- Chorus I+II at `mix` 0.5 has a fixed hollow note around 190 Hz; turn `mix` up for the full vibrato.
- CPU: about 1-2.5 % of one core of a desktop PC in stereo; small sizes cost the most. Not measured on the Pi.

## Credits
- Martin Holters and Julian D. Parker: the bucket-brigade and filter model, with the Juno-60 filter values.
- Jean Pierre Cimalando (jpcima), `string-machine` (Boost 1.0): reference implementation of that model; also the refined Juno-60 chorus timings.
- Andy Harman, `Juno60` (MIT): the Juno-60 chorus recordings and measurements.
- Juergen Haible: the study of the string-machine ensemble (three phases, slow plus fast).
- Colin Raffel and Julius Smith: how a bucket brigade distorts.

Details and links: [DESIGN.md](DESIGN.md). The Boost licence text is in [LICENSE-BOOST.txt](LICENSE-BOOST.txt).
