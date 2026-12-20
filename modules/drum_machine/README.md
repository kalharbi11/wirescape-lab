<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Drum Machine

`essentials.drum_machine`, module version 1, category Sequencer. Eight synthesized drum tracks with their own
step sequencer (per-step locks, probability, ratchets, conditions, nudge, accent, per-track swing, random level,
length and speed), per-track outputs, a Mix that leaves out the tracks you patched, a Full Mix, and poly trigger and
accent outputs that can play other modules. Synthesis only, no samples. The contract (IDs, ranges, pattern layout)
is `notes/items/drum-module-contract.md` in the workshop; this file is the short version.

## Tracks
| # | Track (`id`) | Voice | Sound controls |
|---|---|---|---|
| 0 | Kick (`kick`) | swept sine, curved envelope, click | Tune, Decay, Attack, Tone, Sweep |
| 1 | Snare (`snare`) | two membrane modes + noise | Tune, Decay, Tone, Snappy |
| 2 | Clap (`clap`) | four noise bursts + tail | Decay, Tone |
| 3 | Closed Hat (`ch`) | six-square metallic bank, chokes the open hat | Tune, Decay, Tone |
| 4 | Open Hat (`oh`) | same bank, longer | Tune, Decay, Tone |
| 5 | Cymbal (`cym`) | same bank plus noise, two-stage decay | Tune, Decay, Tone |
| 6, 7 | Model 1, Model 2 (`m1`, `m2`) | Tom, Conga, Rim, Cowbell, Clave, FM or Metal | Model, Tune, Decay, Tone, Sweep |

## Ports
| Port | Dir | Hint | Meaning |
|---|---|---|---|
| `clock` | in | gate | Clock edges (`clock_ppq` per beat). Unpatched: the host transport, or 120 BPM free-running |
| `reset` | in | trigger | Restart the pattern at step 0 (beat 0) |
| `trigs` | in | trigger, poly | Channel n plays track n. A patched channel replaces that track's sequencer |
| `kick` ... `m2` | out | audio, mono | Each track after Level and Drive, before Pan |
| `mix_l`, `mix_r` | out | audio, stereo pair `mix` | Tracks whose own output has no cable (per track `mix`: Auto / On / Off) |
| `full_l`, `full_r` | out | audio, stereo pair `full` | Every unmuted track |
| `trigs` | out | trigger, poly 8 | The hits each track plays (1 ms pulses, ratchets included) |
| `accents` | out | cv_uni, poly 8 | 1 after an accented hit, 0 after a normal one, held until the next hit |
Poly outputs carry min(8, the patch's channel limit) channels; Studio patches use 16, so all 8.

## Parameters (114, all modulatable and automatable)
Per track, `<track>_` + : `level` 0..1 (0.75), `pan` -1..1, `drive` 0..1, `random` 0..1 (per-hit level down to
-12 dB plus a little tune/decay/tone jitter), `swing` 0..1 (50 % to 75 % on the track's odd steps), `mute`,
`mix` (Auto/On/Off), `lfo_rate` (1/16 .. 16 bars, triplets), `lfo_depth` -1..1, `lfo_dest` (Level, Pan, Tune, Decay,
Tone, Drive). Sound: `tune` -24..+24 st, `decay` seconds (log), `tone`, `attack`, `sweep`, `snappy` 0..1, `model`.
Global: `level` (Mix and Full Mix), `accent` (how much louder and brighter an accented step is), `clock_ppq` 1..24
(4), `seed` 0..65535 (0 = the patch seed). The LFO is a triangle locked to the beat; Level/Pan/Drive move
continuously, Tune/Decay/Tone are taken at each hit.

## Pattern (data slot `pattern`)
Per track: `length_<t>` 1..64 (16), `speed_<t>` (`1/8`, `1/16`, `1/32`, `1/16T`), `steps_<t>`: up to 64 rows of
`on`, `accent`, `probability` 0..100, `ratchet` 1..4, `condition` (`always`, `1:2`, `2:2`, `1:4`, `2:4`, `3:4`,
`4:4`, `first`, `not_first`), `nudge` -50..50 (% of a step), `lock_mask` (bit n locks slot n) and `locks` (8 real
values). Lock slots: Level, Pan, Drive, then the track's sound controls in the order above. A lock replaces the
knob for that hit only (Level/Pan/Drive until the track's next hit). An empty pattern is silent. Example:
`demos/basic-beat.json`.

## Presets
`presets.json`: 808-ish Boom, 909-ish Punch, Techno Tight, Lo-Fi Dusty, Ambient Metals (knobs only; patterns
live in the patch).

## Credits
Original code. Recipes from published work: Werner, Abel and Smith's TR-808 papers (bass drum, cymbal and
cowbell circuits, 2014), Gordon Reid's "Synth Secrets" (Sound on Sound), Chowning's FM (1973), Simper's
state-variable filter, Valimaki and Huovilainen's polyBLEP. Mutable Instruments Plaits and DaisySP drum classes
(Emilie Gillet and Electrosmith, MIT) were read as references; no code copied. Details: DESIGN.md.
