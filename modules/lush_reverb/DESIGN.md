<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Lush Reverb design

A port, not a design of ours. `kernel.h` is the engine and has no SDK in it, `spaces.h` the programs, `dsp.h` the adapter.

## Sources
| What | Where | Licence |
|---|---|---|
| Algorithm, Dark Plate | `GhostNoteAudio/CloudSeedCore` commit `deb21ded9eb7dad9b3ff94ce1ba96a963716594e`, tarball SHA-256 `0a28bb87d20c85be706e408bd192cf2c7c6449ab922348a6a20c83ac7fe908c2` | MIT, (c) 2024 Ghost Note Audio |
| Factory programs | `ValdemarOrn/CloudSeed` commit `fae224a8ed0627842738eda506c2565b6812cce3`, `Factory Programs/*.json` (the current tip holds only a readme) | MIT, (c) 2018 Valdemar Erlingsson |

Nothing is fetched at build time. The algorithm is rewritten in `kernel.h` with upstream's formulas, because upstream allocates
vectors when a seed changes, takes about 67 MB whatever the sample rate, and jumps when a delay or a stage count changes.

| Upstream file | Here |
|---|---|
| `ReverbController.h`, `ReverbChannel.h` | `Kernel`, `Channel` |
| `DelayLine.h`, `ModulatedDelay.h`, `ModulatedAllpass.h`, `AllpassDiffuser.h` | `Line`, `DelayLine`, `Allpass`, `Tap`, `diffuser_seeds` |
| `MultitapDelay.h` | `TapTable`, `build_taps` |
| `Biquad.cpp` (shelves), `Hp1.h`, `Lp1.h` | `Shelf`, `OnePole` |
| `LcgRandom.h`, `RandomBuffer.cpp` | `Series` |
| `Parameters.h` `ScaleParam` | done by the caller; `Settings` is in scaled units |

## Signal path
Per side: input cross-mix, low cut, high cut, pre-delay, taps, early diffuser (up to 12 modulated allpasses), then up to 12
parallel lines. Each line is a modulated delay, up to 8 modulated allpasses and the damping filters, fed back on itself.
Left and right run the same structure with different random numbers (`cross_seed` sets how different).

## Proof
`app/local/lush-reverb/build_oracle.sh` fetches the pinned source, checks its hash, builds it unmodified next to `kernel.h`
and compares (MSVC x64, 2026-12-16, 8 s of noise or an impulse per case):
- Dark Plate at 44.1, 48, 96 and 192 kHz: every sample identical.
- 36 random programs over all 45 upstream parameters: identical, or different only below 1e-18 (our denormal flush).
- The module's "Dark Plate" preset against upstream's, below the wet signal: 122 dB on a pad, 75 dB on plucks, 39 dB on
  sparse noise grains. Without the low-cut fix below it is 122, 120 and 104 dB, so the rest of the difference is that fix.

The oracle switches two of our safeguards off (`Settings::loop_limit`, `Settings::upstream_silence`) to compare everything else.

`tests.cpp` keeps 24 reference values from that oracle.

Upstream facts worth knowing:
- The feedback path is one process call long, so upstream's sound depends on the host's buffer size. Ours is fixed at 512
  samples at 48 kHz (10.7 ms) and scales with the rate. The oracle calls upstream with exactly that size.
- LFO phases come from an unseeded `std::rand()`. We use the Microsoft runtime's sequence, which is what upstream gets on
  Windows in a fresh process.
- **One upstream bug is fixed here.** Its low cut and high cut test for silence without the sign: on exact digital zeros a
  negative filter state counts as silent. The low cut then keeps it and lets it out as a step with the next sound (0.44 in the
  worst case tried), a soft thump after every silence. `OnePole` compares the size instead.
- The early diffuser's modulation is off up to 0.5 ms upstream. That dead zone isn't in our controls; the oracle adds it.

## What is ours
All of it is inactive at the faithful setting.
- **Changes don't jump.** Delay lengths crossfade over 50 ms, stages and lines fade over 80 ms, the tap pattern over 50 ms.
  Settings are read every 32 samples counted from reset, so block sizes don't matter.
- **Smear.** Up: toward 12 early and 8 late stages, 100 ms diffusion, feedback 0.8 (or the space's own if higher). Down:
  stages drop out until none is left. Stages switch whole: a half-mixed allpass inside the loop cancels, and cost
  20 dB of tail in the first version.
- **Bloom.** 64 taps whose gain rises over three quarters of 0.25 to 3 s and then falls, with the same energy as the direct
  feed they replace. They take over during the first 30% of the knob.
- **Freeze.** Loop gain 1, filters out, modulation to zero so every delay is a whole number of samples. Then nothing in the
  loop loses level. The movement comes from an extra modulated tap outside the loop. Structure changes wait, and that
  tap keeps its depth until the release has finished. The input is muted before the pre-delay and the taps, so notes played
  while held don't come out later.
- **Loop governor.** A line can't feed back more than 4.0; below that it does nothing. The wet output bends above 1.5 and stays
  below 2.
- Decay to 300 s (upstream 60), Pre-delay to 1 s (500 ms), Motion to 4 times the space's depth.

## Spaces
Plate is exact. The others come from programs written for the 2015-2018 algorithm, which used another random generator, up to
50 taps with a wet share, 8 early stages and the diffuser before the delay. Times, depths, rates, feedback, counts and seeds were
converted to physical units and copied; the sound is related, not equal. Choices made in the translation:
- Interpolation is always on (off in three of them).
- Their in-loop low-pass became High Damp in the presets: -10 to -12 dB at about 1.4 times its corner.
- Cross-seed is turned around (there 1 was widest, here 0). Chorus Delay had equal sides, close to mono; Drift uses 0.4.
- `trim` brings the wet level of all six within about 3 dB of each other on plucks and on a pad (`measure.py`).

## Measured (app/local/lush-reverb/measure.py, 2026-12-16)
- Freeze: level after 2 minutes within 0.7 dB of the start in all six spaces, spectral centroid within about 15%.
- Decay 300 s with full-scale noise for a minute: stays below 2.0.
- Changing a control under a 220 Hz sine: content above 6 kHz stays at least 68 dB below the tone (Smear and Space are the
  highest, the rest close to the steady -96 dB).
