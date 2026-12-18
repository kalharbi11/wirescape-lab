<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Acid Voice: design

Item `303-voice` (`notes/items/303-voice.md`); builder brief `prompts/PROMPT_L_303_voice.md`.

## Goal
A bassline voice in the acid tradition with the sequencer taken out: a saw/square oscillator into a resonant four-pole
filter swept by a decay envelope, with accent and slide. The voice is separate from whatever plays it, so a keyboard,
Groove or any future sequencer can drive it with CV. The sound comes from Open303; the work here is a clean kernel, an
adapter that turns CV into the notes Open303 expects, and honest rules for accent and slide.

## Sources
| Part | Source | Licence | Use |
|---|---|---|---|
| `dsp/acid.h` | Open303, Robin Schmidt (rs-met.com): `Open303.cpp`, `rosic_TeeBeeFilter`, `rosic_MipMappedWaveTable`, `rosic_AnalogEnvelope`, `rosic_DecayEnvelope`, `rosic_EllipticQuarterBandFilter`, `rosic_OnePoleFilter`, `rosic_BiquadFilter`, `rosic_LeakyIntegrator` and the sequencer's slide rule in `rosic_AcidSequencer` (https://github.com/RobinSchmidt/Open303, also SourceForge) | MIT, copyright 2009 Robin Schmidt | rewritten as one header, same structure and numbers; `LICENSE-MIT.txt` |
| `dsp.h`, `module.cpp`, tests, presets, docs | written for the workshop | GPL-3.0-only | the note logic and every control |

## Signal path
One voice per channel, all at the base rate unless said:
1. **Pitch.** The target frequency is `tuning x 0.0185813... x exp(0.0577622... x key)` (key = MIDI number, 60 + 12 x
   pitch + transpose + tune). A one-pole slew in Hz (`slide_time / 5` as its time constant) takes the oscillator to it;
   with slide off the slew is set to the target on a note start.
2. **Oscillator, 4x oversampled.** Open303's two 2048-point tables: a saw (rises 0 to 1, jumps to -1, rises to 0) and a
   square made by driving the saw through `tanh` (36.9 dB drive, offset 4.37), shifted half a period so the two mix in
   phase. Each table has 12 band-limited copies, one per octave (copy t keeps harmonics up to 1024 >> t), chosen from
   the phase increment. Linear interpolation; the mix is `(1 - w) x saw + w x 0.5 x square`. A 44.486 Hz one-pole high-pass
   follows the oscillator.
3. **Filter, 4x oversampled.** Open303's four-pole ladder in its TB-303 mode: coefficients from rational and polynomial
   fits of a cutoff as a fraction of the 4x rate (`b0`, `k`, `g`), resonance skewed by `(1 - e^(-3r)) / (1 - e^(-3))`,
   a one-pole high-pass (Feedback HP, default 150 Hz) in the feedback path and a gain `2 g`. Four oversampled steps per
   output sample.
4. **Anti-alias.** Open303's elliptic 12th-order quarter-band low-pass, run at 4x; the last of the four samples is kept
   (Open303 does the same).
5. **Output network.** All-pass 14.008 Hz, high-pass 24.167 Hz, notch 7.5164 Hz (4.7 octaves wide), the amplitude
   signal through a de-click low-pass (200 Hz, Q 0.7071). These fixed "back panel" values are Open303's.
6. **Output.** `level` in dB, then the soft ceiling (below).

## Envelopes
- **Filter envelope (decay).** `main` starts at 1 on a note start and decays by `exp(-1 / (tau x rate))` per sample.
  `tau` is Decay on a plain note and Accent Decay on an accented one, **latched at note start** as in Open303. Env Mod
  and Cutoff set the sweep with Open303's measured mapping (`calculateEnvModScalerAndOffset`: constants c0 = 313.8 Hz,
  c1 = 2394.4 Hz, two lines for the low and high cutoff in octaves per envelope unit, and an offset). The cutoff used each
  sample is `cutoff x 2^octaves`, limited to 200..20000 Hz, with
  `octaves = scaler x (main_smoothed - offset) + accent_gain x accent_smoothed`.
- **Accent sweep.** On an accented note `accent_gain` is Accent / 100 and `accent_smoothed` is a second copy of the
  envelope through a leaky integrator (Accent Attack), added in octaves, which is what makes the "wow". `main_smoothed`
  uses the Attack parameter.
- **Amplitude.** An analogue-style envelope with zero attack and zero sustain: 1 at the note start, then it falls with
  time constant Amp Decay while the gate is held and with 1 ms (plain) or 50 ms (accented) after the gate falls. While the
  gate is held the filter envelope is added to it: `amp + 0.45 x main + accent_gain x 4 x main`. This is why accented notes
  are so much louder. The sum goes through the 200 Hz de-click low-pass.
- **Idle.** Once the gate is off and the amplitude and de-click are below 1e-6 the voice sleeps and writes zeros. When a
  note wakes a sleeping voice, the oscillator and every filter start from rest (this is what Open303's `idle` flag was
  for); a note on a sounding voice keeps its state, and a glide never resets anything.

## What changed from Open303
The list in the `dsp/acid.h` header comment, in full: nothing allocates (Open303's note list is gone: notes arrive as
events); tables are built with a small radix-2 FFT instead of fft4g; the per-sample `pow()` is `exp2`; the filter's
unused modes and the sequencer are left out; the state is flat and visitable (save and restore); and an output soft
ceiling is added. Added for the adapter: `follow_pitch` (a small pitch change under a held note moves the target
without touching envelopes or the glide's shape, for vibrato or a slewed CV), parameter clamping so hostile values
cannot destabilise the filter, and `fb_highpass`, `amp_decay`, `attack` and `accent_attack` exposed as parameters.

## Fidelity
The kernel was compared with the original Open303 built from source (MIT, from SourceForge/GitHub): with the same
settings, the same note, a plain and an accented one over 2.5 s each, the output is identical to float precision. The
measured peaks are 0.2793 (plain) and 0.6572 (accented) at -12 dB, which is 1.117 and 2.629 at 0 dB. That is the oracle
test in `tests/kernel_tests.cpp` (`test_oracle_plain_and_accent`). Two things the oracle does not cover: the output soft
ceiling (new) and the adapter (new). The comparison says nothing about whether the sound is good, and it was not listened to.

## Output ceiling
Open303 has no limit, and at 0 dB an accented note peaks at 2.6. The kernel passes the signal unchanged up to 1, then
`1 + tanh(|x| - 1)` above it, so it can never exceed 2. A hot accent can still pass full scale, which the Output module's
limiter takes. This is an addition: at the default Level of -9 dB a plain note (peak about 0.4) is below the knee and
unchanged by it, and an accented note (peak 1.3) is touched only on its peak.

## Accent and slide (the adapter, `dsp.h` `start_note`)
All of this is decided when a note starts and then latched, as Open303 does with its note list.
- **Note start** = gate rise, trigger rise, or a pitch jump of more than 25 cents (`kPitchJump` = 1/48 per sample) in one
  sample while the gate (or a trigger note) is held. Gate and trigger use Schmitt thresholds (up 0.5, down 0.25) and are
  found sample by sample; the block is split at the edge so a note starts on its sample. Knobs and pitch are read every 16
  samples.
- **Accent** = `accent` input above 0.5, or a patched `velocity` of 100/127 or more (Open303's own threshold).
- **Slide** needs a sounding voice: not asleep, and either the gate held or the gate dropped no more than 30 ms ago.
  - Auto, `slide` patched: the flag read at a note's start is latched; the **next** note glides if the flag was set. This
    is the original sequencer's rule (in `rosic_AcidSequencer` the slide flag on step N makes step N+1 a glide target with
    the gate held). It suits a sequencer whose lane is "this step slides into the next".
  - Auto, `slide` not patched, and Legato mode: a note that starts while the gate is held glides (legato).
  - Marks this note: the flag at a note's start makes **that** note glide in; with no `slide` cable it is legato.
- A glide does not retrigger anything: the pitch slews, the envelopes keep running; if the gate had dropped meanwhile the
  amplitude envelope is re-opened from where it is.
- Without a glide, a new pitch under a held gate retriggers. With Auto and `slide` patched (Groove with full-length
  gates, say) the notes without a flag retrigger, which is what the sequencer's own gate would have done.

Why these rules. The voice has to work from three sources with no setup: a keyboard (no slide cable, overlap notes), Groove
(two mod lanes) and a future sequencer. Velocity is the keyboard's only second value, so it carries accent with Open303's
own threshold. The original's slide flag is "slide into the next note", so Auto follows it when a slide lane exists; the
Marks mode is for sequencers that put the flag on the note that arrives. The 30 ms window lets a glide bridge a gate that a
sequencer drops for one tick.

## Decisions
- **Per-channel voices (up to 16), not one mono voice.** Mono is channel 1 of a mono cable. A poly cable gives parallel
  basses at the cost of 16 filters, which is rare but costs nothing when channels are silent (sleeping voices write
  zeros). It follows how Core 2's voice modules work (one voice per channel).
- **Open303's own oscillator tables, built in `prepare`.** The brief asked whether to use the VCO's polyBLEP waves
  instead. The tables are what the filter was tuned against and the comparison with Open303 depends on them. They are
  12 x 2 x (2048 + 4) floats = 197 KB of host memory (`WS2_LARGE`), shared by all channels, built in a few ms on the
  control thread. Nothing is generated on the render path.
- **Level default -9 dB.** Open303 peaks at 1.1 on a plain note and 2.6 on an accented one at 0 dB. -9 dB keeps a plain
  note near 0.4 and an accented one near 1.2, so the default is usable without a limiter.
- **The filter is Open303's TB-303 mode, not a diode ladder.** A real diode ladder is the open question below.
- **State saved** is the running DSP state plus the adapter's note logic, version u32 first, so a rebuild or a crossfade
  continues the note. The sample rate is in the state: a mismatch is refused.
- **Filter envelope time constants are latched at note start** (Decay and Accent Decay), as Open303 does; `cutoff`, `env_mod`
  and the others are live.
- **A trigger under a held gate** glides only if the pitch moved (more than the pitch-jump size since the note began);
  at the same pitch it retriggers. A channel that disappears is reset, so it cannot return holding a note or a tail.
  A glide that re-opens a gate dropped up to 30 ms ago restores the amplitude envelope to the level it had when the
  gate fell (found in review: without it the note came back about 12 dB down). A loaded state is range-checked
  (`Voice::valid`) before use, so a corrupt state cannot send the oscillator outside its tables.
- **Legato survives a one-sample gate drop** (up to 2 ms): Notes to CV drops its gate for a sample when it steals a lane,
  and a keyboard played legato through it should still glide. A longer drop is a new note (found in the keyboard demo).
- **A glided accented note is quieter than a retriggered one.** The accent boost rides the filter envelope, and a glide
  does not retrigger it, exactly as in Open303: accent a note you want loud, with a gap before it, or retrigger.
- **Thresholds and the pitch-jump size are fixed** (0.5, 0.25, 25 cents, 30 ms) rather than parameters; see the open
  questions.

## Core 2 notes
Written to move to `core2/` as a copy: the kernel `dsp/acid.h` includes only the standard library, allocates nothing,
and has no writable statics (`core2/docs/contract-a.md`); the adapter `dsp.h` is what becomes `module.cpp`. The tables
are `WS2_LARGE` host memory allocated in `prepare` and filled by `Tables::build`, which is control-thread only; in Core 2
they would be a module-owned large block. The state is the running DSP state (`Voice::visit` is the fixed field order,
used by save and load) with a version u32 first, and `Lane` adds the adapter's flags. No Core 2 check (C6) has been run
for this module; no core2 trial was done in this commit.

## Open questions
- **A real diode-ladder filter.** The TB-303 mode of Open303's filter is a four-pole ladder fitted to measurements of the
  original's behaviour. A model of the diode ladder from theory (the one JC303 uses is AGPL, so it would have to be
  rewritten from papers, not copied) could be an option.
- **Accent and slide threshold options.** 0.5 for the CV flags and 100/127 for velocity are fixed. Some sequencers use
  other levels or send accent on velocity alone; a threshold parameter or a choice could be added.
- **Repeated notes of one pitch under a held gate** cannot be told apart from a single note unless the `trigger` input
  pulses at each note; a sequencer that keeps the gate high must pulse it.
- **Per-channel versus one voice.** A mono mode that mutes the other channels could be added.
- **Sound.** Nobody has listened to the module. Every preset is a first guess.
