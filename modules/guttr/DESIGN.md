<!-- SPDX-License-Identifier: GPL-3.0-only -->
# GUTTR design (`guttr`, kind `new`)

## Origin and licence
GUTTR is the owner's own GUTTUR synthesis, GPL-3.0-only (owner's licence choice of 2026-11-15, recorded in
the package's `NOTICE.txt`). Source: lab `docs/context/future_modules/guttur/package/` (C++ translation of
the owner's `guttur-worklet.js`; no third-party code). Reference snapshot: lab commit
`c083b26722b5b4d09e3285ab43f93e93be192f4f` (the workshop pin at the original port).
This folder restructures `src/engine.cpp`,
`src/tables.cpp`, `src/tube.cpp`, `src/room.cpp`, `src/internal.h` and `src/reference_constants.h` into
header-only files under `guttr/`, so that `module.cpp` alone (wsmod C4) and the lab's module catalogue
both compile it. The original throat synthesis equations are retained; the polyphonic post-grit
routing and idle guard reset deliberately differ. Left in the lab folder, not ported: the JS
reference (`reference/`), the comparison and render tools (`tools/`), the offline and benchmark apps
(`apps/`), the standalone allocator path, telemetry, `loadPreset` and the old ABI 2 adapter.

**Historical port check (initial port, before the poly-grit/idle-guard corrections).** A scratch
harness (not committed) built the package's standalone engine and the initial module side by side and rendered three 3-second timelines through each: one note; three notes with
growl, creak, flutter, rasp, vibrato and `wet` 0.4, with events between control ticks; and one note with
8 throats, `looseness` 0.9 and `grit_after` on. With the package's parameters rounded to float, as the
host delivers them, the outputs were **bit-identical** on every sample (x86-64, GCC 13.3, -O2,
2026-11-27). With the package's double defaults the difference was at most 2e-6. This is historical
evidence for those three timelines, not a fresh standalone comparison of the corrected head; neither
the new channel-local nonlinear routing nor the idle-restart changes have been validated against the
old package. The original mono transfer is retained, but no blanket bit-identical claim is made.

## Signal path
```
notes ──▶ note table (16) ──▶ throat allocator (16 throats, 1–8 per note, leader + followers)
           per throat: LF pulse mipmaps (17 Rd × 8 levels) ─ closure decisions (jitter, shimmer,
           growl, creak, fry, breaks) ─ breath + rasp + flutter noise ─ 10 parallel SVF resonators
           (tube grid, ramped over the tick) ─ pitch-following HPF ─ antiderivative tanh drive ─
           gain, distance low-pass, pan, ITD, head shadow ──▶ dry L/R + room send
poly texture + post-grit: channel-local dry/send shaping before the shared room
bus: early reflections + 8-line FDN ─ [post-grit only for mono texture] ─ body/air shelves ─ low-mid guard ─ DC block ─
     level + 12 dB makeup ─ 2.5 ms look-ahead limiter (ceiling 0.891) ──▶ left, right (one channel each)
```
Files: `guttr/params.h` (the 37-row table), `guttr/common.h` (constants, hash and noise generators,
biquad), `guttr/tables.h` (pulse mipmaps with the radix-2 FFT, tube grid, bandwidth model),
`guttr/room.h`, `guttr/singer.h` (one throat), `guttr/engine.h` (memory layout, notes, control tick,
per-sample paths, idle bus), `dsp.h` (descriptor, parameter reading, events, process).

## Per-voice parameters
- 23 parameters carry `PER_VOICE`: the phonation, instability, texture and tract controls, `style`,
  `looseness`, `spread` and `size_spread`. They shape throats on the selected event channel;
  multiple notes on that channel share its controls. 14 are global: `attack`,
  `release`, `glide`, `throats`, `distance`, `azimuth`, `room`, `decay`, `wet`, `drive`, `body`, `air`,
  `level` and `grit_after`.
- Each note remembers its event channel (clamped to 0–15). Its throats read per-voice parameters from
  that channel and global ones from channel 0. A signal with fewer channels than the note's channel is
  read on channel 0: `Signal::ch` already does that for one channel; for 2–15 channels the SDK would
  return 0, so `dsp.h` clamps itself.
- The core keeps a snapshot per voice channel, `chP[16]` (37 doubles each), with the global values copied
  in, plus `G`, every parameter at channel 0. At each control tick it refreshes `G` and the snapshots of
  the channels that own active or fading throats or live notes. Throat code reads its owner's snapshot
  where the package read one global array.
- A note-on reads its own snapshot at its event frame. This gives the group size (`throats`) and the
  placement (`size`, `size_spread`, `spread`, `looseness`, `azimuth`, `distance`). A channel no throat
  uses starts its snapshot from these values.
- A tick that sees a channel's values change re-places that channel's throats, as the package did for
  any change. A change of a global value re-places every throat.
- **Post-grit routing:** the original nonlinear bus transfer cannot isolate per-voice parameters:
  tanh(a + b) is not tanh(a) + tanh(b). If all five drive controls (growl, rasp, shimmer, jitter,
  creak) have one-channel signals, preserve the original shared dry/wet bus transfer. If any has
  multiple channels, select channel-local routing at the fixed control tick. Sum all throats on
  their event channel, shape that stereo dry contribution and its mono room send using that
  channel's five values, then sum channels in ascending order and run the shared room, shelves,
  guard and limiter. This is an intentional poly-only change to the original signal path; the
  room is driven by shaped sends and is not itself post-shaped. No new parameters or flags.
  The downstream shared effects still couple the voices. Fading steals keep their old channel
  until handover. Mode selection follows signal channel count, not the instantaneous values;
  a poly texture cable may therefore change the sound even if all its values are equal. The switch
  takes effect on a control tick without crossfade and may be audible. Owner listening acceptance
  of this intentional polyphonic timbre change is outstanding; shared downstream dynamics and
  throat stealing still couple notes, so channel-local control does not imply isolated final audio.
- Reasons for the global set: `distance` and `azimuth` place the whole group in space. `attack`, `release`
  and `glide` stay with the package's ensemble behaviour. `throats` sets allocation. The rest act on the
  shared bus.
- **In the engine.** `demos/keyboard-poly-vowel.json` plays four notes through `host.keyboard` (4 voices),
  with its poly `pitch` on a modulation cable to `vowel`. A scratch instrumentation of that render (not
  committed, 2026-11-27) saw note-ons on channels 0–3, a 4-channel `vowel` signal, and channel snapshots
  of 0.050, 0.254, 0.458 and 0.663: each note had its own vowel.

## Control clock
- One internal 128-frame tick, counted from `prepare`/`reset`, whatever the host block size.
- The host block is split at event offsets (`Block::split`) and at tick boundaries. At a tick boundary the
  parameters are sampled at that frame and `control()` runs. After the tick's 128th frame, `finish_tick()`
  closes it: RNG hand-over, voice lifecycle, steal hand-over, ramp snapping, low-mid guard, idle check.
- Note events act at their sample offsets. An event on a tick boundary acts before that tick's control.
- Inside a tick the throats read tick-constant snapshots. The regular singer-major path (post-grit off
  or mono texture) retains the original singer accumulation order into `dryL/dryR/send`; poly texture
  post-grit instead groups singers by event channel and accumulates shaped channels in ascending order.
  The bus runs per sample in both paths. This is not an assertion of identical output to the package.
- `tests.cpp` compares both stereo buffers bit-for-bit for host blocks of 1, 17, 128 and 512 frames
  on the committed timelines: off-tick note events, choke and global/per-voice ramps; poly post-grit
  with two note channels; and release to idle followed by off-tick restart. These tests establish
  partition invariance for their inputs, not all possible host timelines or topology transitions.

## Notes and throats
- **16 note records.** `note_id` ≥ 0 matches by (source, `note_id`). Otherwise the newest record with
  no `note_id` and the same (source, channel, key) matches, as in the engine's held-note ledger. A
  note-on with an identity already held releases the old note first.
- **A note-on with every record taken** reuses the oldest released record, else the oldest held one.
  That note's throats fade and go to the new note first.
- **Throats per note:** `throats` (1–8), read at note-on. Free throats are used first, then ownerless
  fading ones, then stolen ones: released notes' throats first, oldest first.
- **Throat lifecycle.** A stolen or choked throat is marked (`killFade` 1). At the next tick it fades to
  zero over 128 frames (`killFade` 2). At that tick's end it is reset and, if its new note still exists,
  assigned to it with the package's placement, lag and scoop. The package's leader/follower lag, slip,
  scoop and settle are unchanged.
- **Choke.** A choke with a `note_id` matches that note. One with a channel and no `note_id` matches the
  anonymous (channel, key). One with neither matches every note of its source; source `UINT32_MAX`
  means every source. Matching notes are removed at once and their throats fade within two ticks (at
  most 256 frames), with no release.

## Memory
- The module struct holds three pointers and a size (24 bytes). Everything permanent sits in **one
  WS2_LARGE allocation** made in `prepare`. `memory_requirements` reports exactly its size,
  `Layout::of(rate).total`, and `tests.cpp` checks that the two are equal. The FFT scratch is declared
  separately as **prepare scratch** (`scratch_bytes`, 0031): the host lends it for the `prepare` call and
  takes it back when `prepare` returns.

  | Part | Size |
  |---|---|
  | Core: pulse tables 3.35 MB, tube grid 76 KB, 16 throats 42 KB, limiter 32 KB, snapshots 4.7 KB, poly-grit scratch/cache 3,328 B | 3,518,720 B |
  | Room lines, 8 × 8192 floats (16384 at 96 kHz) | 256 KB (512 KB) |
  | Early-reflection buffer, 4096 floats (8192 at 96 kHz) | 16 KB (32 KB) |
  | **Permanent total** at 44.1 and 48 kHz (96 kHz) | **3,815,680 B** (4,094,208 B) |
  | FFT scratch, prepare scratch only, returned when `prepare` ends | 768 KB (786,432 B) |
- Room line length is the next power of two at or above `2861 × rate / 48000 × 1.6 + 16`. Line 8 at
  `room` 1 is the longest, and the margin covers modulation and interpolation, so a delay never clamps at
  any rate up to the SDK's 384 kHz. The package's fixed 8192-sample lines clamped at 8000 samples above
  about 70 kHz.
- Tables are built in `prepare` (about 0.1 s on x86-64). A second `prepare` reuses the allocation when it
  is large enough.
- `process`, the event path and `reset` allocate nothing. They take no locks, do no I/O, raise no
  exceptions and log nothing. `tests.cpp` checks every process call with the allocation watch, and the CPU
  probe counted 0 allocations and 0 faults. `reset` clears the room lines (about 280 KB at 48 kHz) with a
  plain fill.
- The bus goes idle when no throat is active and the bus and room peaks stay below 1e-7 (−140 dBFS) for
  `(room line + look-ahead) / 128 + 4` ticks (68 at 48 kHz). Then the room, shelves, guard, DC blocker
  and limiter are cleared, including the low-mid guard's envelope, cut and ramp. Later segments write
  exact zeros, flagged constant, until a throat starts. No residual guard ramp advances on idle
  host segments; a restart therefore cannot inherit partition-dependent rounding.
  This removes denormal tails and makes silence free.

## `double` state
All synthesis state is `double`, as in the package, and the port check above depends on it. The
Cortex-M7's FPv5-D16 has double-precision hardware. This covers:
- per throat: phase, increment, envelopes, pitch, the SVF integrators, coefficients and their ramps,
  noise and flutter filters, gains, ITD, drive memory and the pending start and stop times;
- the bus: biquads, DC blocker, low-mid envelopes, room damping filters, limiter queue and buffers,
  master and wet gains;
- the core: control time, shared jitter, parameter snapshots and bounded post-grit scratch/coefficients.

Pulse tables, flow and harmonic tables, the tube grid, room lines and ITD lines are `float`. C6 reports
11 double-precision libm symbols (`cos`, `exp`, `hypot`, `log`, `log10`, `log1p`, `log2`, `pow`, `sin`,
`sqrt`, `tan`), with no heap or static-guard symbols.

## Flags (modulatable policy)
- Every continuous parameter is `MODULATABLE|AUTOMATABLE`, plus `PER_VOICE` per the list above.
- `throats` is `STEPPED|AUTOMATABLE`, not modulatable, because it sets how many throats a note allocates.
- `grit_after` is a two-state switch (the package tested `> 0.5`). Its old adapter already made it
  stepped with step 1, and as a stepped parameter that sets neither allocation nor structure it is
  `STEPPED|MODULATABLE|AUTOMATABLE` by policy. Moving it under modulation switches the grit stage.

## Latency and state
- `latency_frames()` is `round(0.0025 × rate)`, the limiter look-ahead.
- No `save_state`/`load_state`: the patch saves the parameters, and nothing else needs to survive a save.
  The package's state held parameters, seed and preset trim. The seed comes from the host config, and
  the trim is now `level` (README "Presets").

## Deviations from the package
0. **+12 dB bus makeup** (workshop output-level, 2026-12-09). The package was calibrated quiet: a default
   note rendered about −24 dBFS RMS (−13 dBFS peak), 21–26 dB under a full-scale VCO, and the package's own
   TEST_RESULTS show the same (RMS 0.025–0.057). `Calibration::makeupDb = 12` adds to `level` at the bus gain,
   after grit, drive and the guard and before the limiter, so the timbre is unchanged. A default note is now
   about −12 dBFS RMS; single notes stay under the limiter except Raspy, Ring and Chant (under 1 dB), and a
   four-note chord is limited by about 6 dB. Saved patches keep their `level` trim and play 12 dB louder.
1. **New ABI adapter.**
   - The ID is `guttr` (was `essentials.guttur`).
   - Parameter names are capitalised, with units, decimals and `legacy_index` = order (all were 0).
   - `grit_after` is now also modulatable.
   - The supported and tested rates are 44.1, 48 and 96 kHz. Other SDK rates are not validated;
     in particular, sub-audio rates would require separate filter and limiter validation.
2. **Per-voice parameters** (above). With one-channel signals the original post-grit transfer is preserved;
   polyphonic texture signals use channel-local post-grit before the shared room.
3. **A note-on reads parameters at its own frame.** The package's adapter used the values of the latest
   tick boundary.
4. **A 17th note steals the oldest record.** The package refused a note-on when all 16 records were held.
   Keys outside 0–127 are clamped (the package refused them).
5. **Choke stops the note.** It fades over one tick; the package's adapter treated choke as a note-off.
6. **Steal fades always complete.**
   - The package cut a throat stolen between ticks at that tick's end, with no fade. Now the fade runs
     over the whole next tick.
   - A fading throat holds its coefficient ramps. The package kept extrapolating the previous tick's ramps.
   - The silence check no longer resets a fading throat before hand-over, which could leave the new note
     without that throat.
7. **No orphan throats.** When the package stole a note record, the hand-over could assign that record's
   throats to note id 0 while any record was free. Such a throat sang with no owner and no release. Now
   these throats fade and the new note adopts them.
8. **Room lines are sized from the rate** (above). The early-reflection buffer is 4096 at 48 kHz (was
   8192). The output is the same, because every tap is shorter than the buffer.
9. **Idle bus** at −140 dBFS (above), including clearing low-mid guard state.
10. **Removed:** telemetry (cycle history, f0, Rd, jitter and shimmer estimates, peak and RMS, low-mid
    and limiter readouts), the preset trim, `loadPreset` and the atomic `setParam` path.
11. **Original-path optimizations:**
    - throat-major rendering inside a tick;
    - the drive's previous antiderivative value is cached instead of recomputed.

## CPU (diagnostic, not facts)
Historical initial-port measurements: x86-64 VM ("Intel(R) Xeon(R) Processor", 4 vCPU), GCC 13.3,
Release `-O3`, 2026-11-27, before the poly-grit/idle-guard corrections. Hosted and VM timings are
noisy, and the maximum varies from run to run. These numbers are not measurements of active
polyphonic post-grit routing.
- **Lab CPU probe** (T0: 2 instances, 48 kHz, 128 frames, no notes, so it measures the idle bus):
  - 0 allocations, 0 faults;
  - worst block 15.3–28.4 µs over three runs (0.6–1.1% of the 2,667 µs period), p99 about 1 µs.
- **`tests.cpp` bench** (one instance, 48 kHz, 128 frames, all 16 throats voicing, two runs). Each row
  gives median, p99 and max per block:

  | Case | Median | p99 | Max |
  |---|---|---|---|
  | 8 notes × 3 throats (budget-limited to 16) | 96.7–96.8 µs (3.6%) | 124–131 µs | 234–295 µs |
  | 16 notes × 1 throat | 98.7–115.4 µs (3.7–4.3%) | 178–193 µs | 247–262 µs |
  | 2 notes × 8 throats, rough texture (growl, rasp, creak, flutter, drive, vibrato) | 153.7–166.8 µs (5.8–6.3%) | 230–519 µs | 324–1,090 µs |

  The package's report measured 16 throats at a 196 µs median and a 2,261 µs worst block on its host
  (different machine).
- Active polyphonic post-grit cost has not been separately measured; the idle probe does not establish
  it. No Raspberry Pi or Cortex-M7 measurement has been made. T2 (callgrind and Cortex-M7 advisory) is
  owner-requested.

## Limitations
Lab-facing gaps are rows in [`LAB_REQUESTS.md`](../../LAB_REQUESTS.md) (rule 2 of AGENTS.md); none is filed in
the lab unless the owner asks. Each bullet names its row. The module has no code workaround for any of them.
- **`panel.json` needs the merged workshop Studio overlay** (`tools/studio`, applied by `wstest ui`,
  `wstest app` and `wstest shot`; [PR #54](https://github.com/kalharbi11/wirescape-test/pull/54)). The panel uses grid cells, horizontal sliders, a band and the parameter
  rail +/-, which the pinned Studio lacks. Without the overlay it does not render as designed. IDs, flags and DSP
  do not depend on it. [LR-1](../../LAB_REQUESTS.md).
- **Live readouts: done (LR-2, [0029](../../proposals/0029-m8-1a-module-readouts.md)).** The module declares the
  seven values of the package's display and writes them with the SDK helper: `throats` (active throats),
  `f0` (Hz), `rd`, `jitter` (%), `shimmer` (%), `lowmid_cut` (dB) and `limiter` (dB of reduction). f0, Rd,
  jitter and shimmer are means over the active throats (0 with none); jitter and shimmer are the effective
  percentages and read 0 while "grit after" is on. They refresh every 4th block (`kReadoutEvery`); a slot
  not written keeps its value. They do not touch the audio path. The panel does not show them yet (that is
  S-5), and `panel.json` is unchanged.
- **Presets ship as module data (A154).** The 11 texture presets are in `presets.json`; README.md "Presets"
  lists the same values. [LR-3](../../LAB_REQUESTS.md) is closed by this.
- **No per-module panel colour.** `PanelOverride` has no colour or accent key, so `panel.json` cannot give
  GUTTR its own colour. [LR-4](../../LAB_REQUESTS.md).
- **The lab CPU probe sends no notes,** so for an instrument it times only the idle path. The active cost
  above is historical; active poly-grit cost remains unmeasured. [LR-5](../../LAB_REQUESTS.md).
- **FFT scratch stays allocated.** Done (M8-2 J3, 0031): the 768 KB FFT scratch is prepare scratch and
  is no longer in the permanent allocation. [LR-6](../../LAB_REQUESTS.md) is closed.
- **Render cases send velocity 1 on channel 0 only**, and `evidence.py` requires equal left and right.
  The demos therefore sum `left` and `right` through `essentials.mixer` at 0.5 each. Distinct voice
  channels need `host.keyboard` in the patch (the third demo). The evidence checks cannot tell whether each
  note got its own value, so `tests.cpp` checks that. [LR-7](../../LAB_REQUESTS.md).
