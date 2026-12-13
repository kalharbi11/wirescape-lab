<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Chord (`essentials.chord`)

Connect an event-note source (`host.keyboard.notes` or a sequencer `notes`) to Chord's `notes` input. Its `notes` output emits the incoming root plus up to four enabled signed semitone shifts, at the **same sample offset and velocity**. Defaults: root, +4 and +7 (major triad). `enable1..4` select additional voices; `shift1..4` each span -24..+24 semitones. Shifted notes outside MIDI 0..127 are omitted; duplicate pitches deliberately remain independent voices. Mode 0 is this shifts behaviour; modes 1 and 2 build named chords or diatonic chords from a key and scale (see Modes).

Chords are events, **not CV**. Route Chord's output into `essentials.notes_to_cv.notes` (#421), then its poly pitch/gate/velocity outputs into a voice/instrument. Raw `midi.to_cv.midi` is not a compatible Chord destination. All eight controls accept modulation cables (stepped, automatable and modulatable). The effective enable and semitone shift values are read at each incoming note-on offset. Changing enables or shifts while a note is held affects future note-ons only. Release, expression fan-out, and source-specific choke follow the stored voice IDs. The module holds at most 16 active input activations and 80 emitted/pending voices; when full, it declines new notes. Chord has no strum, arpeggiator, pattern or clock. Module-to-module note identity uses the source plus a tag derived from graph instance ID modulo 2048 (separate identity namespaces only while instances don't share that tag).

## Modes (chord-ui)

Nineteen parameters are appended after `shift4` (slots 8..26), all stepped, automatable and modulatable. `mode` defaults to 0, so old patches play exactly as before.

| id | range | default | meaning |
|---|---|---|---|
| `mode` | 0..2 | 0 | 0 Shifts (the four enables and shifts above), 1 Chords (a named chord per input pitch class), 2 Scale (diatonic chords from `key` and `scale`) |
| `c0`..`c11` | 0..15 | C major diatonic `1,0,2,0,2,1,0,1,0,2,0,3` | Mode 1: the chord for an input whose pitch class is k. 0 single note; 1..15 Major, Minor, Dim, Aug, Sus2, Sus4, (5), Maj7, m7, 7, m7♭5, 6, m6, add9, m9 (Studio's Groove chord order) |
| `inversion` | 0..3 | 0 | the lowest note moves up an octave this many times, capped at notes − 1 |
| `voicing` | 0..3 | 0 | Close, Drop 2 (second-highest −12, three notes or more), Spread (lowest −12), Open (+12 on sorted notes 2 and 4) |
| `octave` | −2..+2 | 0 | added to every chord note |
| `key` | 0..11 | 0 | Mode 2 key C..B |
| `scale` | 0..12 | 1 | Mode 2 scale, Quantizer's list without Custom (Chromatic, Major, Natural minor, … Whole tone) |
| `size` | 0..1 | 0 | Mode 2: Triads or Sevenths |

Mode 2 snaps the incoming key to the nearest scale note (the lower one on a tie); that note is the chord root, and the chord stacks every second scale note above it (3 or 4 notes, stopping at 127). Inversion, voicing and octave then apply in that order; notes outside 0..127 are dropped. Modes 1 and 2 emit at most five notes. Studio adds new Chords in mode 2 (Scale, C Major); loaded patches keep their saved mode.

Readouts (0029): `root` (root of the latest accepted chord, snapped in mode 2; −1 before any), `quality` (mode 1: the `c` value used; 0 otherwise), `held` (active input notes) and `count` (+1 per accepted chord, wraps at 2^24). Studio's Chord pane rebuilds the chord name and notes from these plus the parameters (`apps/studio/src/theory/chordVoicing.ts` mirrors the DSP steps).

Real MIDI devices and audio outputs are not used by module tests. Studio and WASM availability requires the corresponding catalogue/host build.

Reusing a live explicit `(source_id, channel, note_id)` is a producer error. Last wins: the new on releases the old chord, the next matching off releases the current chord, and another off is ignored. Anonymous repeated keys use LIFO release.

## Design and provenance

Original GPL-3.0-only C++ event transformer, with no third-party DSP or copied legacy chord/sequencer code. The public contract is issue #403, Coda's 2026-11-10 ruling, `docs/tasks/done/CHORD_MODULE_403.md`, and `docs/design/CHORD_GENERATOR_403.md`.

Output note IDs retain the original `source_id` and combine an 11-bit graph-instance tag with a 20-bit non-colliding sequence. Instance IDs differing by multiples of 2048 can alias at downstream fan-in; producers must avoid that configuration until a broader tag policy is approved. Input IDs of zero are valid. Reused explicit identities release their previous activation, but late identical note-offs cannot be distinguished from the replacement's off. Source choke emits only the corresponding owned note-offs, never a broad downstream choke affecting other generators; pending offs retry before new attacks.

Only a state version is persisted: active notes, pending releases and sequence counters are transient and reset silently. The native/document control adapter passes the graph instance ID as four little-endian configuration bytes, and `prepare` refuses missing or invalid instance configuration to prevent output identity collisions.
