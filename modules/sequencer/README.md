<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sequencer (`essentials.sequencer`)

A light four-track melodic step sequencer. Each track has 1-64 steps and its own speed; a step is a rest,
a note (one key or a chord of up to five), or a tie. Notes have velocity, gate length, chance, a condition
(A:B, first, not first) and two modulation values. It follows the host transport, or a patched clock, and
the pattern is edited live: every edit plays on the next step. Original code (workshop item `sequencer`).

## Ports
| ID | Kind | What it does |
|---|---|---|
| `clock` (in) | gate, first channel | Patched: drives the steps, `clock_ppq` pulses per beat (4 = one per sixteenth). Unpatched: the host transport drives them; host stopped = sequencer stopped |
| `reset` (in) | trigger | Rising edge: step 1 of every track plays now |
| `run` (in) | gate | Patched: the sequencer runs only while it is high (and Run is on) |
| `pattern_in` (in) | message events | Pattern edits from another module (wire format below) |
| `tN_pitch` (out) | pitch, poly | V/oct, key 60 (C4) = 0 V. One channel per chord voice |
| `tN_gate` (out) | gate, poly | 0/1 per chord voice. A legato note drops the gate for 1 ms so envelopes retrigger |
| `tN_velocity` (out) | 0-1, poly | The note's velocity |
| `tN_mod1`, `tN_mod2` (out) | 0-1 | The step's mod values, held from the last note or tie step reached |

`N` is 1-4. The poly outputs carry as many channels as the track's biggest chord (1-5); a smaller chord's
spare channels have their gate low and pitch held.

## Parameters
| ID | Range | Default | |
|---|---|---|---|
| `run` | toggle | on | Off: silent at once; the playhead keeps time so turning it on re-enters in step |
| `reset` | button | 0 | Rising edge = Reset input |
| `swing` | 50-75 % | 50 | Delays every second step of each track by (swing-50)/50 of a step |
| `clock_ppq` | 1-24 | 4 | Clock input pulses per beat |
| `tN_on` | toggle | on | The track starts or stops at the next bar line (at once while stopped) |
| `tN_mute` | toggle | off | Immediate; the playhead keeps moving and the mods hold |
| `use_input` | toggle | on | Play the pattern from Pattern In when one has arrived; off = the saved pattern |

## The pattern (data slot `pattern`)
The only place the pattern lives. Studio writes it with `setData`; patches save it under
`data.pattern`. Fields: `format` (1), and per track `tN_length` (1-64), `tN_speed`
(`1/32`, `1/16`, `1/8`, `1/4`, `1/2`, `1/16T`, `1/8T`), `tN_steps` (up to 64 rows). A row: `kind`
(`rest`, `note`, `tie`), `keys` (5 keys, root first), `key_count` (1-5), `velocity` (0-1), `gate` (1-100 %
of the step), `chance` (0-100 %), `condition` (`always`, `a_of_b`, `first`, `not_first`), `cond_a`,
`cond_b` (1-8), `mod1`, `mod2` (0-1). Rows past the array are rests; rows past the length are kept.

Timing: step j of a track starts at beat j / steps-per-beat from the beat origin (host beat 0 or the last
reset), so all tracks, and other modules on the host clock, stay in phase. Row = j mod length; loop =
j div length. `a_of_b` plays when loop mod B = A-1; `first` only in loop 0. A tie extends the note before
it and the last tie's gate sets the release; a note skipped by its condition or chance skips its ties.
Note and tie steps set mod1/mod2 whether they play or not; rests hold them. Chance is repeatable (a hash of
the instance seed, track and step).

## Pattern In (wire format v1)
`sequencer_wire.h` (plain C++17) has the format, an encoder and the receiver. Each edit is one message
event (`WS2_MSG_BYTES`, at most 1472 bytes) with an 8-byte header (`WSQ1`, version 1, op):
a whole pattern (`kBegin`, `kChunk`..., `kEnd`: 11 messages, the slot's exact bytes), one step (`kStep`),
a track's length and speed (`kTrack`), a swing per track (`kSwing`, added 2026-12-20 for the Pattern Generator:
while the input plays a track's swing is clamp(Swing + sent - 50, 50, 75); an older Sequencer ignores it), or
`kRelease` (back to the saved pattern). Nothing changes until
a whole-pattern transfer ends; the first single edit starts from the saved pattern. A sender includes
the header and calls `seqwire::encode_pattern(pattern, id, send)`.

The input pattern is not saved in the patch: the saved pattern stays what Studio edits. While the input
pattern plays, the pane says so (readout `source` = 1) and Play Input switches between the two.
It survives live graph edits (module state), not a patch reload.

## Readouts
`t1_step`..`t4_step` (row last reached, -1 off), `source` (0 saved, 1 Pattern In), `input_serial` (edits
applied from Pattern In, wraps at 2^24).

## State
v2 (v1 still loads): beat clock, each track's step pointer and on state, the input pattern and its swing per track. The saved pattern is the slot.

## Credits
Original code. The beat clock is the shared `<wirescape/beat_clock.h>`. The function set follows Groove
(`sequencing.groove`), which it does not replace.
