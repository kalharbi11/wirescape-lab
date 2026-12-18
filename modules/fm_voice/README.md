<!-- SPDX-License-Identifier: GPL-3.0-only -->
# FM Voice

Module ID: `essentials.fm_voice` (ABI 2, version 1). Category: Synth Voice. Workshop module (not yet in the lab).

A six-operator FM synth voice that plays DX7-style patches and sounds finished the moment it is added: pick a sound
from the **Patch** menu, play it, and shape it with a few musical controls. It has its own envelopes, so it needs no
ADSR or VCA after it: patch Pitch, Gate and Velocity from a keyboard (Notes to CV or MIDI to CV) and listen. It is
polyphonic: each channel of the pitch/gate cable is one voice, and a released note keeps ringing while the next
starts. For the warm, wide sound of the records, put Ensemble and Lush Reverb after it.

The engine is a port of the FM code in **Plaits** by Emilie Gillet (Mutable Instruments, MIT), with three fixes made for
Wirescape: it is tuned from the real sample rate, it applies each patch's transpose, and its detune follows the DX7
Mark I's pitch-dependent curve (measured by Pascal Gauthier for **Dexed**). The 32 factory voices are original,
written for this module from FM theory and dedicated to the public domain (CC0); no Yamaha or third-party patch data
is included. `bank/wirescape-fm-voice.syx` holds the same voices as a standard DX7 cartridge.

## The sounds
| Category | Voices |
|---|---|
| Keys | Tine Piano, Soft Tines, Glass Keys, Reed Keys |
| Bells | Crystal Bell, Tubular Bell, Marimba, Soft Vibes, Kalimba, Glass Chimes |
| Pads | Warm Pad, Glass Pad, Air Choir, Dark Drift, Shimmer Pad, Slow Bloom, Halo Pad |
| Strings | Soft Strings, String Haze |
| Brass | Soft Brass, Brass Pad |
| Organ | Drawbar Organ, Flute Organ |
| Bass | Round Bass, Pluck Bass, Sub Bass |
| Plucked | Harp, Bright Pluck, Nylon Pluck |
| Lead | Soft Flute, Clarinet Lead |
| Texture | Bowed Glass |

Every voice is level-matched (held sounds by loudness, struck ones by peak). Several pads and basses carry a
sub-octave layer, so they sound an octave lower than the note's fundamental alone would.

## Controls
All controls are offsets on top of the patch: at their defaults every voice plays exactly as written, and a change
of patch keeps your settings playable.
- `patch`: the voice, from the menu (category: name). A new patch takes effect on the next note; notes that are
  sounding finish with the voice they started with.
- `brightness` (-1..1): how strongly the modulators act, about 18 dB either way. Up is brighter and harder, down is
  rounder and closer to sine. The `Brightness` input adds to it (CV, ±1).
- `attack`, `decay`, `release` (-1..1): every operator's envelope, faster below 0, slower above (up to 8 times).
  Above 0, `attack` and `release` also set a minimum time (up to 3 s and 6 s), so even a piano can swell in and
  hang on like a pad.
- `detune` (0..1): spreads the operators apart, up to about 14 cents, for a wider, chorused sound.
- `feedback` (-1..1): the patch's operator feedback, up to 4 steps either way: grit and buzz up, purer down.
- `velocity` (0..2x): how much playing harder changes the sound. 1 is the patch as written; 0 makes every note the
  same. With nothing in the Velocity input, notes play at 0.8.
- `vibrato` (0..1): added vibrato (5.4 Hz, up to about ±0.6 semitone), like a mod wheel. The `Mod` input adds to it.
- `transpose` (±24 semitones), `level` (dB).

| Port | Direction | Hint | Poly | Notes |
|---|---|---|---|---|
| `pitch` | input | pitch | poly | 1 V/oct, 0 V = middle C (MIDI 60) |
| `gate` | input | gate | poly | note on above 0.5, off below 0.25 |
| `velocity` | input | cv_uni | poly | sampled at note-on; unpatched = 0.8 |
| `trigger` | input | trigger | poly | starts the note again while the gate is held; with no gate held it plays a 0.2 s note |
| `brightness_cv` | input | cv_bi | poly | adds to Brightness |
| `mod` | input | cv_uni | poly | adds to Vibrato |
| `out` | output | audio | poly | one voice per channel |

| Parameter | Name | Range | Default | Unit | Notes |
|---|---|---|---|---|---|
| `patch` | Patch | 0 to 31 | 0 | - | stepped, not modulatable, menu of names |
| `brightness` | Brightness | -1 to 1 | 0 | - | |
| `attack` | Attack | -1 to 1 | 0 | - | |
| `decay` | Decay | -1 to 1 | 0 | - | |
| `release` | Release | -1 to 1 | 0 | - | |
| `detune` | Detune | 0 to 1 | 0 | - | |
| `feedback` | Feedback | -1 to 1 | 0 | - | |
| `velocity` | Velocity | 0 to 2 | 1 | x | |
| `vibrato` | Vibrato | 0 to 1 | 0 | - | |
| `transpose` | Transpose | -24 to 24 | 0 | st | stepped, not modulatable |
| `level` | Level | -24 to 12 | 0 | dB | |

Saved state: a version word only. Notes start on the exact sample the gate rises; knobs and pitch are read every 16
samples. No latency. Any sample rate. CPU: about 7% of one core for 16 voices with every release ringing (measured with
`fm_voice_render bench`, Release build on the workshop PC).

## Files
- `fm/engine.h`: the FM engine (the Plaits port). `kernel.h`: one voice channel and the controls. `dsp.h`: the adapter.
- `bank/make_bank.py`: the factory voices as readable data; it writes `bank.h`, the menu in `presentation.json` and the
  `.syx` cartridge. `bank/calibrate.py` measures loudness and writes `bank/gains.json`.
- `render.cpp` (`fm_voice_render`): `measure` (loudness, brightness, pitch, release per voice), `pack <dir>` (the listening
  pack), `bench`.
- `DESIGN.md`: how it works, what changed from upstream and why, and how it moves to Core 2.

## Credits
- Plaits by Emilie Gillet (Mutable Instruments), MIT: the six-operator engine, algorithms and DX7 unit conversions.
  Notice in `LICENSE-MIT.txt`.
- Dexed by Pascal Gauthier, Apache-2.0: the measured DX7 Mark I detune curve (constants only).
- Factory voices: original, CC0.
