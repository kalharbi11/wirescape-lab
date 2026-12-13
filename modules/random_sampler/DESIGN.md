<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Random Sampler: design and provenance

## Origin and licence
DSP port of **Mutable Instruments Marbles** by Emilie Gillet: `pichenettes/eurorack` commit
`f4cfa7697095a28d292bff758beb51deb49b5a86` and `pichenettes/stmlib` commit
`e3bd7c9cc00e4364166f9905c0509b6ffd0535ec` (the same pins as Macro Oscillator). Both are fetched at
configure time from `codeload.github.com` tarballs checked by SHA-256 (`upstream.cmake`, FetchContent
names `random_sampler_eurorack` and `random_sampler_stmlib`); no upstream tree is vendored. The upstream
code is MIT (`LICENSE-MIT.txt`); the adapter (`dsp.h`, `core.*`, tests, CMake) is GPL-3.0-only.

Compiled, with `-DTEST`: `marbles/random/*.cc`, `marbles/ramp/*.cc`, `marbles/resources.cc`,
`stmlib/dsp/units.cc`, and a generated `random_sampler_scales.cc`. Not compiled: `marbles.cc`,
`cv_reader.cc`, `settings.cc`, `ui.cc`, `drivers/` (firmware and hardware code; `settings.cc` includes the
flash storage). The default scales, `preset_scales[6]` (`settings.cc:39`), are cut out of the pinned
`settings.cc` at configure time by `upstream.cmake` (a string search plus a six-scale regex check) into the
generated file, verbatim; nothing is copied by hand. The only stmlib patch is Macro Oscillator's
`stmlib-msvc-inline.patch`, unchanged. The Marbles sources needed no MSVC change.

**No RNG shim.** The DSP never calls `stmlib::Random` (only its test does). Its randomness is
`RandomStream`, which reads hardware-RNG words from a ring buffer and falls back to `RandomGenerator`, a
32-bit LCG, when the buffer is empty. The adapter never calls `Write`, so the stream is fully
deterministic: `RandomGenerator::Init(seed)` with `seed = s ^ (s >> 32) ^ 0x9e3779b9` from
`ws2_config.seed` (the engine's per-instance seed; the firmware uses 1).

## Structure
- `core.h` / `core.cpp`: the only adapter code that sees upstream headers. `Core` holds the firmware's
  file-scope state (generators, note filter, Déjà vu length quantiser, ramp and voltage buffers, group
  settings, gate delay tail) by placement new in zeroed storage, as the firmware's statics are zero
  before `Init`. `Core::init` is `marbles.cc` `Init()`'s DSP part in its order. `Core::run` is
  `marbles.cc` `Process()` (lines 181-417) copied in its order: the Déjà vu dead band and lock
  (0.47/0.53), `deja_vu_length_quantizer` over `loop_length`, the T settings and `TGenerator::Process`,
  `note_filter` on the external X voltage, the X and Y group settings, the XY clock source,
  `XYGenerator::Process`, and the output loop (X1, X2, X3, Y; T1, T2 = master ramp < 0.5, T3) with the
  `kGateDelay` = 2 tail.
- `dsp.h`: ports, parameters, the host ↔ 32 kHz frame mapping, edge tracking and unit scaling. Module
  wrappers include only this and `core.h`.

**Rate.** The core runs at 32 kHz (`ramp_extractor.cc` hard-codes 32000 at lines 58, 73 and 269) in
5-frame blocks (`io_buffer.h` `kBlockSize`). No resampler: a polyphase converter would ring on gate
edges and smear stepped CV. Integer counters map frames (64-bit, no drift): core frame k reads its inputs
at host frame ⌊k·R/32000⌋ (the host frame at or before it); host frame n outputs core frame
⌊n·32000/R⌋ − 5 (zero-order hold, one block of FIFO). At R = 32000 both are the identity plus the
5-frame FIFO, which the oracle relies on. Gate inputs go through `ws::Schmitt` at the host rate; a rising
edge between two core frames is latched so the next core frame sees it (no lost short triggers at high
host rates). `reset` edges are latched until the next core block.

**Controls.** `cv_reader` is replaced by the parameters' effective values at each core block's first
frame, clamped to `cv_reader.cc`'s channel ranges (rate ±120 st, the rest 0..1); stepped values are
rounded and clamped as `settings.cc` constrains the state. `input_patched[0..1]` come from `connected()`
on `t_clock` and `xy_clock`. `x_ext` stands for the X-spread jack's raw CV (`marbles.cc:311-314`): volts/5,
clamped to ±1, so `u = (x_ext/5 + 1)/2` as on the hardware. The 8-bit state values become 0..1 floats
(`pw_mean`, `pw_random`, `y_spread`, `y_bias`, `y_steps`); `y_divider` picks `y_divider_ratios` by
⌊v·12⌋, which equals the firmware's `state * 12 >> 8` at the 8-bit points.

**Units.** X: 1 V = 1.0 (1 V/oct onto the lab's 1.0 per octave, 0 V = C4). Y: volts/5. Both clamped to
±5 V first, as `DacCode` does. Gates: exactly 0 or 1.

**State** is a version word. Loading state resets the generators.

## Oracle
At a 32 kHz host rate the module's outputs are bit-identical to a `TGenerator` + `XYGenerator` pair
driven directly by the test's `Oracle` (its own copy of the firmware glue, not `Core`): the same
`RandomGenerator` seed and stream, the same per-block settings read from the same parameter values, the
same gate flags and 5-frame blocks. X outputs equal the oracle's volts bit for bit; Y equals volts/5
computed the same way; gates match. 10 s per case, `ws2_config.seed` 42. FNV-1a 64 over the oracle's raw
per-frame output (four float volts X1, X2, X3, Y, then three gate bytes), MSVC x64 Release:

| Case | Hash |
|---|---|
| 1. Internal clock, defaults | `0a56dd6abbb182a6` |
| 2. 120 BPM on `t_clock`; `deja_vu` 0.5, `t_deja_vu` and `x_deja_vu` on, length 8 | `a227b93c721381f6` |
| 3. `external` 1, ramp −2 V → +2 V on `x_ext`, `x_steps` 0.8, pentatonic, `rate` +12 st | `ce587f9d59d8ef18` |

Floating-point code means other compilers or CPUs can give other hashes; the bit-identity test (module
vs. oracle on the same build) is what must hold.

## Latency
One core block, declared through `latency_frames` as round(5·R/32000) host frames: 5 at 32 kHz,
7 at 44.1 kHz, 8 at 48 kHz, 15 at 96 kHz (about 156 µs). Gates add the firmware's 2-frame gate delay
(62.5 µs). The rates test measures T2 edges against a 120 BPM clock: within 1 host frame of
clock edge + 7 core frames at 44.1, 48 and 96 kHz.

## Limitations
- The clock self-patching detector is not ported: a connected `xy_clock` is always external.
- No scale recording (the firmware's scale editor) and no UI: the six default scales only.
- One reset input. The firmware's separate X reset (a hidden gate on the X-steps jack in explicit-reset
  mode) is not ported; X resets with T only when it follows the T clocks.
- The T Markov model (`T_GENERATOR_MODEL_MARKOV`, 6) is not reachable, as on the hardware (`ui.cc:343-352`).
- A locked Déjà vu loop is not saved with the patch; loading restarts from the seed. Saving the loop
  buffers could be added later (state version 2).
- Mono: polyphonic inputs use their first voice; outputs have one channel.
- No listening was done by the builder; the owner listens in Shop.

## Known differences
- The hardware RNG is truly random; this port is seeded (per instance, from the engine seed), so a patch
  replays the same sequence after a reset.
- No ADC smoothing or calibration from `cv_reader`: the parameters' effective values go to the generators
  directly, once per 5-frame block. The hysteresis quantisers inside the generators are kept.
- Outputs are volts scaled to lab units, not DAC codes; no DAC calibration.
- No sanitizer build was available; see the item's upload notes.
