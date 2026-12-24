<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Texture Cloud: design and provenance

## Origin and licence
DSP port of **Mutable Instruments Clouds** by Emilie Gillet: `pichenettes/eurorack` commit
`f4cfa7697095a28d292bff758beb51deb49b5a86` and `pichenettes/stmlib` commit
`e3bd7c9cc00e4364166f9905c0509b6ffd0535ec` (the same pins as Macro Oscillator). Both are fetched at
configure time from `codeload.github.com` tarballs checked by SHA-256 (`upstream.cmake`); no upstream
tree is vendored. The upstream code is MIT (`LICENSE-MIT.txt`); the adapter (`dsp.h`, `core.*`,
`resampler.h`, `rng_scope.hpp`, tests, CMake) is GPL-3.0-only.

Compiled: `clouds/dsp/*.cc`, `clouds/dsp/pvoc/*.cc`, `clouds/resources.cc`, `stmlib/dsp/units.cc` and
`stmlib/dsp/atan.cc`, with `-DTEST`. `stmlib/utils/random.cc` is not compiled: `rng_scope.hpp` is
force-included into the upstream sources and replaces the global `Random` with a per-instance register
(the same shim as Macro Oscillator, guarded so the two can share a translation unit). No firmware,
driver, UI, codec or flash code is used; `GetPersistentData` is not used.

**Mode 4, Shimmer,** is **Oliverb** from Matthias Puech's **Parasites** firmware (MIT):
`mqtthiqs/parasites` commit `32fa66f5acce1bff2f0a7bdd041e29bad3222557` (2021-02-18, still HEAD on
2026-12-07), fetched as the codeload tarball, SHA-256
`4fa4f2d63528a93333d5ae8f0380588748f0f69ca717402435baaaa1185a132e`, FetchContent name
`texture_cloud_parasites`. The Parasites tree is never on the module's include path. Taken from it:
- `clouds/dsp/fx/oliverb.h` and `clouds/dsp/random_oscillator.h`, copied at configure time into a build
  overlay (`<build>/texture_cloud_upstream/overlay/clouds/dsp/...`). One patch applies there,
  `patches/overlay-random-oscillator-include.patch`: `#include "../resources.h"` becomes
  `#include "oliverb_resources.h"`. Both trees' `clouds/resources.h` use the guard `CLOUDS_RESOURCES_H_`,
  so whichever came first would hide the other. `oliverb_resources.h` (this module) includes eurorack's
  `resources.h` and declares `lut_raised_cos` and `LUT_RAISED_COS_SIZE` (257).
- `lut_raised_cos` (257 floats), extracted from Parasites' `clouds/resources.cc` by a CMake regex into the
  generated `overlay/oliverb_resources.cc`, which includes `oliverb_resources.h` (without the `extern`
  declaration a namespace-scope `const` array has internal linkage and the link fails).
- `lut_window` and `lut_sine_window_4096` are byte-identical in the two trees; eurorack's are used.
- Parasites' `fx_engine.h` adds 54 lines to eurorack's and removes none (whitespace ignored):
  `SoftLimit()` and two `InterpolateHermite` overloads. They are applied to eurorack's file as
  `patches/fx-engine-oliverb.patch`, so the binary has exactly one `clouds::FxEngine`; Parasites'
  `fx_engine.h` is never compiled into the module. The patch only adds members, and the 12 mode 0–3
  hashes below are unchanged with it.

## Structure
- `core.h` / `core.cpp`: the only adapter code that sees upstream headers. `Core` holds a
  `GranularProcessor` by placement new in zeroed storage (the firmware's object is static, and `Init`
  leaves `silence_` and filter memories to that), with buffers of 118784 and 65408 bytes
  (`clouds.cc` `block_mem` and `block_ccm`) in `WS2_LARGE` memory from `prepare`. Every `Init`,
  `Process` and `Prepare` runs inside the instance's RNG scope. Per block it sets mode, quality and
  parameters, then calls `Process` and `Prepare`, as `clouds/test/clouds_test.cc:148-149` does.
- `dsp.h`: ports, parameters, the 32-frame FIFO, int16 conversion (×32768, rounded, clipped, NaN → 0;
  back as /32768), trigger edge latch and host-rate conversion. Module wrappers include only this
  and `core.h`, so they never parse upstream code with another port's include paths.
- `resampler.h`: a causal polyphase windowed-sinc converter (96 taps at the lower rate, Blackman-Harris,
  128 interpolated phases), used host → 32 kHz and 32 kHz → host. Both are bypassed at exactly 32 kHz.

`core.cpp` also holds mode 4: `Shimmer` is an `Oliverb` by placement new in zeroed storage (the
firmware's object is static; `RandomOscillator::Init` leaves `phase_`, `phase_increment_` and
`direction_`, and `Oliverb::Init` the filter memories and `smooth_size_`, to that; a stack `Oliverb`
crashes in `Process`). Its own 16384 × `uint16_t` engine buffer (32 KiB) and an 8192-frame stereo
float pre-delay (64 KiB) are `WS2_LARGE` memory from `prepare`; upstream shares the Clouds reverb
workspace instead. Oliverb's `Init` and `Process` run inside the RNG scope (the oscillators draw from
`stmlib::Random`). A mode 4 block, at 32 kHz in 32 frames: int16 → float (/32768), the pre-delay, the
mapping of Parasites `granular_processor.cc:189-226` verbatim (diffusion `0.3 + 0.5·spread`, size
`0.05 + 0.94·size`, mod rate `feedback`, mod amount `reverb·300`, ratio `SemitonesToRatio(pitch)`, the
±0.7 st shimmer ramp with slew 0.4, decay `density·1.3 + 0.15·|pitch|/24`, texture → LP/HP, and the
freeze branch: input gain 0, decay 1, LP 1, HP 0; otherwise input gain 0.5), `Oliverb::Process`, then
the dry/wet crossfade of lines 404–417 (`lut_xfade_in/out`, interpolated `dry_wet`, post gain 1.2) and
`SoftConvert` (lines 433–436). Mode 4 has no feedback stage, diffuser, pitch shifter, filters or Clouds
reverb (Parasites lines 319, 347, 421 skip them).

**Mode switches into or out of 4** are non-benign, as in Parasites (lines 291–293, 524–531): the switch
block is silent. Entering re-initialises Oliverb (its buffer cleared) and clears the pre-delay; the
crossfade continues from the last block's mix. Leaving runs the Clouds processor on that block from its
own state (it did not run during mode 4) and outputs silence; when its own mode changes too, its own
switch silence falls in the same block.

**Controls** are the effective channel-0 values at each core block's first frame (32 frames at
32 kHz). `freeze` is the parameter OR the gate, written every block, because a buffer re-lay in
`Prepare` clears it. A rising `trigger` edge anywhere in a core block sets `trigger` for that block
only; the trigger level goes to `gate` (`frame_transformation.cc:77`). Pitch is clamped to ±48 st
(`cv_scaler.cc:194`), the unit parameters to 0..1. Mode and quality are rounded and clamped.

**Defaults** follow the knob positions a patch starts from on the original: position, size, texture,
spread at the middle; density 0.7 (random grains at a moderate rate; 0.5 would be no grains);
mix 0.5; feedback 0; reverb 0.3 (audible but not washed); quality 0 (stereo hi-fi).

**State** is a version word. Loading state resets the DSP, as Macro Oscillator does.

## Upstream patches (`patches/`, applied at configure time)
- `stmlib-msvc-inline.patch`: Macro Oscillator's MSVC patch, unchanged.
- `window-start-clears-done.patch`: `clouds/dsp/window.h` `Window::Start` must set `done_ = false`.
  At this pin it does not: commits `fbb53ba` and `0e3756f` each removed one of the two duplicate
  assignments, and the merge `d1d8839` kept neither. Without it Stretch mode's wet signal is silent
  (every WSOLA window is born finished). The patch restores the line the firmware shipped with.
- `correlator-shift-32.patch`: `Correlator::EvaluateNextCandidate` shifts a `uint32_t` by
  `32 - offset_bits`, which is 32 when `offset_bits == 0`: undefined behaviour. The Cortex-M4 firmware
  gets 0 bits from the next word; x86 scalar code gets the whole word, and MSVC's vectorised code gets 0,
  so the unpatched Release build mixed both. The patch defines the firmware result. It cannot keep the
  unpatched Release bits (no single definition does): it changes Stretch-mode output only (the three
  mode-1 hashes below were taken with it). Found by reading, not by a sanitizer.
- `fx-engine-oliverb.patch` (mode 4): Parasites' 54 added lines in `clouds/dsp/fx/fx_engine.h`, added
  to eurorack's (see "Origin"). Adds members only.
- `overlay-random-oscillator-include.patch` (mode 4): applied to the build overlay's copy of Parasites'
  `random_oscillator.h` only (the `overlay-` prefix keeps it out of the eurorack set).
- `denormal-floor.patch`: web builds only (`__EMSCRIPTEN__`). Adds 1e-18 (-360 dB), alternating in sign so
  the high-pass filters keep it, to the granular output before the diffuser, filters, feedback and reverb.
  WebAssembly can't flush denormals to zero, and in silence they made the module 8 times slower. Desktop
  output stays bit-identical to upstream. It also adds 1e-18 before the looping delay and stretch modes' low-pass filters, an
  alternating 1e-18 after their high-pass, and 1e-15 before SoftConvert's square; `core.cpp` adds 2e-15 to every other sample of
  the shimmer mode's wet signal. Modes 2 and 4 were still 40% and 18% of a core in silence.

No MSVC fix was needed in the Clouds or Oliverb sources beyond the stmlib patch. The reference
executable needs `clouds/dsp/frame.h` included before `oliverb.h`, which uses `FloatFrame` without
including it.

## Oracle
At a 32 kHz host rate the module is bit-identical to `GranularProcessor` driven directly (the test's
`Oracle`: zeroed storage, the same buffer sizes, seed, int16 conversion and `Process`/`Prepare` per
32 frames, without `Core`). Stimulus: 6 s of stereo plucks, a freeze gate from 2.5 to 3.5 s and trigger
pulses (5 ms) at 1.0, 1.75, 4.2 and 5.1 s; `ws2_config.seed` 42. FNV-1a 64 over the interleaved int16 output (MSVC x64
Release, both patches applied):

| Mode | Setting 0 | Setting 1 (quality 1) | Setting 2 |
|---|---|---|---|
| 0 Granular | `b3a1bf480d574dd2` | `4a58f847d5ee872e` | `fb134ced732fbcdd` |
| 1 Stretch | `b2ecc455f2005e6c` | `5100d8f13b9f72e6` | `2c4287ad2e6bf44d` |
| 2 Looping delay | `fdf6b410dc810581` | `4aaa9f90d7d88c13` | `4017e6339082dbe1` |
| 3 Spectral | `3e3fc2f9f27fb21f` | `790cd2e90cd73511` | `f7d560093ad1cb65` |

The settings are in `tests.cpp` `setting()`. Floating-point code means other compilers or CPUs can give
other hashes; the bit-identity test (module vs. oracle on the same build) is what must hold.

**Unchanged by mode 4** (2026-12-07): with `fx-engine-oliverb.patch` applied and the mode 4 code in
`core.cpp`, all 12 hashes above are the same.

### Oliverb oracle (mode 4)
Two executables, as Macro Oscillator's `compare_reference.cmake`: `texture_cloud_oliverb_reference` is
compiled against Parasites' own `clouds/` tree (its `fx_engine.h`, `resources.h`, `resources.cc`), the
pinned stmlib and the same RNG shim, and drives `clouds::Oliverb` directly with Parasites' mapping
(`granular_processor.cc:189-226`, verbatim). `abi2_texture_cloud_tests --oliverb-hashes` drives the
module's `Shimmer` stage. Both use zeroed storage and engine buffer, register `rng_seed(42)`, and the
stimulus in `oliverb_oracle.h`: 4 s of int16-quantised stereo plucks at 32 kHz in 32-frame blocks.
The ctest `abi2_texture_cloud_oliverb_oracle` (`patches/compare_oliverb.cmake`) requires equal output.
FNV-1a 64 over the float output bits (MSVC x64 Release), equal in both on the first build:

| Case | Settings | Hash |
|---|---|---|
| plain | pitch 0, size .6, density .7, texture .4, spread .6, feedback .3, reverb .4 | `1e9db3105016bdcd` |
| shimmer +12 | pitch +12, size .8, density .75, texture .45, spread .8, feedback .3, reverb .3 | `1d192504485c1499` |
| freeze | pitch −7, size .5, density .6, texture .7, spread .4, feedback .6, reverb .7; freeze from 1.5 s | `4aa6fb5d3a2fdb40` |

The oracle covers Oliverb and the mapping. The pre-delay, crossfade and `SoftConvert` around it are
the adapter's (Parasites lines 404–436 for the last two) and are covered by the mode 4 tests: finite
and bounded at 32/44.1/48/96 kHz, block independence at 32 and 48 kHz, no allocation, and switches
3 → 4 → 0 and 0 → 4 → 0 with one silent block each way.

## Latency
Input converter + output converter + FIFO, declared through `latency_frames` and checked by an impulse
test (measured = declared):

| Host rate | Latency |
|---|---|
| 32 kHz | 32 frames (1.0 ms, FIFO only) |
| 44.1 kHz | 176 frames (3.99 ms) |
| 48 kHz | 191 frames (3.98 ms) |
| 96 kHz | 382 frames (3.98 ms) |

## CPU (printed by the test, not asserted; MSVC x64 Release, one laptop core, 32-frame core block)
- Normal block: Granular about 2 µs, Spectral about 6 µs.
- The re-laying `Prepare` itself is cheap: a switch to Spectral costs about 0.8–0.9× a Granular block,
  a quality change about 1.1–1.2×.
- The spike is in the first Spectral blocks after a switch: the worst of the next 32 blocks is
  about 175–190 µs (about 100× a Granular block, 18% of the 1 ms core-block period), as the phase
  vocoder's first frame is computed in one block.

Mode 4 (same build): a Shimmer block about 5 µs. Entering Shimmer (silent block, `Oliverb::Init`,
96 KiB cleared) about 1.8 µs, the worst of the next 32 Shimmer blocks about 6 µs (about 2.4× a
Granular block); leaving it about 2.6 µs. No spike comparable to Spectral's.

## Limitations
- One stereo voice: polyphonic inputs are summed; outputs have one channel.
- Controls and gates resolve to 1 ms (one core block); a trigger shorter than that still fires once.
- Mode and quality switches have no crossfade (one silent block), as on the original.
- Host-rate conversion band-limits the effect to below about 14.7 kHz at every host rate, because the
  core runs at 32 kHz; at 32 kHz host rate the conversion is bypassed.
- No listening was done by the builder; the owner listens in Shop.

## Known differences
- `lut_quantized_pitch` (the pitch knob's detent curve, `cv_scaler.cc:180`) is not applied: `pitch`
  is a plain semitone value. It is a control curve, not DSP.
- No CV scaling, calibration, knob smoothing or blend-knob routing from `cv_scaler.cc`: parameters go to
  `clouds::Parameters` directly.
- The two upstream patches above change Stretch mode from the pinned source (silent → working, and a
  defined correlator shift).
- No sanitizer build was available; see the item's upload notes.
- **Mode 4 vs. Parasites.** Modes 0–3 are stock eurorack Clouds, not Parasites' Clouds (Parasites
  changed, among other things, the feedback filter Q and gain law); only Oliverb comes from Parasites.
- The **pre-delay** is a plain stereo delay line of `position × 8192` frames (at most 256 ms at
  32 kHz, integer frames, read once per block, no crossfade when it moves). Parasites drives it through
  its modified WSOLA player at `position × 0.25` of the recording buffer, with tap-tempo sync from
  `trigger`; here `trigger` does nothing in mode 4.
- **Quality** does nothing in mode 4: it always runs at 32 kHz and in stereo. Parasites runs Oliverb at
  16 kHz with low fidelity on, and mixes the input to mono in the mono qualities.
- Oliverb has its **own buffer** (16384 × `uint16_t`) instead of sharing Clouds' reverb workspace, and
  the Clouds processor keeps its state while mode 4 runs: on leaving mode 4 it continues from that
  state (Parasites re-lays and clears its buffers on that switch). The switch block is silent in both.
- The crossfade's interpolator starts from the last block's mix when entering mode 4 (Parasites keeps
  one interpolator for all modes).
- Widening `mode` to 0–4 keeps every saved value; a control mapped to the normalised range of `mode`
  (0..1) now spans five modes instead of four.
