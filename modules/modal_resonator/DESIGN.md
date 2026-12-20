<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Modal Resonator: design and provenance

## Origin and licence
DSP port of **Mutable Instruments Rings** by Emilie Gillet: `pichenettes/eurorack` commit
`f4cfa7697095a28d292bff758beb51deb49b5a86` and `pichenettes/stmlib` commit
`e3bd7c9cc00e4364166f9905c0509b6ffd0535ec` (the same pins as Macro Oscillator). Both are fetched at
configure time from `codeload.github.com` tarballs checked by SHA-256 (`upstream.cmake`); no upstream
tree is vendored. The upstream code is MIT (`LICENSE-MIT.txt`); the adapter (`dsp.h`, `core.*`,
`resampler.h`, `rng_scope.hpp`, tests, CMake) is GPL-3.0-only.

Compiled: `rings/dsp/{fm_voice,part,resonator,string,string_synth_part}.cc`, `rings/resources.cc` and
`stmlib/dsp/units.cc`, with `-DTEST`. `stmlib/utils/random.cc` is not compiled: `rng_scope.hpp` is
force-included (PRIVATE, `/FI` on MSVC) into the upstream library and replaces the global `Random`
(used by `dsp/plucker.h` and `dsp/string.cc`) with a per-instance register. It is Texture Cloud's file
with only the namespace changed. No firmware, driver, UI, codec, calibration or flash code is used.

The build layout is Texture Cloud's: `upstream.cmake` (guarded, fetch + patch + `modal_resonator_upstream`
static PIC library), `module.cmake` (the built-in registry links that library) and `CMakeLists.txt`
(`ws2_modal_resonator` and `abi2_modal_resonator_tests`). `core.cpp` is the only adapter file that
includes upstream headers; module wrappers see only `core.h`.

## Structure
- `core.h` / `core.cpp`: `Core` holds one `rings::Strummer`, one `rings::Part`, one
  `rings::StringSynthPart` and the 32768 × `uint16_t` reverb buffer (`rings.cc:43`) in one `WS2_LARGE`
  block from `prepare` (178944 bytes on MSVC x64; `sizeof(Part)` = 110704, `StringSynthPart` 2104,
  `Strummer` 524). `rebuild` (reset) zeroes the block, placement-news the three objects and Inits them
  in firmware order (`rings.cc:136-138`: `Strummer::Init(0.01f, kSampleRate / kMaxBlockSize)`,
  `Part::Init`, `StringSynthPart::Init`, both sharing the reverb buffer), then sets polyphony and model
  as `Ui::Init` does (`ui.cc:69-71`). `run` is `FillBuffer` (`rings.cc:88-123`) for one 24-frame block:
  the input noise gate (`kNoiseGateThreshold`, lines 104-114), `strummer.Process(in, ...)`, then
  `part.Process(...)`; in model 6, `strummer.Process(NULL, ...)` and `string_synth.Process(...)` without
  the gate (lines 98-103). Every `Init` and `Process` runs inside the instance's RNG scope, seeded from
  `ws2_config.seed` (mixed as Macro Oscillator does).
- `dsp.h`: ports, parameters, the 24-frame FIFO, the strum edge latch, `Scaler` (the performance state)
  and host-rate conversion. `resampler.h` is Texture Cloud's, byte for byte except the namespace; both
  converters are bypassed at exactly 48 kHz.

**Performance state** (`Scaler::read`, after `cv_scaler.cc:174-225`), once per core block from the
effective channel-0 values at the block's last input frame:
- Patch: `structure` clamped to 0..0.9995, the others to 0..1 (lines 174-177).
- `fm`: the `fm` input × 48, slewed as line 181-185 does (jump when the error is ≥ 0.8, else 2% per
  block), × `fm_amount`, clamped to ±48 st (lines 179-187).
- `tonic` = 12 + `transpose`, where `transpose` is `frequency` (0..60) quantised with the ±0.3
  hysteresis of lines 189-191. `chord` = `structure` × 10 with the ±0.1 hysteresis of lines 216-225.
- Normalisation: `internal_exciter` = `in` not connected, `internal_strum` = `strum` not connected,
  `internal_note` = `pitch` not connected (the SDK's `connected()`). With `internal_note`, `note` = 0 and
  `tonic` = 12 + `frequency` unquantised (lines 210-213). An unconnected `in` reads 0, as the firmware
  zeroes a normalled input (lines 101-104).
- `strum`: a rising edge of the `strum` input (`ws::Schmitt`, 0.5 / 0.25) anywhere since the last core
  block. The Strummer then applies its own internal-strum rules (note change > 0.4 st, onsets, inhibit).

## Pitch (K)
`Part::Process` plays `note_[voice] + tonic + fm` as a MIDI note: `frequency = SemitonesToRatio(note -
69) * a3`, with `a3 = 440 / 48000` (`part.cc:502-503`, `dsp.h:40`), and `note_[voice]` settles to the
performance state's `note` (the note filter's steady state). Lab pitch is 1.0 per octave with 0 = C4
(MIDI 60), so `note = 12 × pitch + K`. With `pitch` = 0 and `frequency` at its default 30, `tonic` =
12 + 30 = 42, and C4 needs `K + 42 = 60`: **K = 18**. The test checks `note + tonic` = 60, 72 and 48
for `pitch` 0, 1 and −1.

## Defaults
`model` 0 (Modal, the firmware's first model), `polyphony` 2 (4 voices, so strums ring on), `frequency` 30
(the panel knob at noon), `fm_amount` 0. Of `rings_test.cc`'s 0.25 / 0.3 / 0.95 / 0.75 (structure,
brightness, damping, position), `structure` 0.25 and `position` 0.75 are kept; `brightness` is 0.5
(0.3 is dull through the internal exciter's filter) and `damping` 0.7 (0.95 rings for many seconds and
piles notes up; 0.7 is a few seconds).

## Model switches and the chord synth
Models 0–5 call `Part::set_model` (Part reconfigures its resonators itself). Model 6 runs
`StringSynthPart` (the firmware's easter egg) with the effect left at its `Init` default (ensemble);
the firmware picks the effect from the model selected before entering the easter egg, which a
patchable module can't recall reliably. The parts share the reverb buffer, so a switch into or out of
6 re-Inits the part being entered (its FX engines clear the buffer) and restores its polyphony.

**The switch spike** (printed by the test, core only, MSVC x64 Release, 4 voices): a model-1 block
costs 3.3–4 µs; the block that enters the chord synth costs about the same (×0.97–1.15 over two runs),
the block that returns to model 1 6–8 µs (×1.8–1.9), against a 500 µs block period. The output has no click from the switch
itself: its peak in the 40 blocks after the return (0.50) is the same as before the switch (0.49), as
the part entered starts silent and the next strum plays it.

## Oracle
At a 48 kHz host rate the module is bit-identical to `Strummer` + `Part` (+ the noise gate), and
`StringSynthPart` for model 6, driven directly by the test's `Oracle`: zeroed storage, the same seed,
firmware Init order, 24-frame blocks and a performance state computed in the test from
`cv_scaler.cc`, independently of `Scaler`. The module output is the oracle's delayed by the 24-frame
FIFO. Stimuli (6 s, `ws2_config.seed` 42), FNV-1a 64 over the interleaved float output bits (MSVC x64
Release):

| Case | Hash |
|---|---|
| 1 Modal, 4 voices, internal exciter, strum gates every 0.5 s, slow FM | `26a83ad25a5d85a1` |
| 2 String, 2 voices, plucked noise bursts into `in`, onset strums | `cf66736dfb17d659` |
| 3 Sympathetic strings, 4 voices, `pitch` steps, note-change strums | `9a350109faf833de` |
| 4 Chord synth, 2 voices, strums, pitch steps | `e2af8e48ed88e411` |

The cases are in `tests.cpp` `oracle_cases()`. Floating-point code means other compilers or CPUs can
give other hashes; the bit-identity test (module vs. oracle on the same build) is what must hold.

## Latency
FIFO, plus the input and output converters away from 48 kHz, declared through `latency_frames`:

| Host rate | Latency |
|---|---|
| 48 kHz | 24 frames (0.5 ms, FIFO only; the oracle test proves it) |
| 32 kHz | 111 frames (3.47 ms) |
| 44.1 kHz | 117 frames (2.65 ms) |
| 96 kHz | 239 frames (2.49 ms) |

## CPU (printed by the test, not asserted; MSVC x64 Release, one laptop core)
Model 1 (sympathetic strings), 4 voices, 48 kHz: 3.3–4 µs per 24-frame core block (under 1% of one
core). The chord synth is about 2 µs. The whole module through the test rig, with its per-block checks,
measures 1.9–2.3% of one core.

## Upstream patches (`patches/`, applied at configure time)
- `stmlib-msvc-inline.patch`: Macro Oscillator's MSVC patch, unchanged.
- `resources-msvc-empty-tables.patch`: `rings/resources.cc` declares two empty pointer tables
  (`lookup_table_int16_table`, `lookup_table_uint32_table`); MSVC rejects zero-size arrays (C2466). The
  patch adds one unused null entry to each. Nothing reads them, so the DSP is unchanged.
- `denormal-floor.patch`: web builds only. Adds 1e-18 (-360 dB) to every voice's input, and `core.cpp` does the same for the
  noise gate and onset detector. WebAssembly can't flush denormals to zero, and in silence the ringing filters made the module
  up to 170 times slower. It also floors the limiter's input, the FM voice's follower input (alternating sign), its brightness
  envelope and gain, and zeroes the chord synth's oscillator gains below 1e-20; FM (model 3) and chord (model 6) were still up to
  40% and 28% of a core in silence. Desktop output stays bit-identical to upstream.

## Limitations
- One instance is one Rings: polyphonic inputs are summed or take the first voice; outputs have one channel.
- Controls and strums resolve to one core block (0.5 ms).
- The `pitch` input is clamped to note −11..52 (−2.42..+2.83 octaves around C4 at the default
  frequency). With `tonic` 12..72 and `fm` ±48, that keeps every upstream `SemitonesToRatio` argument
  (note offsets −12..+24 in the sympathetic and chord tables) inside its 257-entry table; the firmware
  never checks this.
- The chord synth's effect is fixed (ensemble).
- Away from 48 kHz the rate converters band-limit the input and output to just under the lower of the
  two Nyquist frequencies (24 kHz for the core); at 48 kHz they are bypassed.
- No listening was done by the builder; the owner listens in Shop.

## Known differences
- Output stays float, clamped to ±1. The firmware's int16 output quantisation (`Clip16`) is a codec
  detail and is not applied; neither is int16 input quantisation (the input is clamped to ±1, and a
  non-finite sample reads as 0).
- No ADC smoothing (`adc_lp_`), CV calibration, attenuverter laws or normalisation probe from
  `cv_scaler.cc`: connection comes from the SDK, values go in directly.
- The strum input is edge-latched per core block rather than sampled once per block, so a pulse
  shorter than 0.5 ms still strums.
- The chord synth's effect is not selectable (see above).
- No sanitizer build was available; see the item's upload notes.
