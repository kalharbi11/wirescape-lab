<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Tape: design

The aim: the sound of tape being pulled back and coming again, driven by the playing, with a say in how much and how
often, plus enough warmth and echo that it can be the only effect on a pad.

## One transport
```
in --+--> drive + hysteresis (2x) --> head loss + wear --> [ tape: 12.2 s ] --> play head --> bump --> out
     ^                                                        |
     +------ repeats <-- smear <---------- echo head ---------+
```
The record head always writes at normal speed. The play and echo heads ride one transport with speed `v`, and the
play head's distance behind the record head is `lag' = 1 - v`. So slowing down, stopping, rewinding and catching up
are the same thing with different speeds, and there are no crossfades, grains or pitch shifters in a pull. The
owner's sketch moved a delay time by fixed ramps; here the pitch bends come out of the motion.

- **Mass.** The motor's target speed goes through two one-poles (`weight`, 12 ms to 0.48 s each). `lag` then
  overshoots by the momentum left in the reels, `m((mid - 1) + (v - 1))`. `landing()` subtracts that, and its slope is
  exactly `1 - target`, so a pull stops where it should at any weight. Heavy reels get a minimum distance, because a
  pull shorter than their response can't be heard.
- **A pull:** target speed from `motion` (drag 0.82 to stop, then rewind to -2.5x), or from a tuned set (1/2, -1, -2;
  2/3, -1, -3/2); wait (`catch_up`); chase at up to 2x (Fifths: 3/2), slowing as it arrives.
- **A snag** repeats a slice with 7 ms splices, a little slower each time, then lets go or turns into a pull.
- **When.** A counter runs at `often` while the input is sounding and fires at a threshold of 1, blended with an
  exponential draw by `vary` (0 = regular, 1 = a Poisson process). Then, with probability |`react`|, it waits for an
  onset (react > 0; fast envelope above 2.2 times a slow one) or for the phrase to end (react < 0; the envelope at
  40% of this phrase's own peak). Waiting stops after 6 s. A patched clock delays the start to its next edge.
- **Reading.** 16-tap Kaiser-windowed sinc, with four half-octave cutoffs interpolated by speed, so a 2x chase folds little.
- **Level.** Output falls with the square root of the speed and fades out near a standstill, as a playback head's would
  fall with speed; it also keeps slowed bass from rumbling.

## The tape
- **Hysteresis.** Jiles-Atherton magnetisation after ChowTape, solved in dH rather than dH/dt: the model has no rate
  term, so the sample rate drops out. Midpoint (RK2) steps, 2x oversampled with a 31-tap half-band. ChowTape's `c`
  comes from its width control and its bias is a separate stage; here the constants are fixed (`a = Ms/3.2`,
  `c = 0.8`). Makeup is computed from the model itself in `prepare`, so a -14 dBFS tone keeps its level at any drive.
- **Repeats.** Quiet sound is compressed less and so comes back louder than that tone. The loop gain is trimmed by the
  difference, and at Repeats 1 a quiet echo holds its level instead of growing to the tape's limit.
- **Age:** two low-passes (19 to 2.6 kHz), a high-pass (14 to 84 Hz) and a playback head bump at 85 Hz. The bump is
  after the loop, so repeats don't pile up bass.
- **Wear:** spacing loss. A crease or dirt lifts the tape off the head by `d`: the cutoff falls by `exp(-3.1 d)` and the
  level by `exp(-1.5 d)`, a filter stand-in for Wallace's `exp(-2 pi d / wavelength)`. It is applied while recording, so
  wear collects in the echo loop.
- **Wow and flutter** are position errors: a 0.55 Hz turn plus a random drift; three flutter partials and a little scrape.
- **Smear:** four modulated all-passes a side in the repeats, rotated into each other. The echo head moves closer by what
  they add, so the beat holds.

## Sources
| What | Source | Licence | Use |
|---|---|---|---|
| The pull, stutter and wear idea | The tape effect in the owner's "Field and Agent v2" (`prompts/refs/tape/breaker.js` in the workshop) | the owner's | starting point, rewritten |
| Hysteresis model and constants, wow/flutter partials, spacing-loss outline | ChowTape, `jatinchowdhury18/AnalogTapeModel` @ `604372e4ffd9690c3e283362e4598cb43edbb475`, Jatin Chowdhury | GPL-3.0 (its `LICENSE`, read) | rewritten from its source |
| The same model in print | J. Chowdhury, "Real-Time Physical Modelling for Analog Tape Machines", DAFx-19 | paper | reference |
| The random drift in wow | ChowTape's wow credits an Ornstein-Uhlenbeck process to `mhampton/ZetaCarinaeModules` (GPL-3.0) | GPL-3.0 | idea only; ours is smoothed random points |
| Magnetic hysteresis | D. C. Jiles and D. L. Atherton, 1986 | paper | via ChowTape |
| Spacing loss | R. L. Wallace, "The Reproduction of Magnetically Recorded Signals", 1951 | paper | the idea, via ChowTape |
| ToTape9 | `airwindows/airwindows` @ `6d87013e5091dbc907af7d62ab9451c0afb44b6e`, Chris Johnson | MIT (its `LICENSE`, read) | read for comparison, nothing used |

Public manuals and demos of tape-style pedals and loopers were read for how their controls behave (separate controls
for how much and how often, a long history, tuned speeds as an option). Nothing was copied from them.

## Measured (`app/local/tape/measure.py`, 48 kHz, offline)
- Level of a 1 kHz tone at 0.2 peak: within 0.1 dB at every drive. THD there: 0.6% at 0 dB, 2.2% at 6 dB, 16% at 18 dB.
- Loop at Repeats 1: -0.1 dB a pass. Over 90 s it stayed bounded at Smear 0, 0.5 and 1.
- A 0.6 s pull lands at 0.49 to 0.59 s for `weight` up to 0.4. Back within 10 ms at the end.
- 14 kHz at a 2x chase (would fold to 20 kHz): 21 dB down. Wow at 0.25 / 0.5 / 1: 6 / 17 / 47 cents peak. Flutter 1: 14.

## Known limits
- The steady part of a tuned move is in tune; the glides into and out of it are not.
- The resting play head is not reported as latency (it moves), so a partial Mix combs a little.
- The tape's contents are not saved with the patch.
- Constants and presets were chosen from measurements and spectrograms, not by ear.
