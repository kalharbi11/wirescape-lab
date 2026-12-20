<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Drum Machine: design

Workshop item `drum-module` (contract: `notes/items/drum-module-contract.md`). Original code, written 2026-12-19.

## Shape (core2-ready)
| File | What | SDK? |
|---|---|---|
| `kernel/util.h` | hash randomness, noise, SVF, polyBLEP square, soft clip, envelope coefficients | no |
| `kernel/voices.h` | `Voice`: 13 drum kinds (8 tracks + 7 models, Model 1/2 pick one) | no |
| `kernel/params.h` | the 114-parameter table (ids, ranges, defaults, options) and lock-slot mapping | no |
| `kernel/machine.h` | `Pattern` (data slot layout), per-track sequencer, LFO, mixer, trigger/accent outputs | no |
| `dsp.h` | thin adapter: descriptor from the table, data-slot field table, beat clock, `Io` view | yes |
| `tests.cpp` | kernel and adapter tests; `--render <dir>` writes WAVs, `--bench` measures CPU | |
The kernel talks to the host through a template `Io` (param at a frame, beat per frame, reset edge, pattern,
input/out-connected flags, output pointers), so a core2 adapter only has to supply those calls.

## Voices
All one-shot, band-limited where it matters, a de-click fade (3 ms) when a ringing voice is retriggered, an 8 Hz
DC blocker, and a voice stops costing CPU once it falls below -80 dB. Decays are T60 times.
- **Kick:** sine swept from up to 7x the base (50 Hz x Tune) down to the base (Sweep sets depth and time, 6-36 ms);
  a curved `(1+x)e^-x` amplitude envelope that holds before it falls; a 3 kHz band-passed noise click (Attack);
  Tone sets a low-pass (80 Hz-14.5 kHz) and how hard the body is shaped. From the TR-808 bass drum analysis
  (Werner, Abel, Smith, DAFx-14) reduced to a pitch envelope, and the usual 909-style recipe.
- **Snare:** two modes at 1 : 1.62 with a 10 ms pitch drop, plus noise through a 1.2 kHz high-pass and a Tone
  low-pass; Snappy is the noise level (909-style two-oscillator body + noise).
- **Clap:** noise band-passed at 0.8-2.8 kHz (Tone), four 2 ms bursts about 10-12 ms apart (spacing varies per hit),
  then a tail of length Decay.
- **Hats and cymbal:** six polyBLEP squares at the frequencies published for the TR-808 metallic oscillators
  (205.3, 304.4, 369.6, 522.7, 540, 800 Hz x Tune; Werner, Abel, Smith, ICMC-SMC 2014), a little noise, band-pass
  then high-pass (Tone moves both), random start phases per hit. Cymbal: x1.25 bank, more noise, two-stage decay.
  The closed hat chokes the open hat (2 ms).
- **Models:** Tom / Conga / Rim / Clave are swept sines with an inharmonic second partial and a band-passed noise
  strike (ratios from the listening sketches: conga 1.58, rim 455 + 1670 Hz); Cowbell is the 808 pair of squares
  (540 : 800 Hz) through a Q 3 band-pass at 2.64 kHz with a fast + slow envelope ("More Cowbell", AES 2014); FM is
  two-operator FM (Chowning 1973), Tone = ratio 1-4.5, Sweep = index; Metal is an inharmonic six-square bank
  through a resonant band-pass.
- **Aliasing:** only the square banks are a risk. polyBLEP at both edges of each square; the test
  `hats_band_limited` checks the energy below 1.5 kHz of an open hat tuned +24 st (alias territory) stays under 2 %.
- **Feel:** every hit varies a little (+-3 cents, +-0.3 dB) even at Random 0; Random adds up to -12 dB, +-0.15 st,
  +-10 % decay and +-0.05 tone. Accent: x(1 + 0.6 Accent) level, +0.15 tone, more sweep/click/snap.
  Track Drive is a normalised rational soft clip (0 = bypass).

## Sequencer
- Clock: `<wirescape/beat_clock.h>` (clock cable with `clock_ppq`, else transport, else 120 BPM free-running);
  Reset restarts every track at step 0.
- Each track: step j plays at `j + swing/2 (odd j) + nudge/100` in the track's own steps (beat x 2/4/8/6 for
  1/8, 1/16, 1/32, 1/16T). A speed change or a transport jump resyncs to the next step without playing the ones
  in between; a fresh start in the first half step still plays step 0.
- Loop count = j / length (since reset) drives the conditions. Probability, Random and the noise seeds are
  counter-keyed hashes of (seed, track, step, ratchet), as in `rhythm_lanes`: no RNG state, same seed = same beat.
- Ratchet n repeats the step n times evenly inside it, with the same locks.
- Mute stops a track's hits (and its trigger output) and fades its sound out in 5 ms.
- A patched Trigs input channel plays its track on each rising edge (unaccented); the sequencer keeps counting.
- Locks: Level/Pan/Drive locks hold until the track's next hit; sound locks apply to that hit.

## Mix
Mix = tracks with `mix` On, or Auto and no cable on their own output (the engine's output `WS2_CONNECTED`, workshop
addition). Membership fades over 5 ms. Full Mix = every unmuted track. Equal-power pan (centre -3 dB). Track outputs
are mono, after Level and Drive, before Pan.

## Data slot
`pattern` = 8 x (`length`, `speed`, generated `count`, `steps`[64] of 48-byte rows) = 24,672 bytes. Rows past
`count` are empty, so the UI only writes rows up to the last one in use. Enum JSON names are lowercase ids
(`always`, `1:2`, ..., `not_first`; `1/8`, `1/16`, `1/32`, `1/16T`). Locks are floats clamped to -24..24 by the
host and to the target parameter's range by the kernel.

## CPU
`abi2_drum_machine_tests --bench` (one instance, all 8 tracks on every 16th, hats ratcheted x4, maximum decays, Metal
model, drive, random and LFOs on; 48 kHz, 128 frames, Release, khalid-pc while other builds ran): mean 128 us per
block = **4.8 % of real time**; worst block 1-2 ms (scheduler noise on a busy machine). Idle (empty pattern) is the
sequencer and mixer only. `tools/module_cpu_probe.py` needs a non-silent output and this module is silent without a
pattern (the probe feeds no pattern), so the bench above is the number to use.

## Sources
| Source | Author | Licence | Use |
|---|---|---|---|
| "A Physically-Informed, Circuit-Bendable, Digital Model of the Roland TR-808 Bass Drum Circuit", DAFx-14 | K. J. Werner, J. S. Abel, J. O. Smith | paper | kick recipe (pitch/amp envelopes, click) |
| "The TR-808 Cymbal: a Physically-Informed, Circuit-Bendable, Digital Model", ICMC-SMC 2014 | Werner, Abel, Smith | paper | six oscillator frequencies, band-pass/high-pass structure |
| "More Cowbell: a Physically-Informed, Circuit-Bendable, Digital Model of the TR-808 Cowbell", AES 137, 2014 | Werner, Abel, Smith | paper | 540/800 Hz pair, band-pass, two-stage envelope |
| "Synth Secrets" (cymbals, cowbells and claves; snare drums) | Gordon Reid, Sound on Sound | articles | qualitative recipes |
| "The Synthesis of Complex Audio Spectra by Means of Frequency Modulation", JAES 1973 | J. Chowning | paper | FM model |
| "Linear trapezoidal integrated SVF" (technical paper, 2013) | Andrew Simper (Cytomic) | paper | the filter |
| "Antialiasing oscillators in subtractive synthesis", IEEE SPM 2007 | V. Valimaki, A. Huovilainen | paper | polyBLEP |
| Plaits drum classes (`plaits/dsp/drums/`, `pichenettes/eurorack`) | Emilie Gillet | MIT | read as a reference (hat structure, metal ratios); no code copied |
| DaisySP drums (`electro-smith/DaisySP`) | Electrosmith | MIT | read as a reference; no code copied |
| Conditional trigs, parameter locks, ratchets (as conventions) | Elektron manuals | n/a | feature names and meanings only |
No recordings, samples or proprietary patch data are used.

## Not done / open
- The custom Studio pane (step grid, track select, step edit with locks) is the UI session's work; until then the
  generic panel shows the knobs and the pattern can only be edited in patch JSON.
- Only one pattern per instance; no chaining, fills or Euclidean writer yet. 14 parameters are spare.
- Not listened to by the owner yet: the WAVs are in `app/local/drum-module/renders-module/`.
