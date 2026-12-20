<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Pattern Generator design

**Source:** original code and tables, written for the workshop item `sequence-generator` (2026-12-20). No outside code.
Grooves come from the research in `notes/research/sequence-generator.md` (written from domain knowledge by three
agents; rhythms are musical facts). The tables should be **checked by ear**; [L]-tagged grooves there (amapiano,
gqom, afrobeats kicks, khaleeji) are templates.

## Layers (core2-ready)
- `dsp/styles.h`: the curated tables (one string per lane per variant, weights 1-9 per step, letters for an
  alternate sound, bass rhythm + degrees + palette, chord stabs + progression). std only.
- `dsp/generator.h`: the kernel. `Generator::build(settings, pattern, swing)` is pure: settings + dice -> a whole
  `seqk::Pattern` (the Sequencer's slot layout) and a swing per lane. `reset(seed)`, `evolve(amount)`, `restore`.
  No SDK, no allocation, no I/O.
- `dsp.h`: the adapter. Reads params once per block (continuous ones in 1 % steps), runs the bar clock from the host
  transport and the trigger inputs, rebuilds only when something changed, diffs against what it sent and emits wire
  messages, writes the preview readouts, saves state.

## Decisions
- **Weights, not probabilities, in the tables.** One char per step says how important it is (9 anchor .. 1 ghost).
  Density is a threshold on it below 50 % and adds ghosts on metrically weighted free steps above; velocity and
  chance come from the weight. One string carries placement, accent and what density removes first.
- **Variation lives in the pattern.** Ghosts carry the Sequencer's chance; fills carry its A:B condition (B = 4 /
  the lane's bars) so they play on the last bar of every 4 without the generator acting on time. The Sequencer
  alone keeps the groove alive between generator changes.
- **Dice, not RNG state.** 4 x 64 u32 dice, hashed per purpose (drop, move, add, pitch). A seed gives generation-0
  dice; Evolve re-rolls each die with probability `evolve` at each phrase line (the Turing Machine / déjà vu lock
  idea). Same seed + same generation = same pattern, and state is just the dice.
- **Evolve alone is audible.** Mutate is max(mutate, 0.35 x evolve), so turning Evolve up means "wander".
- **Anchors are safe.** Weight-9 hits survive density 0 and move only when mutate is above 80 %.
- **Diffs over the cable.** Count is always 64 (rows past the length are rests) so a row edit never needs to shrink a
  track. Whole pattern (11 messages, ~12 KB) on first send, connect, state load, Send, or more than 32 changed rows;
  else `kStep` rows and `kTrack` lengths. The receiver swaps a whole pattern in at its end, so a style change never
  plays half-sent.
- **Evolve a 32nd early.** The phrase clock looks an eighth of a beat ahead so the new rows are in place when the bar
  starts (the Sequencer reads Pattern In at block start).
- **Per-lane swing needed a Sequencer change.** Styles shuffle hats but not kicks. Wire op `kSwing` (7) carries a swing
  per track; the Sequencer adds (sent - 50) to its knob while the input plays. Backward compatible: an older receiver
  rejects the unknown op. Sequencer state went to v2 for it; v1 still loads.
- **12/8 is ternary, not swing.** 6/8 Bell and Khaleeji use 12 steps at 1/8T.
- **Polymeter on purpose.** A lane string's length is its cycle; minimal's 5-step rim and footwork's 3-step clap repeat
  against 16 (lane length = cycle x repeats that fit the bars).
- **Preview by readouts.** Studio cannot read the pattern back from the engine, and computing it in Studio would copy
  the kernel. So the module pages its own pattern through the 8 readouts: `page` = lane x 4 + chunk (bits 0-3),
  length - 1 (4-9), speed (10-12), generation (13-23); `d1`-`d6` = 16 steps x 9 bits (level 3 bits: 0 rest, 1 tie,
  2/3/4 soft/mid/loud, +3 when chance or a condition applies; pitch offset 6 bits: drums 0/1 alternate sound, bass
  key - (root - 12), chords root - (C3 + key - 12)); `play` = each lane's step from the host beat, 6 bits each
  (all 63s when stopped). One page per 50 ms, so a 30 Hz reader sees every page within a second.

## Credits (ideas only, no code or data)
| What | Who | Licence / note |
|---|---|---|
| Euclidean rhythms, closed form, rotations | G. Toussaint, "The Euclidean Algorithm Generates Traditional Musical Rhythms" (Bridges 2005); E. Bjorklund (SNS, 2003) | published theory |
| Timelines, clave families, tresillo, standard bell | G. Toussaint, *The Geometry of Musical Rhythm* (2013) | published theory |
| Density threshold over weighted steps | Mutable Instruments Grids (Émilie Gillet) | idea only; code GPL-3, its node tables are not used (undocumented provenance) |
| Lock / re-roll evolution | Music Thing Modular Turing Machine (Tom Whitwell, CC-BY-SA hardware); Mutable Instruments Marbles "déjà vu" | idea only |
| Hash mixing constants | SplitMix64 (Steele, Lea, Flood 2014; Vigna's public-domain C) | public domain |
| Groove anatomy | Butler *Unlocking the Groove*; Peñalosa *The Clave Matrix*; Danielsen *Presence and Pleasure*; Polak 2010 | facts, see the research doc |
