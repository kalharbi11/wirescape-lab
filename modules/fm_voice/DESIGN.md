<!-- SPDX-License-Identifier: GPL-3.0-only -->
# FM Voice: design

Item `fm-voice` (`notes/items/fm-voice.md`); research in `notes/research/fm-voice.md`.

## Goal
A player's FM instrument: choose a sound, play it, shape it with a few controls that work on every patch, the way a
DX7 emulator with a good bank does. Not an FM programming panel. Curation over coverage.

## Sources
| Part | Source | Licence | Use |
|---|---|---|---|
| `fm/engine.h` | Plaits `plaits/dsp/fm/` and `oscillator/sine_oscillator.h`, pichenettes/eurorack commit `f4cfa7697095a28d292bff758beb51deb49b5a86` (the commit Macro Oscillator pins) | MIT, Emilie Gillet | ported, header-only, no stmlib |
| detune curve, fixed-mode detune step | Dexed `source/msfa/dx7note.cc` (Pascal Gauthier's DX7 measurements) | Apache-2.0 | constants only, as in Macro Oscillator's `voice-transpose-detune.patch` |
| factory voices | written for this module | CC0 1.0 | `bank/make_bank.py` |

## Engine choice
Plaits' FM code was chosen over MSFA/Dexed: it is float, already in the build (native and WASM), runs at any sample
rate, and Macro Oscillator's fixes for it were already proven (`six_op_tuning`, 2026-12-17). The research suggested an
A/B render against MSFA first; that was **not done** (it would need a second port only to compare). The tests check
what the A/B would have caught first: tuning within 0.2 cents at 48 and 44.1 kHz, transpose, and the Mark I detune
curve at three pitches. If the owner hears a difference from Dexed that matters (envelope shapes are the likeliest:
upstream's constant-time segments are an approximation, see its comments), MSFA is the fallback, behind the same
kernel interface.

## What changed from upstream (all marked `Wirescape:` in `fm/engine.h`)
- **Tuning:** frequencies come from the real sample rate. Upstream's engine passed the hardware codec's 47872.34 Hz,
  which put every note 4.6 cents sharp at 48 kHz (Macro Oscillator's `tuning-48k.patch`).
- **Transpose:** the patch's transpose byte (24 = none) is added to the key number, so pitch, keyboard level scaling and
  rate scaling all follow, as on the DX7 (Macro Oscillator's `voice-transpose-detune.patch`).
- **Detune:** ratio-mode detune follows the Mark I's pitch-dependent width (about 13.9 cents for +7 steps at C2, 8.4 at C4,
  3.5 at C7) instead of a fixed 1.5 cents per step; fixed-mode detune is +0.96 cents per step above 7 only.
- **Player controls,** applied inside the voice so they act on every operator of any patch:
  - per-stage envelope time scales (attack = stage 1, decay = stages 2-3, release = stage 4) and, above 0, a cap on how
    fast attack and release may go, so "Attack" can slow an instant attack (`kernel.h` `apply_controls`);
  - a level offset on modulators only (Brightness), in the DX level domain and limited by each operator's headroom,
    like upstream's own brightness but signed and ±24 TL units (±3 octaves of index, about ±18 dB);
  - a scale on every operator's velocity sensitivity;
  - feedback made continuous with an offset (0 stays exactly off);
  - extra detune spread across operators (`kSpread`, alternating sides, ratio mode only).
- **Velocity** goes straight in (0..1). Macro Oscillator squashed it (Plaits' `1.3v/(0.3+v)` accent curve).
- **Removed:** upstream's "sustain" (free-running / envelope scrubbing) mode and its `RenderAtSample`.
- **LFO sample-and-hold** draws from a per-voice generator instead of stmlib's global one (no shared state).
- **Idle:** a released voice whose carriers have finished their envelopes and fallen below -74 dB stops rendering;
  a patch whose release level (L4) is above 0 keeps sounding, as on the DX7.
- The 32 algorithms and the opcode compiler are upstream's, as constexpr data; the render-call table is built once per
  module instance in `prepare` and shared read-only by its voices.

## Voices and notes
- One poly channel is one voice. A channel owns two engine voices and alternates at each note-on when the current
  one still sounds, so a release rings on under the next note (upstream's six-op engine does the same).
- Gate edges are found on every sample with hysteresis (on above 0.5, off below 0.25); the block is split at the edge,
  so a note starts on its sample. Velocity is read at that sample. Knobs and pitch are read every 16 samples.
- A trigger while the gate is held restarts the note on the other voice (Core 2's "a source that retakes a voice keeps its
  gate high and pulses a trigger"). A trigger with no gate held plays a 0.2 s note.
- A new patch takes effect at the next note-on. Sounding notes keep their patch, so browsing never clicks.
- Output: each voice is `0.25 x patch gain x level`, through upstream's soft clipper. Patch gains come from
  `bank/calibrate.py`: held voices to -22 dB RMS and struck voices to a 0.3 peak at C4 velocity 0.8 (so a four-note chord stays near
  0 dBFS), none above 0.9 at
  C2-C6.

## The factory bank
No clearly licensed DX7 bank exists that sounds good (research §7), so the 32 voices were written from FM theory for
this module: carrier/modulator ratios for the harmonic content (1:1 for saw-like, 1:2 for odd harmonics, 3.5 and
1.41 for bells, 14 for an electric-piano tine), modulator envelopes for how brightness moves in time, velocity
sensitivity on modulators for touch, keyboard scaling to calm the top end, detuned carrier pairs for width. They lean
toward the owner's taste (pads, keys and bells that sit under Ensemble and Lush Reverb). `bank/make_bank.py` is the
source: readable, one `op(...)` per operator, DX numbering. It writes the packed 128-byte DX7 voice format, so the same
data loads into any DX7-compatible synth (`bank/wirescape-fm-voice.syx`) and user `.syx` voices will load the same way.

They were checked by measurement, not by ear (`fm_voice_render measure`): pitch found where it should be (bells and the
sub-octave pads excepted, by design), brightness at 50 ms / 1 s / end of note, loudness, release time, nothing left
sounding after release. **The owner has not listened yet**; voices that don't earn their place should be replaced in
place (same index, new data), which changes saved patches using them, or kept and new ones appended.

## Saved patches
`patch` is an index into the shipped bank. Indices are permanent: new voices are appended (raise the parameter's maximum;
widening a range is allowed), never reordered or removed. The menu labels come from `presentation.json`, written by
`make_bank.py`. Changing a voice's data changes how saved patches using it sound; do it only on purpose.

## Not built (next steps)
- **User `.syx` import.** The plan: a data slot holding one 128-byte packed voice plus a `source` parameter appended at the
  end (Bank / User), so a saved patch carries its own voice. Studio would parse the file (4104-byte cartridge or 163-byte
  single voice, clamping every byte; `fm::Patch::unpack` already clamps) and send the chosen voice; nothing parses on the
  audio thread. Needs Studio UI and a check that `setData` while notes are held is clean.
- **A second library** behind the same menu, e.g. a four-operator OPM/OPN set through ymfm (BSD-3). Only if it earns its
  place by ear; there is no licensed patch set for it either.
- An A/B against MSFA (above).

## Core 2
The DSP is plain C++17 with no SDK: `fm/engine.h` (engine) and `kernel.h` (`Channel`, `Controls`, `apply_controls`)
include only the standard library and each other; `bank.h` is constexpr data. They follow Core 2's kernel rules (brace
defaults, no allocation, no I/O, no writable globals; the one function-local static is a const sine table filled once).
Moving it is: copy `fm/`, `kernel.h`, `bank.h` into the module's `dsp/`, write a Core 2 adapter equal to `dsp.h` (pitch,
gate, velocity, trigger CV per channel, the same 11 parameters), and a `module.json` with the patch menu. The adapter's
note handling is the only part with logic; `tests.cpp` cases port as they are.
