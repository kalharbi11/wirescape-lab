<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Shape LFO (`essentials.shape_lfo`)

An LFO with seven shapes, a phase offset, rates synced to the beat as musical divisions (bars, note
lengths, dotted and triplet) or free in Hz, and **controlled random steps**: a pattern of up to 16 values
that loops, changes by chance as the playhead enters each step, and snaps to levels. Mono in v1, like
Random. Workshop module (brief H); Studio draws the wave and a playhead from its readouts.

## Ports
| Dir | ID | Hint | Meaning |
|---|---|---|---|
| in 0 | `clock` | `GATE` | beat source: one beat per `clock_ppq` rising edges. Unpatched: the transport (as Random) |
| in 1 | `reset` | `TRIGGER` | rising edge: restart. Sync: the beat is 0 now. Free: the phase restarts at 0. Both: the random pattern restarts from its seed |
| out 0 | `out` | `CV_BI` | `clamp(shape × depth + offset, −1, 1)` |
| out 1 | `phase` | `CV_UNI` | the cycle phase 0..1 (after the `phase` offset) |
| out 2 | `step` | `TRIGGER` | 1 ms pulse at each cycle start, and for the random shapes at every step |

## Parameters
| # | ID | Range | Default | Meaning |
|---|---|---|---|---|
| 0 | `shape` | 0–6 | 0 | Sine, Triangle, Ramp up, Ramp down, Square, Random steps, Smooth random |
| 1 | `sync` | 0–1 | 1 | `Hz` (free) or `Sync` (divisions). Not modulatable |
| 2 | `division` | 0–20 | 5 (`1`) | cycle length when synced: `16` `8` `4` `3` `2` `1` bars, `1/2.` `1/2` `1/4.` `1/2T` `1/4` `1/8.` `1/4T` `1/8` `1/16.` `1/8T` `1/16` `1/16T` `1/32` `1/32T` `1/64` |
| 3 | `rate` | 0.01–40 Hz (log) | 1 | cycle rate when free |
| 4 | `depth` | 0–1 | 1 | |
| 5 | `offset` | −1–1 | 0 | |
| 6 | `phase` | 0–360° | 0 | added to the cycle phase |
| 7 | `skew` | 0–1 | 0.5 | Triangle: where the peak is (0 ramp down, 1 ramp up). Square: the high fraction |
| 8 | `steps` | 1–16 | 8 | random shapes: steps per cycle |
| 9 | `change` | 0–1 | 0 | random shapes: chance a step gets a new value each time the playhead enters it (0 loops forever) |
| 10 | `levels` | 1–16 | 1 (`Off`) | random shapes: 2..16 snap the values to that many even levels across −1..1 |
| 11 | `seed` | 0–65535 | 0 | 0 = the engine's per-instance seed, 1..65535 = a fixed pattern |
| 12 | `clock_ppq` | 1–24 | 1 | clock edges per beat |
| 13 | `slow` | 0–5 | 0 (`Off`) | Slower: the cycle gets 2, 4, 8, 16 or 32 times longer, synced or free |

All are automatable; `sync`, `seed`, `clock_ppq` and `slow` are not modulatable.

## Slow cycles
Set Slower, then the rate. The display shows the cycle's real length. Three minutes: `Hz`, 0.18 Hz, `÷32`; or `Sync`,
`8` bars, `÷8` (64 bars, 2 min 8 s at 120 BPM). The longest are 512 bars synced and 53 minutes free.

## Behaviour
- **Sync** locks the cycle to the bar grid: phase = `fract(beat / division + phase/360)`, the beat as in
  Random (cable, or the transport; free-running at its BPM while stopped, 120 BPM without one).
  **Hz** runs a free accumulator. Sync → Hz continues from the current phase; Hz → Sync jumps to the grid.
- **Random steps** holds the current step's value; **Smooth random** glides with an S-curve from each
  step's value to the next one's, passing through every step value. The pattern (16 slots) is drawn from
  the seed at reset. Changing `steps` or `levels` redraws nothing, so both are instant and reversible.
- **Readouts** (display only): `phase`, `value`, `pos` (the step), `cycle_s` (cycle length in seconds)
  and `pat0`..`pat3` (the 16 heard step values, 6 bits each).

Demos: `demos/steps-to-filter.json`, `demos/sync-sine.json`. Tests: `abi2_shape_lfo_tests`.
