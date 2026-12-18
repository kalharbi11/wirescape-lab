<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Acid Voice

Module ID: `essentials.acid_voice` (ABI 2, version 1). Category: Synth Voice. Workshop module (not yet in the lab).

A monophonic acid bassline voice with **no sequencer inside**. An oscillator (saw to square) goes through a resonant
four-pole low-pass filter that a decay envelope sweeps, and its own amplitude envelope shapes each note, so it needs no
ADSR or VCA after it. What a sequencer normally tells this kind of voice (pitch, note length, accent, slide) arrives as
CV, so anything can play it: a keyboard, Groove, or a sequencer of your own. It is monophonic per channel: each channel
of the pitch/gate cable is one independent voice (up to 16), and a new note on a channel takes over from the last one.

The sound is **Open303**, the open-source bass synthesizer by **Robin Schmidt** (rs-met.com, MIT licence): its oscillator
tables, filter model, envelopes, accent and slide handling and output filters are rewritten here as a plain kernel, with
a few changes listed below and in `DESIGN.md`. See "Credit".

Not listened to by a person yet. The kernel was compared sample by sample with the original Open303 built from its
source (see `DESIGN.md`), but nobody has judged the sound, the presets or the accent and slide rules by ear.

## Ports
| Port | Direction | Hint | Poly | Notes |
|---|---|---|---|---|
| `pitch` | input | pitch | poly | 1 V/oct, 0 V = middle C (MIDI 60); a pitch jump of more than 25 cents in one sample, with the gate held, starts a new note |
| `gate` | input | gate | poly | note on above 0.5, off below 0.25 |
| `accent` | input | cv_uni | poly | read when a note starts: above 0.5 makes it an accent |
| `slide` | input | cv_uni | poly | the slide flag: above 0.5 at a note's start marks it (see "Accent and slide") |
| `velocity` | input | cv_uni | poly | read when a note starts: 0.79 or more (100 of 127) is an accent; ignored when nothing is patched |
| `trigger` | input | trigger | poly | starts a note again; with no gate held it plays a 0.2 s note |
| `out` | output | audio | poly | one voice per channel |

## Parameters
| Parameter | Range | What it does |
|---|---|---|
| `waveform` | 0..1 (default 0) | 0 is the saw, 1 is the square; in between mixes the two |
| `cutoff` | 200..12000 Hz, log (800) | the filter's base frequency; the envelope sweeps up from here |
| `resonance` | 0..100 % (55) | filter feedback: from plain, through squelchy, to a ringing whistle near 100 |
| `env_mod` | 0..100 % (60) | how far the decay envelope opens the filter; the amount depends on the cutoff, as on the original |
| `decay` | 30..3000 ms, log (400) | how fast the filter closes again after a normal note (a time constant) |
| `accent` | 0..100 % (70) | how much an accented note adds: louder, a stronger sweep that does not follow Env Mod |
| `slide_time` | 5..500 ms, log (60) | how long a slide takes to reach the new pitch |
| `level` | -24..+12 dB (-9) | output level. The default is -9 dB because Open303 peaks at 1.1 on a plain note and 2.6 on an accented one at 0 dB |
| `tune` | -100..+100 ct (0) | fine tune |
| `transpose` | -24..+24 st (0), stepped | moves every note; not modulatable |
| `accent_decay` | 30..3000 ms, log (200) | the filter decay on accented notes (they are usually snappier) |
| `attack` | 0..30 ms (0) | softens the start of the filter sweep |
| `accent_attack` | 0..30 ms (15) | softens the start of the accent sweep: the "wow" at the start of accented notes |
| `amp_decay` | 30..4000 ms, log (1230) | how fast a held note fades by itself; short values make plucked notes, long ones hold |
| `fb_highpass` | 10..400 Hz, log (150) | a high-pass inside the filter's feedback loop: lower keeps more bass when the resonance is high, higher makes it thinner and tighter |
| `slide_mode` | Auto, Legato, Marks this note, stepped | how the Slide input and held notes are read; not modulatable |

Every control except `transpose` and `slide_mode` can be modulated. The filter reads its knobs every 16 samples, so
fast cutoff modulation is smooth but stepped at about 3 kHz at 48 kHz. `accent`, `decay` and `accent_decay` are
latched when a note starts, as on the original; a change takes effect on the next note.

## Accent and slide
Both are decided **when a note starts**, so a patch must set them before or on the gate's rising edge. A note starts on
a gate rise, a trigger rise, or a pitch jump of more than 25 cents in one sample while the gate is held.

- **Accent.** A note is accented when the `accent` input is above 0.5, or when a `velocity` cable is patched and its
  value is 100/127 (about 0.79) or more. An accented note is louder, takes `accent_decay` instead of `decay`, adds a
  second sweep scaled by `accent` that is smoothed by `accent_attack`, and releases slower (50 ms, not 1 ms).
- **Slide** glides the pitch to the new note without restarting the envelopes, and it needs a sounding note to glide
  from. The Slide Mode parameter chooses how a glide is requested:
  - **Auto** (default). If the `slide` input is patched: the flag on one note makes the **next** note glide in, as the
    original's sequencer does (its slide flag on step N makes step N+1 the glide target, with the gate held). The gate
    may drop for up to 30 ms between the two notes. If `slide` is not patched: legato, i.e. a note that starts while
    the gate is still held glides (play overlapping keys).
  - **Legato.** The `slide` input is ignored. Only a note that starts while the gate is held glides.
  - **Marks this note.** The flag at a note's start makes **that** note glide in from the previous one. With `slide`
    unpatched this behaves as Legato.
- Without a glide, a new pitch under a held gate starts the note again (envelopes restart). That is what happens in
  Auto with `slide` patched on a note whose previous note had no flag: Groove's full-length gates, for example.
- A glide to the same pitch as the note before is allowed. Notes of the same pitch with the gate held all the time
  cannot be told apart from one long note; use the `trigger` input for repeats.

## Patches
**Keyboard.** `midi_in` (or Notes to CV) `pitch`, `gate` and `velocity` into Acid Voice, `out` to Output. Hit a key
hard (velocity 100 or more of 127) for an accent; overlap two keys to slide into the second. Slide Mode `Auto` with
nothing in `slide` does exactly that. Choose a preset such as Classic Acid, turn Cutoff and Resonance by hand while
playing.

**Groove.** A Groove track gives pitch, gate and two mod lanes: patch `t1_pitch` to `pitch`, `t1_gate` to `gate`,
`t1_mod1` to `accent` and `t1_mod2` to `slide`, and set both mod lanes to sample-and-hold with a range of 0..1 and
threshold 0.5 (a step with Mod 1 on is an accent; a step with Mod 2 on slides into the next step). Keep the gate
length shorter than a full step so notes are separate, and make it full length (or leave less than 30 ms of gap) on the steps that
should slide into the next note, so the voice is still sounding when the next note starts. Slide Mode `Auto`.

**Bass in a mix.** Clean Sub or Long Decay Bass, `level` -9, then a Compressor or Glue.

## Presets
Classic Acid, Squelch, Clean Sub, Long Decay Bass, Slide Lead, Driven Rubber. They are first guesses written from the
settings' descriptions; nobody has listened to them yet, so expect to adjust them.

## What was changed from Open303
Same structure, same numbers, rewritten as one allocation-free header (`dsp/acid.h`, standard library only).
Changed: Open303's own note list and sequencer are gone (notes arrive as events from the adapter); the oscillator
tables are built with a small FFT when the module is prepared (about 197 KB of host memory) instead of Open303's FFT
code; a per-sample `pow()` became `exp2`; the filter's unused modes were left out; the state is flat so it can be saved
and restored; and there is an output soft ceiling (linear to 1, then a knee towards 2) that Open303 does not have. The
adapter (`dsp.h`) is new: gate, trigger and pitch edges to notes, the accent and slide rules above, and the knobs.

## Credit and licence
The sound comes from **Open303** by Robin Schmidt (www.rs-met.com), MIT licence, copyright 2009:
https://github.com/RobinSchmidt/Open303 (also on SourceForge). The licence text is kept in `LICENSE-MIT.txt`. The
module is GPL-3.0-only, as the rest of the app; the MIT parts keep their notice. "Open303" is the project's name; this
module is not made by, or approved by, its author. The name, ports and controls use no one else's product names.
Details and every change are in `DESIGN.md` and `AUDIT.md`; the list of outside sources is `notes/SOURCES.md`.
