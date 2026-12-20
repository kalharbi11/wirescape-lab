<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Modal Voice: design and provenance

## Origin and licence
DSP port of the **Mutable Instruments Elements** voice by Emilie Gillet: `pichenettes/eurorack` commit
`f4cfa7697095a28d292bff758beb51deb49b5a86` and `pichenettes/stmlib` commit
`e3bd7c9cc00e4364166f9905c0509b6ffd0535ec` (the same pins as Macro Oscillator). Both are fetched at
configure time from `codeload.github.com` tarballs checked by SHA-256 (`upstream.cmake`, FetchContent
names `modal_voice_eurorack` and `modal_voice_stmlib`); no upstream tree is vendored. The upstream code
is MIT (`LICENSE-MIT.txt`); the adapter (`dsp.h`, `core.*`, `resampler.h`, `rng_scope.hpp`, tests,
CMake) is GPL-3.0-only.

Compiled: `elements/dsp/{exciter,multistage_envelope,ominous_voice,part,resonator,string,tube,voice}.cc`,
`elements/resources.cc` (about 1.6 MB of `const` tables, built with `/bigobj` on MSVC) and
`stmlib/dsp/units.cc`, with `-DTEST`. `stmlib/utils/random.cc` is not compiled: `rng_scope.hpp` is
force-included (PRIVATE) into the upstream sources and replaces the global `Random` with a per-voice
register (the same shim as Macro Oscillator and Texture Cloud). Only `elements::Voice` is used at run
time; `Part`, the reverb and the Ominous voice are compiled but never instantiated. No firmware, driver,
UI, codec or flash code is used.

`rng_scope.hpp`, `resampler.h` and `patches/apply.cmake` are Texture Cloud's shared port files with only
the namespace (and the patch-failure message) changed.

## Structure
- `core.h` / `core.cpp`: the only adapter code that sees upstream headers (wrappers in the built-in
  registry see only `core.h`). `Core` holds one `elements::Voice` in caller storage plus the per-voice
  part of `Part::Process`: the panic state and the resonator level meter.
- `dsp.h`: the ABI-2 module. Up to 8 voices; each is placement-new'd into **zeroed** `WS2_LARGE`
  storage (`sizeof(elements::Voice)`, 109,632 bytes with g++ x86-64) and rebuilt in `reset`. Each voice
  has its own RNG register, seeded `seed ^ (seed >> 32) ^ (channel + 1) * 0x9e3779b9` as Macro Oscillator.
- Rate: the core runs at 32 kHz (`elements::kSampleRate`) in 16-frame blocks (`kMaxBlockSize`) behind
  a FIFO. One shared core clock: the blow/strike inputs go host → 32 kHz through one converter (blow on
  the left lane, strike on the right), and each voice has its own 32 kHz → host converter. Both are
  bypassed when the host runs at exactly 32 kHz. Elements is never re-rated: its tables, tuning and
  delay lengths assume 32 kHz.
- Controls (all parameters, pitch, gate, strength) are read at the first host frame of each core block,
  per voice.

### Part::Process for one voice (`elements/dsp/part.cc:150-212`)
`Core::run` copies, for one voice: the panic reset (`Voice::Panic`, then the inputs pass through for one
block); the `space` → raw gain and spread law; the pitch lookup
`lut_midi_to_f_high[p >> 8] * lut_midi_to_f_low[p & 0xff]` with `p = (note + 48) * 256` clamped to
0..65535; `set_resonator_model`; `Voice::Process(patch, f, strength, gate, blow, strike, raw, center,
sides, 16)`; the mixdown into zeroed buses (right = center − side, left = center + side with the raw
crossfade); `SoftLimit`; the resonator meter on the right bus and the panic threshold (200). Not copied:
the voice allocation (one voice per channel instead), the reverb, the Ominous voice, the exciter meter.

Then the firmware's codec stage (`elements/elements.cc:105-106`, stmlib `SoftConvert`) without the
int16 rounding: `clamp(SoftLimit(0.5 x), -1, 1)`. It sets the output level to the hardware's and bounds
every voice at ±1.

The note is `60 + coarse + fine + 12 × pitch volts` (0 V = middle C, as Macro Oscillator).

### Patch fields the hardware never exposes
These keep `Part::Init`'s values (`part.cc:39-58`); `Part::Seed`'s per-unit serial scramble is not used:
`exciter_signature` 0, `resonator_modulation_frequency` 0.5 / 32000 (the 0.5 Hz side-channel LFO),
`resonator_modulation_offset` 0.1, `reverb_diffusion` 0.625 and `reverb_lp` 0.7 (unused without the
reverb), `modulation_frequency` 0 (unused by the voice).

### Parameter clamps (`cv_scaler.cc:172-186`)
`bow_timbre`, `flow`, `blow_timbre`, `mallet`, `geometry`, `brightness`, `damping` and `position` are
clamped to [0, 0.9995], `strike_timbre` to [0, 0.995]; `envelope`, `bow`, `blow`, `strike`, `space` and
`strength` (parameter plus input) to [0, 1].

## Patches (`patches/`, applied at configure time by `apply.cmake`)
- `stmlib-msvc-inline.patch` (stmlib, from Texture Cloud): MSVC has no `__attribute__((always_inline))`.
- `resources-empty-table.patch`: `lookup_table_uint32_table[] = {}` is a GNU extension (MSVC C2466).
  One null entry; the table is never read.
- `bow-slope.patch` (Stage 2): the bow table's fixed slope `6.0f` (`resonator.h:95`) becomes the member
  `bow_slope_`, set by `Resonator::set_bow_slope` and forwarded by `Voice::set_bow_slope`; `Resonator::Init`
  sets it to `6.0f`. At the default the multiply is the same float operation, so the output is
  bit-identical (the oracle hashes below are unchanged with the patch and the Stage 2 defaults).
- `exciter-idle-at-init.patch`: `Exciter::Init` leaves `phase_` to the zeroed static memory, so the
  strike sample player (`mallet` below 0.4) plays its first sample at power-on with no gate. The module
  rebuilds its voices on every reset and patch load, where that was a loud spurious hit (measured: peak
  1.3 from four idle voices). Init now sets `phase_ = 0xffffffff`, past every sample (all are shorter than
  65536 frames): the player is silent until the first rising edge, which sets the phase to 0 exactly as
  before. The blow exciter's granular player wraps its phase freely, so only its start point moves.
- `denormal-floor.patch`: web builds only (`__EMSCRIPTEN__`). Adds 1e-18 (-360 dB) to the blow signal before
  the diffuser and to the resonator's input (again after the string models' DC blocker). WebAssembly can't
  flush denormals to zero, and in silence the ringing filters made one voice up to 56 times slower (334% of
  a core). It also floors the exciter's output before its low-pass and the level meter's square (1e-20), and
  `core.cpp` starts the mix buses at 1e-18 and floors the panic meter's square: meters of the form `x*x - level`
  and the soft limiters' squares made denormals even with the floors above. Desktop output stays bit-identical to upstream.

## Stage 2: vibrato and bow pressure
Four parameters appended after `fine`; their defaults leave the output bit-identical (`test_oracle`
asserts the Stage 1 hashes on MSVC x64; `test_stage2` checks the rest).
- **Vibrato** is adapter only (`dsp.h` `Vibrato`): once per 16-frame core block an offset in semitones,
  `depth/100 × fade × sin(2π phase)`, is added to the voice's note before `Part::Process`'s pitch lookup.
  `fade` is 0 until `vibrato_delay` seconds after the gate rise, then ramps to 1 over 0.2 s. Each voice
  has a drift register (xorshift32, seeded from its voice seed, separate from the upstream RNG stream):
  a fixed rate offset within ±3% drawn at reset, and a random start phase drawn at each gate rise.
  Depth 0 skips the offset, so the note is untouched. `test_stage2` drives the oracle with the same
  `Vibrato` and gets 0 mismatches; output before the delay ends equals the plain output.
- **Bow pressure** maps 0..1 to the slope `2 + 8 × (2.25^x − 1)` (2 to 12, exponential), and exactly
  `6.0f` at 0.5, set on the voice each core block. Measured on the bowed oracle case: pressure 0.1 (slope
  2.68) held RMS 0.0265, 0.5 → 0.0114, 0.9 (slope 10.6) → 0.0072. A struck-only sound is unchanged by it.
- **Bowed position (report only).** `position` already shapes the bowed modes: in
  `Resonator::Process` (`resonator.cc:172-183`) each bowed waveguide's output enters `center` weighted
  by the same position cosine amplitudes as the modal filters. The bow feedback sum (`bow_signal`) is not
  position-weighted, and the String models do not use the bow table at all.
- **Intensity macro (report only, not built).** One knob could move `strength`, `bow_pressure` (down) and
  `brightness` together; left for the owner to decide.

## Oracle (`tests.cpp`, `test_oracle`)
At 32 kHz, 1 channel, the module is bit-identical (after its 16-frame FIFO delay) to an `elements::Voice`
driven directly: the same zeroed storage and seed, `Voice::Process` every 16 frames, and the mix code
above written out again in the test. Three cases, 4 s each, gate held 2 s then released, pitch 0 V,
other parameters at their defaults. FNV-1a 64 over the float bits of the oracle's interleaved L/R:

| Case | Settings | Hash |
|---|---|---|
| bowed | bow 1, strike 0 | `45245079d557398d` |
| blown | blow 1, strike 0 | `0c7965be2e4839f9` |
| struck | strike 1, model 1 (String) | `ad96785c35ddbab2` |

0 mismatches in all three (MSVC 19.44 Release, x64).

## Latency
Gate to output: `lround((16 + 47.5) × rate / 32000)` host frames: 88 at 44.1 kHz, 95 at 48 kHz, 191 at
96 kHz; 16 at 32 kHz (bypass). The output converter is a 96-tap windowed sinc (47.5 frames of group delay
at 32 kHz). The blow/strike inputs add the input converter's delay (about 47.5 host frames at 48 kHz).

## CPU (diagnostic only)
8 voices held, all bowed (Modal), 48 kHz, 128-frame blocks, MSVC Release on the owner's laptop:
2,159–2,203 ns per host frame, 10.4–10.6% of real time, in quiet runs (Stage 1 and Stage 2 alike; vibrato
off). Runs while other parallel builds or tests used the machine read 29–46%. Not measured on the Pi; see
the item's Upload notes.

## Limitations
- At most 8 voices. Each voice costs about 107 KiB of `WS2_LARGE` memory and a full Elements voice of
  CPU (64 modal filters plus 8 bowed waveguides at 32 kHz, or 1–5 strings).
- No reverb (`space` keeps only the stereo law); patch the lab Reverb after the module.
- No FM input (Elements' FM attenuverter); modulate `coarse`/`fine` or the pitch input instead.
- State is a version word: a reloaded patch restarts every voice from silence.

## Known differences from the hardware
- **External inputs reach every voice.** Upstream feeds `blow`/`strike` only to the active voice
  (`part.cc:174-187`); here each channel is its own voice, so the mono inputs go to all of them.
- **No voice allocation.** The hardware cycles its voices on each gate (`Part::Process`), and all of its
  voices share one gate; here each channel's gate drives its own voice, and the host allocates voices.
- **No control smoothing.** `CvScaler` low-pass filters several knobs (0.05/0.01 coefficients), slews the
  V/oct pitch below a quarter-tone, smooths FM, and reads the gate one control frame late. The module
  takes the values as they arrive at each 16-frame block start; smooth them upstream if needed.
- **Pitch reference.** 0 V = MIDI 60 (middle C) plus `coarse`; the hardware's note is its V/oct CV plus
  the quantized coarse knob plus 19 semitones.
- **Output stage.** The codec's int16 rounding is not applied (the soft limit and clip are).
- **Power-on strike.** See `exciter-idle-at-init.patch`.
- `strength` is a parameter plus a 0..1 CV; the hardware's is `1 − pressure CV`.
