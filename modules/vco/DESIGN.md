<!-- SPDX-License-Identifier: GPL-3.0-only -->
# VCO design (version 3)

## Layout (Core 2 ready)
- `dsp/analog_vco.h` is the kernel: one voice, plain C++17, standard library only (no SDK, ports, allocation or
  I/O). It follows the Core 2 kernel shape (`core2/docs/author-guide.md` step 2: a class per voice with brace
  defaults and `reset()`, plain units in, floats out), so a Core 2 `module.cpp` can include it unchanged.
- `dsp.h` is the adapter for app's SDK: descriptor, notes, parameter rows, state. `module.cpp` registers it.
- Tests: `tests.cpp` (`abi2_vco_tests`). The engine tests (`engine/tests/port_behavior_tests.cpp` and others) still
  pin version 2's sine and CHOKE behaviour; they pass unchanged.

## Compatibility with version 2
Every version 2 ID keeps its index and meaning: inputs `pitch`, `fm` (additive Hz, clamped to 0..0.49 x rate),
`notes`; output `audio`; parameter `frequency`. At the new parameters' defaults, `audio` is the version 2 sine bit
for bit: the kernel keeps the same double-precision radian accumulator and computes `sin(phase)` before the
advance, adding a correction only around a sync reset. State format 2 appends to format 1, which still loads.
NOTE_OFF keeps the pitch, CHOKE clears the note pitch but keeps the phase, a pitch cable wins over notes.

## Signal path, per voice and sample
1. Base Hz as in version 2 (pitch cable x Frequency/220, else the held note, else Frequency).
2. x 2^(Octave + Fine/1200 + Drift wander + Exp FM x depth). Skipped when the sum is 0 (bit-exact default).
3. + FM Hz, clamped to 0..0.49 x rate (version 2's rule).
4. Through-zero linear FM: Hz x (1 + Lin FM x depth), clamped to +-0.49 x rate. Below 0 the phase runs backwards.
   The index is relative to the carrier, so the timbre holds across the keyboard.
5. The kernel renders all six waves; `audio` = the wave chosen by Wave, plus Sub x sub wave.

## Waves
| Wave | Shape | Anti-aliasing |
|---|---|---|
| Sine | `sin(phase)` | none needed; steps and corners are smoothed on sync |
| Triangle | Fundamental's, in phase with the sine | polyBLAMP at the two corners |
| Saw | rising, zero at phase 0 (Fundamental's alignment) | polyBLEP at the wrap |
| Square | high for Width, DC removed (Befaco's default) | polyBLEP at both edges; a width or sub-octave change that jumps the level is smoothed as an edge on that sample |
| Even | 0.8 x Befaco's `0.55 (double saw + 1.27 cos)`: odd harmonics weakened, even ones strong | polyBLEP at both double-saw wraps |
| Sub | square, 1 or 2 octaves down, toggled at the main wrap | polyBLEP at its edges |

The corrections are the two-point polyBLEP (Valimaki and Huovilainen 2007) and its integral, the two-point
polyBLAMP (Esqueda, Valimaki and Bilbao 2016), written from the papers. Every event (wrap, edge, corner, sync reset)
is found at its exact fraction of the sample interval, in either direction. The kernel looks one interval ahead
using the frequency already known for that interval, so both kernel taps land without any added latency.
Measured (tests): at 4970 Hz the saw, square and triangle put at least 12 dB less energy off the harmonics than the
naive waves.

## Sync
Hard sync on a rising crossing through 0 of the Sync input, found to the sub-sample. Every wave steps to its value
at phase 0 at that instant (polyBLEP), and the smooth waves also change slope (polyBLAMP). The sub keeps counting
the main wraps (it is not reset by sync). Soft sync is not built.

## Drift
A per-voice slow random wander (smooth curves between random points 3 to 9 s apart), up to +-15 cents at Drift 1.
Off by default. Seeded from the instance seed and channel, so a render is repeatable.

## Realtime
No allocation, locks, I/O or JSON. Fixed 16-voice arrays. Every output is written every sample. Non-finite pitch
or FM holds the phase.

## Sources
- **Befaco Even VCO**, VCV port (`VCVRack/Befaco`, branch v2 at `5774d41468be885902ea3bdd399f0872996b98a2`,
  `src/EvenVCO.cpp`). Code GPL-3.0-or-later ("All source code is copyright VCV and contributors", `LICENSE.md`).
  Used: the Even wave's mix (0.55 x (double saw + 1.27 x sine)), the wave set, the DC-free pulse. Its panel art
  (Befaco's copyright, used with permission) is not used. Its DPW anti-aliasing and oversampling are not used.
- **VCV Fundamental VCO** (`VCVRack/Fundamental`, branch v2 at `ce3326407eb49ba188509b07912d58772b22e284`,
  `src/VCO.cpp`). Code GPL-3.0-or-later (`LICENSE.md`). Used: the triangle and saw phase alignment, the idea of
  inserting a band-limited step at the exact sub-sample time of a sync reset with each wave's jump. Its minBLEP
  tables and visual design (CC BY-NC-ND) are not used.
- V. Valimaki, A. Huovilainen, "Antialiasing Oscillators in Subtractive Synthesis", IEEE Signal Processing Magazine,
  2007 (polyBLEP).
- F. Esqueda, V. Valimaki, S. Bilbao, "Rounding Corners with BLAMP", DAFx-16, 2016 (polyBLAMP).
- Version 2: original Wirescape code (`native/modules/vco/module.cpp`, ABI2 port at main `f23ea96`), GPL-3.0-only.
