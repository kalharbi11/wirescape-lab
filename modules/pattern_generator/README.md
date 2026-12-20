<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Pattern Generator (`essentials.pattern_generator`)

Writes whole grooves for the [Sequencer](../sequencer/README.md) and sends them into its **Pattern In**. Thirty
curated styles from house, techno, UK garage, breaks and jungle, Afro house, amapiano, gqom, afrobeats, baile funk,
dembow, dancehall, soca, cumbia, salsa and bossa clave music, Arabic rhythms (maqsum, baladi, saidi), 12/8 bell
music and a Euclidean family. Play it by hand (style, density, fills, key), randomize it (mutate, seed), or leave it
to evolve every few bars.

The four Sequencer tracks are four roles: **T1 low drum** (kick, dum, surdo), **T2 backbeat or answer** (clap,
snare, rim, tek, clave), **T3 top** (hats, shaker, bell) and **T4 bass** (or chord stabs). Each style names its
lanes, e.g. amapiano: Kick, Clap, Shaker, Log drum.

## How to use it
1. Add a Sequencer and a Pattern Generator. Cable **Pattern** into the Sequencer's **Pattern In** (in Studio you can
   also map the generator to the Sequencer: a label replaces the cable).
2. Patch the Sequencer's T1-T3 gates into drum voices (T1 pitch follows the key, so a pitched kick stays in tune;
   T2/T3 alternate sounds such as open hats come as a higher key, +7 semitones, with a longer gate) and T4 pitch and
   gate into a bass voice.
3. Press play on the host transport. Turn Style; every change is in the Sequencer within a block.

## Ports
| Port | Kind | What |
|---|---|---|
| `evolve` | trigger in | one evolve step now (re-roll a share of the dice, as at a bar line) |
| `reset` | trigger in | back to generation 0: the un-evolved pattern of this seed |
| `pattern` | message out | Sequencer wire format v1: the whole pattern, then only the changed rows |

## Parameters
| ID | Range | Default | What |
|---|---|---|---|
| `style` | 30 styles | House | the curated groove |
| `variant` | 1-3 | 1 | curated alternates (e.g. salsa: son 3-2, son 2-3, rumba 3-2) |
| `density` | 0-100 % | 50 | 50 = the curated groove; lower keeps only the anchors; higher adds ghosts where the meter wants them |
| `mutate` | 0-100 % | 0 | seeded changes: moves, drops and adds hits, other bass notes; anchors move only above 80 % |
| `seed` | 0-9999 | 1 | which dice; the same seed always gives the same pattern |
| `evolve` | 0-100 % | 0 | every `every` bars this share of the dice is re-rolled; it also sets a mutate floor (35 % of itself) |
| `every` | 1, 2, 4, 8, 16 bars | 4 | how often Evolve acts (host bar lines) |
| `fills` | 0-100 % | 50 | fill hits on the last bar of every 4 (Sequencer A:B conditions), on free steps only |
| `shuffle` | 0-200 % | 100 | the style's swing per lane: 0 straight, 100 the style's, 200 double |
| `key` | C-B | A | root of bass, chords and the kick lane |
| `scale` | Style, minor, dorian, phrygian, major, mixolydian, minor/major pentatonic, harmonic minor, hijaz | Style | pitch material |
| `octave` | 1-4 | 2 | bass octave (A2 at 2) |
| `lane4` | Bass, Chords | Bass | T4 plays the bass line or 4-note chord stabs |
| `length` | Style, 1, 2, 4 bars | Style | lanes repeat up to this length (max 64 steps; a 2-bar clave never shortens) |
| `send` | button | 0 | send the whole pattern again |

Density, mutate, evolve, fills and shuffle are modulatable: map an LFO or a macro to them for a groove that breathes.

## What reaches the Sequencer
- **Notes:** drum hits with velocity from their weight (anchors loud, ghosts quiet), ghosts with chance 58-84 %;
  fills with condition A:B on the phrase's last bar; bass with ties for long notes; chords as 4 stacked scale thirds.
- **Swing per lane** (wire op `kSwing`, added to the Sequencer for this module): the Sequencer adds it to its own
  Swing knob, so leave that at 50 % for the style's feel. An older Sequencer ignores it.
- **When:** the whole pattern on the first block, when the cable is connected, after a graph rebuild and on Send;
  otherwise just the changed rows. Nothing while nothing changes.
- The Sequencer plays the generator's pattern instead of its saved one while its **Play Input** is on; the generated
  pattern is not written into the Sequencer's saved pattern.

## Readouts
Eight whole numbers carry a preview of the pattern to the pane, one 16-step page per 50 ms (see DESIGN.md).

## State
v1: seed, generation, the 256 dice, last bar, trigger latches. A rebuilt graph sends the whole pattern again.

## Credits
Original code and tables. Ideas: Euclidean rhythms (Godfried Toussaint, "The Euclidean Algorithm Generates
Traditional Musical Rhythms", 2005; E. Bjorklund's SNS algorithm), clave and timeline theory (Toussaint, *The
Geometry of Musical Rhythm*), density thresholds over weighted steps (the idea of Mutable Instruments Grids by
Émilie Gillet; none of its data), lock/re-roll evolution (the idea of Music Thing Modular's Turing Machine by Tom
Whitwell and Mutable Instruments Marbles' "déjà vu"; no code), SplitMix64-style hashing (Steele, Lea and Flood,
2014; public domain). Grooves from notes/research/sequence-generator.md. Full list in DESIGN.md and notes/SOURCES.md.
