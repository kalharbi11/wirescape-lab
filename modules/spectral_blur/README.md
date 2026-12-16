<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Spectral Blur (`fx.spectral_blur`)

One control, **Blur**, takes a patch from its separate parts to a single slowly evolving wash, and back. At 0 the input passes untouched. On the way up, attacks soften into swells and the parts sink behind a veil while a wash made from their own spectrum takes over at the same loudness. At 1 only the wash is left.

## Ports
| ID | Direction | Notes |
|---|---|---|
| `left`, `right` | in | Audio, polyphonic cables summed. If only one is patched, it feeds both sides |
| `freeze` | in | Gate: while high, the wash holds. Same as the Freeze switch |
| `left`, `right` | out | Audio |

## Parameters
| Slot | ID | Range (default) | What it does |
|---|---|---|---|
| 0 | `blur` | 0-1 (0.5) | Separate parts to one wash. Made for modulation: fast LFOs and steps don't click |
| 1 | `time` | 1-60 s (12) | How long the wash remembers: roughly its fade to -60 dB at full Blur. The memory shortens as Blur goes down, so coming back clears the air |
| 2 | `spread` | 0-1 (0.1) | Smear across pitch. 0 keeps every pitch, low values thicken like an ensemble, 1 melts chords into a cluster |
| 3 | `tone` | -1-1 (-0.15) | Tilts the wash darker or brighter (6 dB per octave at the ends), with its loudness matched (by up to 9 dB) |
| 4 | `width` | 0-1 (0.7) | 0 = mono wash, 0.5 and above keeps each sound's side, 1 = the two sides fully independent. Below 150 Hz the sides stay together |
| 5 | `freeze` | off/on (off) | Holds the current wash for ever, still moving. New input no longer enters it but still passes in the direct sound |
| 6 | `mix` | 0-1 (1) | Untouched input against the blurred result, at matched loudness |

## Patch ideas
- **Breathing patch:** put the whole mix through it and drive Blur with a very slow LFO or smooth random. The parts come and go out of one cloud.
- **Play over your own past:** Blur around 0.5, then raise Freeze on a chord you like and keep playing.
- **Density to blur:** send the envelope of a busy part, slewed, into Blur, so the patch melts when it gets crowded.

## Good to know
- The direct sound has no latency. The wash is deliberately late: a new note reaches it in about half a second.
- Time, Spread, Tone, Width and Freeze are read every 0.17 s (at 44.1 kHz and up); Blur and Mix on every sample.
- A frozen or sounding wash isn't saved with the patch.

## Credits
Original code. The ideas come from PaulStretch by Nasca Octavian Paul, kept alive in PaulXStretch by Jesse Chappell (long windows and random phases, spreading on a pitch axis), and from the SuperCollider community's spectral tools: PV_MagSmear, and PV_MagSmooth by Dan Stowell. The FFT layout follows our own `sound.spectral`. Details: [DESIGN.md](DESIGN.md).
