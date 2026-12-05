<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Module engine-type coupling and inline DSP twins (F4, 0039 lane F)

- **Source commit:** `704914953cb1a97b17a642280539bda444f83e8c` (`main` at task start; task #1522, A273, SR27)
- **Date:** 2026-12-05 16:11 EST (ET)
- **Scope:** the 50 folders of `modules/` (every `*/` directory; `modules/port_state.h` is a shared file, listed in section 3). Line numbers refer to that commit.
- **How it was produced:** a script (Python 3, regular expressions over each non-comment source line, run once against the commit above) listed, per file, the lines that contain each token class of section 1. The twins of section 4 were found with `grep` for the maths idioms (`std::exp(-`, `std::tan(`, `std::sin(`, `xorshift` shifts `13/17/5`, `b0`/`z1`, `isfinite`, `flush`, `1.5707963`, `261.62`) over the same files, then each site was opened and read. Neither pass compiled or ran anything; no device, no test run, no product file changed.
- **Not scanned:** test code (`tests.cpp`, `benchmark.cpp`, `test_fixture.h`, `wide_fixture.h`, `trigger_test_support.h`, `settled_reference.h`), `demos/`, and comment lines (lines whose first non-blank characters are `//`). Block comments are not removed, so a token inside `/* */` or after code on a line counts.

## 1. Definitions used

Engine/SDK tokens are the names defined by `sdk/include/wirescape/module2.h` (`ws2_*`, `WS2_*`), `sdk/wirescape_sdk.h` (`ws::*`, `WS_*`), `sdk/signals.h`, `sdk/simd.h`, `sdk/fastmath.h`, `sdk/include/wirescape/beat_clock.h`, and `modules/port_state.h` (`PortRamp`, `ws2ports::`).

**Used at the module boundary** (codes B1-B9): the module's declaration of itself and the calls the host makes into it, plus the per-block calls that set up or tear down a process call.

| Code | Token class (regular expression, short form) |
|---|---|
| B1 | descriptor: `ws::Info`, `ws::port`, `ws::param`, `ws::readout`, `ws::data_*`, `WS_DECLARE`, `WS_DESCRIBE`, `WS_DEFINE_DATA_STRUCT`, `WS2_LINEAR/LOG/EXP`, `WS2_MODULATABLE/AUTOMATABLE/STEPPED/PER_VOICE/AUDIO_RATE_OK/HIDDEN`, `WS2_F_*` |
| B2 | `WS_REGISTER_MODULE` |
| B3 | `ws::Setup` (the `prepare` hook) |
| B4 | `ws::Writer`, `ws::Reader` (the `save_state`, `load_state` hooks, and helpers that take them) |
| B5 | the hook signature `process(ws::Block&)` |
| B6 | `ws2_event`, `ws2_config`, `ws2_memory`, `ws2_ports`, `ws2_transport`, `ws2_host`, `ws2_descriptor` |
| B7 | block-level calls: `.set_channels(`, `.mark_constant(`, `.channels(`, `.frames(`, `.sample_rate(`, `.frame_position(`, `.transport(`, `.events(`, `.events_in(`, `.emit(`, `.readouts(`, `.split(` |
| B8 | port enums: `WS2_AUDIO`, `WS2_CV_BI/UNI`, `WS2_GATE`, `WS2_PITCH`, `WS2_TRIGGER`, `WS2_ANY`, `WS2_EV_*`, `WS2_POLY/SUM/FIRST`, `WS2_EVENT`, `WS2_SIGNAL` |
| B9 | result codes: `WS2_OK/INVALID/CAPACITY/UNSUPPORTED/STATE/EXCEPTION` |

**Used inside the maths** (codes I1-I6): an engine/SDK type or accessor that appears in code that reads samples, computes, or handles events, as opposed to declaring or hooking.

| Code | Token class |
|---|---|
| I1 | reads of a `ws::Signal` / `ws::Output` that feed the maths: `.value(`, `.row(`, `.ch(` (the last takes a channel handle that is then indexed per sample) |
| I2 | `ws::Block` named anywhere other than the `process(ws::Block&)` hook line (a helper method or helper class that takes or holds the block) |
| I3 | `ws::Channel`, `ws::Signal`, `ws::Output` as a type in helper code |
| I4 | shared SDK helper types: `ws::Schmitt`, `ws::Trigger`, `ws::Random`, `ws::LinearRamp`, `ws::simd`, `ws::fastmath`, and `PortRamp` |
| I5 | `ws2_signal`, `ws2_signal_out`, `ws2_event_list`, `ws2_event_out`, `ws2_process` |
| I6 | event/transport enums: `WS2_NOTE_ON/OFF/CHOKE/EXPRESSION`, `WS2_PARAM`, `WS2_PARAM_MOD`, `WS2_TRANSPORT_EVENT`, `WS2_MIDI`, `WS2_MESSAGE`, `WS2_MSG_*`, `WS2_EX_*`, `WS2_PLAYING/RECORDING/LOOPING`, `WS2_CONSTANT`, `WS2_CONNECTED` |

A line can fall in several classes. In many modules the maths is written inside the same one-line or few-line `process` body that also calls the block accessors, so the boundary and inside lists overlap by line. A file with no token of any class is listed as such: its contents do not name an engine/SDK type.

**Inline DSP twin:** filter, oscillator, envelope, smoothing, random or conversion maths written in a module file, where the same formula (same coefficient expression or same recurrence) is also written in a second place in `modules/`, or exists in a shared file (`sdk/signals.h`, `modules/port_state.h`, `sdk/fastmath.h`). "Twin" means the formula matches by reading; it does not mean the outputs are bit-identical (state types, `float` versus `double`, clamps and ranges differ between sites and are noted where seen).

Guard G1 of `proposals/0039-preapproved-backlog-and-lanes.md` §2 is the thing being measured here, not a rule applied to these files.

## 2. Shared helpers that exist, and which modules use them (non-test code)

| Shared item | Defined at | Modules that name it |
|---|---|---|
| `ws::Schmitt` (`.5` high, `.25` low) | `sdk/signals.h:32-37` | adsr, clock_divmult, delay, groove, quantizer, random, rhythm_lanes |
| `ws::Trigger` | `sdk/signals.h:38-45` | quantizer |
| `ws::Random` (PCG32) | `sdk/signals.h:46-63` | blend, chaos_lite, random, resonator, spectral |
| `ws::LinearRamp` (5 ms sample-count ramp) | `sdk/signals.h:9-31` | none |
| `ws::fastmath::tan_small` | `sdk/fastmath.h:6` | none |
| `ws::simd::f4` | `sdk/simd.h:11` | vca |
| `PortRamp` (5 ms sample-count ramp, double) | `modules/port_state.h:12-21` | clock, ladder, mixer, noise, scale_offset |
| `BeatClock` | `sdk/include/wirescape/beat_clock.h:43` | clock_divmult, random, rhythm_lanes |
| `engine/voice/note_to_cv.h` | `engine/voice/note_to_cv.h` | host_keyboard, midi_to_cv, notes_to_cv |
| `engine/midi_release.h` | `engine/midi_release.h` | midi_in |
| `host/osc/codec.h`, `host/osc/pattern.h`, `host/osc/out_bus.h` | `host/osc/` | monitor (`dsp.h:3`), osc_in (`dsp.h:10-11`), osc_out (`config.h:3`) |

## 3. Per module

Each section: files scanned, then the boundary lists (B), the inside-the-maths lists (I), files with no token, and the token counts. `file:a-b` is a line range, `file:a,b` separate lines. Line counts are of the file as scanned.

### modules/adsr

Source files scanned: 2 (180 lines). Excluded as test code: wide_fixture.h, tests.cpp.

**Used at the module boundary**

- `dsp.h` (177 lines)
  - B1: `dsp.h:6-12,14`
  - B3: `dsp.h:21`
  - B4: `dsp.h:24,27,32,46`
  - B5: `dsp.h:118`
  - B6: `dsp.h:111,169`
  - B7: `dsp.h:21,77,79,83,94-96,100-101,104,112-115,121-122,124-126,137-138,141,149,156,158-159,163,170-171,173`
  - B8: `dsp.h:7-8`
  - B9: `dsp.h:35,42,44,49-52,61,63,69`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (177 lines)
  - I1: `dsp.h:76-77,79,83,96,99-101,103-104,114-115,122-123,126,131-132,136-138,140-141,149,151,155-156,158-159,163`
  - I2: `dsp.h:75,82,93`
  - I4: `dsp.h:16`
  - I6: `dsp.h:114-115,172-173`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 7, `ws::param` 7, `WS2_INVALID` 5, `WS2_NOTE_CHOKE` 4, `ws::Block` 4, `ws::port` 3, `WS2_AUTOMATABLE` 2, `WS2_CAPACITY` 2, `WS2_NOTE_OFF` 2, `WS2_NOTE_ON` 2, `WS2_OK` 2, `ws2_event` 2, `ws::Reader` 2, `ws::Writer` 2, `WS2_AUDIO_RATE_OK` 1, `WS2_CV_UNI` 1, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_GATE` 1, `WS2_MODULATABLE` 1, `WS2_PER_VOICE` 1, `WS2_POLY` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Schmitt` 1, `ws::Setup` 1

### modules/blend

Source files scanned: 2 (183 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (180 lines)
  - B1: `dsp.h:12,16-19,21-26`
  - B3: `dsp.h:28`
  - B4: `dsp.h:65,87`
  - B5: `dsp.h:45`
  - B7: `dsp.h:29,47,54,57,62`
  - B8: `dsp.h:17-19`
  - B9: `dsp.h:84-85,89-90,93,100,111`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (180 lines)
  - I1: `dsp.h:48-49,123-124,132-133,160`
  - I2: `dsp.h:122,131`
  - I3: `dsp.h:49`
  - I4: `dsp.h:66,177`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::param` 6, `ws::port` 4, `WS2_AUDIO` 3, `WS2_INVALID` 3, `WS2_LINEAR` 3, `WS2_LOG` 3, `ws::Block` 3, `WS2_AUTOMATABLE` 2, `WS2_MODULATABLE` 2, `WS2_OK` 2, `WS2_SUM` 2, `ws::Random` 2, `WS2_CAPACITY` 1, `WS2_FIRST` 1, `WS2_STEPPED` 1, `WS2_TRIGGER` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Channel` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/chaos_lite

Source files scanned: 5 (383 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (282 lines)
  - B1: `dsp.h:9,11-12,14-16,18-30,32-35,37-45,47`
  - B3: `dsp.h:73`
  - B4: `dsp.h:207,224`
  - B5: `dsp.h:136`
  - B6: `dsp.h:67-68`
  - B7: `dsp.h:74,137-138,140,142`
  - B8: `dsp.h:11-12,14-15`
  - B9: `dsp.h:208,211-213,217,219-220,222,226-227,232,234-236,241,244,249,279`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `drift.h` (31 lines)
  - I4: `drift.h:10`
- `dsp.h` (282 lines)
  - I1: `dsp.h:140,143-145,179,201`
  - I4: `dsp.h:53`

**Files with no engine/SDK token:** `comb_body.h` (38 lines), `coupler.h` (29 lines)

**Names (occurrences):** `WS2_LINEAR` 27, `ws::param` 27, `WS2_AUTOMATABLE` 23, `WS2_MODULATABLE` 23, `WS2_INVALID` 8, `WS2_CAPACITY` 7, `ws::port` 6, `WS2_POLY` 4, `WS2_AUDIO` 2, `WS2_LARGE` 2, `WS2_OK` 2, `ws2_memory` 2, `ws::Random` 2, `WS2_CV_BI` 1, `WS2_CV_UNI` 1, `WS2_GATE` 1, `WS2_PITCH` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/chord

Source files scanned: 2 (227 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (224 lines)
  - B1: `dsp.h:19-22,24-31`
  - B3: `dsp.h:53`
  - B4: `dsp.h:210-211`
  - B5: `dsp.h:194`
  - B6: `dsp.h:47,91,113,124,133,171`
  - B7: `dsp.h:109,120,167,182,189,195,197`
  - B8: `dsp.h:20-21`
  - B9: `dsp.h:210,213-214,216`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (224 lines)
  - I1: `dsp.h:141-142`
  - I2: `dsp.h:104,113,133,171`
  - I6: `dsp.h:98,115,166,172,174,177,204,206`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 8, `ws::param` 8, `ws2_event` 7, `ws::Block` 5, `WS2_NOTE_ON` 4, `WS2_EVENT` 2, `WS2_EV_NOTES` 2, `WS2_NOTE_OFF` 2, `WS2_OK` 2, `WS2_POLY` 2, `ws::port` 2, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_INVALID` 1, `WS2_MODULATABLE` 1, `WS2_NOTE_CHOKE` 1, `WS2_NOTE_EXPRESSION` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/clock

Source files scanned: 2 (24 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (21 lines)
  - B1: `dsp.h:6-8`
  - B3: `dsp.h:10`
  - B4: `dsp.h:18-19`
  - B5: `dsp.h:12`
  - B6: `dsp.h:17`
  - B7: `dsp.h:10,12,15,17`
  - B8: `dsp.h:7`
  - B9: `dsp.h:18-19`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (21 lines)
  - I1: `dsp.h:14-15,17`
  - I2: `dsp.h:17`
  - I4: `dsp.h:9`
  - I6: `dsp.h:17`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 5, `ws::param` 5, `WS2_CAPACITY` 3, `WS2_INVALID` 3, `WS2_GATE` 2, `WS2_OK` 2, `ws::Block` 2, `ws::port` 2, `PortRamp` 1, `WS2_AUTOMATABLE` 1, `WS2_PLAYING` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_transport` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/clock_divmult

Source files scanned: 2 (261 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (258 lines)
  - B1: `dsp.h:16,20-21,23-24,27,29-33`
  - B3: `dsp.h:60`
  - B4: `dsp.h:191-192,198-200,211`
  - B5: `dsp.h:111`
  - B6: `dsp.h:116`
  - B7: `dsp.h:61,113-114,116,118`
  - B8: `dsp.h:20-21,23-24`
  - B9: `dsp.h:209,213-214,222,224,231,233,238,251`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (258 lines)
  - I1: `dsp.h:119-121,124,184`
  - I4: `dsp.h:51,66,248`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_INVALID` 6, `ws::port` 6, `WS2_GATE` 5, `WS2_LINEAR` 5, `ws::param` 5, `ws::Reader` 3, `ws::Schmitt` 3, `ws::Writer` 3, `WS2_AUTOMATABLE` 2, `WS2_FIRST` 2, `WS2_MODULATABLE` 2, `WS2_OK` 2, `WS2_CAPACITY` 1, `WS2_STEPPED` 1, `WS2_TRIGGER` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_transport` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/compressor

Source files scanned: 2 (123 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (120 lines)
  - B1: `dsp.h:12,15-21,23-29`
  - B3: `dsp.h:31`
  - B5: `dsp.h:42`
  - B7: `dsp.h:32,43,45-50`
  - B8: `dsp.h:16-21`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (120 lines)
  - I1: `dsp.h:51,55,60,67,69-71`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::param` 7, `ws::port` 6, `WS2_AUDIO` 5, `WS2_LINEAR` 4, `WS2_LOG` 3, `WS2_POLY` 3, `WS2_SUM` 3, `WS2_AUTOMATABLE` 1, `WS2_CV_UNI` 1, `WS2_MODULATABLE` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/cv_to_notes

Source files scanned: 2 (146 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (143 lines)
  - B1: `dsp.h:17,19-21,23,25`
  - B3: `dsp.h:38`
  - B4: `dsp.h:130-131`
  - B5: `dsp.h:95`
  - B6: `dsp.h:53-54,125`
  - B7: `dsp.h:72,96,99-100,116`
  - B8: `dsp.h:19-21,23`
  - B9: `dsp.h:130,133-134,136`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (143 lines)
  - I1: `dsp.h:103,106,111,115`
  - I2: `dsp.h:66,80`
  - I6: `dsp.h:72,116,126`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 4, `ws2_event` 3, `ws::Block` 3, `WS2_OK` 2, `WS2_POLY` 2, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_CV_UNI` 1, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_GATE` 1, `WS2_INVALID` 1, `WS2_LINEAR` 1, `WS2_MODULATABLE` 1, `WS2_NOTE_CHOKE` 1, `WS2_NOTE_OFF` 1, `WS2_NOTE_ON` 1, `WS2_PITCH` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::param` 1

### modules/delay

Source files scanned: 2 (589 lines). Excluded as test code: settled_reference.h, tests.cpp.

**Used at the module boundary**

- `dsp.h` (586 lines)
  - B1: `dsp.h:20-26,28-33`
  - B3: `dsp.h:70`
  - B4: `dsp.h:107-121,155`
  - B5: `dsp.h:414`
  - B6: `dsp.h:63-64`
  - B7: `dsp.h:71,210,356,391,394,403-404,419,427-428,439,481-482,501,505,583`
  - B8: `dsp.h:21-25`
  - B9: `dsp.h:122,151-153,157-159,162,191,196,199-200,205`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (586 lines)
  - I1: `dsp.h:210,359,361,365,373,396,405,430,441-442,444,457-458,460,469,484,497,499,501,507-508,511,525,551,553,573`
  - I2: `dsp.h:355,371,390,409,479`
  - I3: `dsp.h:208,386-388,393,396`
  - I4: `dsp.h:57`
  - I5: `dsp.h:381,383,399,406`
  - I6: `dsp.h:400`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::Reader` 8, `ws::Writer` 8, `WS_DELAY_NOINLINE` 7, `ws::Block` 6, `ws::Signal` 6, `ws::param` 6, `WS2_AUTOMATABLE` 5, `WS2_INVALID` 5, `WS2_LINEAR` 5, `WS2_MODULATABLE` 5, `ws::port` 5, `WS2_AUDIO` 4, `WS2_CAPACITY` 4, `WS2_OK` 3, `WS2_POLY` 2, `WS2_SUM` 2, `ws2_memory` 2, `ws2_signal` 2, `ws2_signal_out` 2, `ws::Output` 2, `WS2_CONNECTED` 1, `WS2_CONSTANT` 1, `WS2_FIRST` 1, `WS2_LARGE` 1, `WS2_LOG` 1, `WS2_STEPPED` 1, `WS2_TRIGGER` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Channel` 1, `ws::Info` 1, `ws::Schmitt` 1, `ws::Setup` 1

### modules/envelope_follower

Source files scanned: 2 (132 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (129 lines)
  - B1: `dsp.h:14,17-20,22-26`
  - B3: `dsp.h:28`
  - B5: `dsp.h:47`
  - B7: `dsp.h:29,49-50,52-53,57`
  - B8: `dsp.h:18-20`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (129 lines)
  - I1: `dsp.h:54-55,60-64,71`
  - I3: `dsp.h:56`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::param` 5, `WS2_LINEAR` 3, `ws::port` 3, `WS2_AUTOMATABLE` 2, `WS2_LOG` 2, `WS2_MODULATABLE` 2, `WS2_POLY` 2, `WS2_AUDIO` 1, `WS2_CV_UNI` 1, `WS2_GATE` 1, `WS2_STEPPED` 1, `WS2_SUM` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1, `ws::Signal` 1

### modules/eq

Source files scanned: 2 (220 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (217 lines)
  - B1: `dsp.h:14,17-21,23-30`
  - B3: `dsp.h:32`
  - B5: `dsp.h:49`
  - B7: `dsp.h:33,51-54,59-61,64`
  - B8: `dsp.h:18-21`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (217 lines)
  - I1: `dsp.h:56-57,59-61,67,85-86,109`
  - I2: `dsp.h:105`
  - I3: `dsp.h:115`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::param` 8, `WS2_AUDIO` 4, `WS2_LINEAR` 4, `WS2_LOG` 4, `ws::port` 4, `WS2_POLY` 2, `WS2_SUM` 2, `ws::Block` 2, `WS2_AUTOMATABLE` 1, `WS2_MODULATABLE` 1, `WS_REGISTER_MODULE` 1, `ws::Channel` 1, `ws::Info` 1, `ws::Setup` 1

### modules/function_envelope

Source files scanned: 2 (55 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (52 lines)
  - B1: `dsp.h:8-10,12-14`
  - B3: `dsp.h:21`
  - B4: `dsp.h:44,46`
  - B5: `dsp.h:26`
  - B7: `dsp.h:21,26`
  - B8: `dsp.h:9`
  - B9: `dsp.h:44-46,48-50`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (52 lines)
  - I1: `dsp.h:26,29,32-33,42`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 6, `ws::param` 6, `WS2_CAPACITY` 5, `WS2_INVALID` 5, `WS2_OK` 2, `ws::port` 2, `WS2_AUTOMATABLE` 1, `WS2_CV_UNI` 1, `WS2_GATE` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/gate

Source files scanned: 2 (122 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (119 lines)
  - B1: `dsp.h:12,15-21,23-27`
  - B3: `dsp.h:29`
  - B5: `dsp.h:45`
  - B7: `dsp.h:30,54`
  - B8: `dsp.h:16-21`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (119 lines)
  - I1: `dsp.h:56-57,62-64,67-68,71-72,81,101-103`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 6, `WS2_AUDIO` 5, `ws::param` 5, `WS2_LINEAR` 3, `WS2_POLY` 3, `WS2_SUM` 3, `WS2_LOG` 2, `WS2_AUTOMATABLE` 1, `WS2_GATE` 1, `WS2_MODULATABLE` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/gate_delay

Source files scanned: 2 (268 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (265 lines)
  - B1: `dsp.h:15,17-19,21-24,26-31`
  - B3: `dsp.h:64`
  - B4: `dsp.h:255-256`
  - B5: `dsp.h:184`
  - B6: `dsp.h:57-58`
  - B7: `dsp.h:65,186,188-189,196`
  - B8: `dsp.h:17-19,21-23`
  - B9: `dsp.h:255,258-259,261`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (265 lines)
  - I1: `dsp.h:143-146,168-169,191,203,205-207,213-215,222,228,233,235-236,248-250`
  - I2: `dsp.h:142,162`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 6, `ws::param` 6, `ws::port` 6, `WS2_POLY` 5, `WS2_AUTOMATABLE` 4, `WS2_CV_BI` 3, `ws::Block` 3, `WS2_OK` 2, `WS2_PITCH` 2, `ws2_memory` 2, `WS2_CAPACITY` 1, `WS2_FIRST` 1, `WS2_INVALID` 1, `WS2_LARGE` 1, `WS2_MODULATABLE` 1, `WS2_STEPPED` 1, `WS2_TRIGGER` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/groove

Source files scanned: 4 (917 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `data.h` (92 lines)
  - B1: `data.h:20-29,31,35-41`
- `dsp.h` (689 lines)
  - B1: `dsp.h:17-18,20-22,25-42,45-54`
  - B3: `dsp.h:104`
  - B4: `dsp.h:154,160`
  - B5: `dsp.h:421`
  - B6: `dsp.h:250,489,504`
  - B7: `dsp.h:106,259,473,477,479,481-482,489,493-494,520,577,682`
  - B8: `dsp.h:20-22,25-42`
  - B9: `dsp.h:155,157-158,162,168,170,174,179`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (689 lines)
  - I1: `dsp.h:509-511,513,517-518`
  - I2: `dsp.h:249,275,287,297,302,308,356,374,406,503`
  - I3: `dsp.h:365,509-512`
  - I4: `dsp.h:86`
  - I6: `dsp.h:281,342,490`

**Files with no engine/SDK token:** `config.h` (133 lines)

**Names (occurrences):** `ws::port` 21, `ws::data_field` 18, `ws::data_range` 14, `ws::Block` 11, `WS2_AUTOMATABLE` 10, `WS2_CV_BI` 10, `WS2_LINEAR` 10, `WS2_MODULATABLE` 10, `WS2_STEPPED` 10, `ws::param` 10, `ws::Channel` 8, `WS2_F_U8` 5, `WS2_GATE` 5, `WS2_F_U32` 4, `WS2_FIRST` 3, `WS2_F_F32` 3, `WS2_INVALID` 3, `WS2_OK` 3, `WS2_CAPACITY` 2, `WS2_EVENT` 2, `WS2_EV_NOTES` 2, `WS2_F_ENUM` 2, `WS2_F_I32` 2, `WS2_F_RECORD` 2, `WS2_PITCH` 2, `WS2_POLY` 2, `WS2_TRIGGER` 2, `ws2_transport` 2, `ws::data_options` 2, `ws::data_record` 2, `WS2_NOTE_OFF` 1, `WS2_NOTE_ON` 1, `WS2_PLAYING` 1, `WS_REGISTER_MODULE` 1, `ws2_data_slot` 1, `ws2_event` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Schmitt` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::data_slot` 1

### modules/guttr

Source files scanned: 8 (1583 lines). Excluded as test code: benchmark.cpp, tests.cpp.

**Used at the module boundary**

- `dsp.h` (235 lines)
  - B1: `dsp.h:21-25,36-39,42-48`
  - B3: `dsp.h:65`
  - B5: `dsp.h:128`
  - B6: `dsp.h:59,61,97,166`
  - B7: `dsp.h:66,74,85,102,130-131,136-137,142,149-153,167-168,175`
  - B8: `dsp.h:37-39`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (235 lines)
  - I1: `dsp.h:88,132`
  - I2: `dsp.h:82,97,174`
  - I3: `dsp.h:84`
  - I6: `dsp.h:101,109,118`

**Files with no engine/SDK token:** `guttr/common.h` (82 lines), `guttr/engine.h` (685 lines), `guttr/params.h` (65 lines), `guttr/room.h` (133 lines), `guttr/singer.h` (159 lines), `guttr/tables.h` (221 lines)

**Names (occurrences):** `ws::readout` 7, `WS2_AUTOMATABLE` 4, `ws::Block` 4, `WS2_MODULATABLE` 3, `WS2_POLY` 3, `ws2_param` 3, `ws::port` 3, `WS2_AUDIO` 2, `WS2_STEPPED` 2, `ws2_event` 2, `ws2_memory` 2, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_LARGE` 1, `WS2_LINEAR` 1, `WS2_MAX_PARAMS` 1, `WS2_NOTE_CHOKE` 1, `WS2_NOTE_OFF` 1, `WS2_NOTE_ON` 1, `WS2_PER_VOICE` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Info` 1, `ws::Setup` 1, `ws::Signal` 1, `ws::param` 1

### modules/host_keyboard

Source files scanned: 2 (161 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (158 lines)
  - B1: `dsp.h:7,9-11,13-15`
  - B3: `dsp.h:22`
  - B4: `dsp.h:24,35`
  - B5: `dsp.h:102`
  - B6: `dsp.h:19,81,104,152`
  - B7: `dsp.h:22,103,110,115,117,125,130,140-141,153`
  - B8: `dsp.h:9-11`
  - B9: `dsp.h:29,32-33,38-39,43,53,55,62`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (158 lines)
  - I1: `dsp.h:98-99,145-147`
  - I2: `dsp.h:96`
  - I6: `dsp.h:114`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_INVALID` 5, `ws2_event` 4, `ws::port` 4, `WS2_AUTOMATABLE` 3, `WS2_LINEAR` 3, `WS2_OK` 3, `WS2_STEPPED` 3, `ws::param` 3, `ws::Block` 2, `WS2_CAPACITY` 1, `WS2_CV_UNI` 1, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_GATE` 1, `WS2_MODULATABLE` 1, `WS2_NOTE_ON` 1, `WS2_PITCH` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_port` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/ladder

Source files scanned: 2 (61 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (58 lines)
  - B1: `dsp.h:6-8`
  - B3: `dsp.h:10`
  - B4: `dsp.h:55-56`
  - B5: `dsp.h:12`
  - B7: `dsp.h:10,13-14,16`
  - B8: `dsp.h:7`
  - B9: `dsp.h:55-56`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (58 lines)
  - I1: `dsp.h:17-18,51`
  - I4: `dsp.h:9`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CAPACITY` 3, `WS2_INVALID` 3, `WS2_LINEAR` 3, `ws::param` 3, `WS2_AUDIO` 2, `WS2_OK` 2, `ws::port` 2, `PortRamp` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/lfo

Source files scanned: 2 (48 lines). Excluded as test code: none.

**Used at the module boundary**

- `dsp.h` (45 lines)
  - B1: `dsp.h:6,8-10,12-16`
  - B3: `dsp.h:18`
  - B5: `dsp.h:19`
  - B7: `dsp.h:21-24,32-34,40`
  - B8: `dsp.h:8-9`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (45 lines)
  - I1: `dsp.h:25-31`
  - I6: `dsp.h:34`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::param` 5, `WS2_LINEAR` 4, `WS2_AUTOMATABLE` 2, `WS2_MODULATABLE` 2, `ws::port` 2, `WS2_AUDIO_RATE_OK` 1, `WS2_CV_BI` 1, `WS2_CV_UNI` 1, `WS2_LOG` 1, `WS2_PER_VOICE` 1, `WS2_PLAYING` 1, `WS2_STEPPED` 1, `WS_REGISTER_MODULE` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/limiter

Source files scanned: 2 (173 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (170 lines)
  - B1: `dsp.h:12,15-20,22-24`
  - B3: `dsp.h:35`
  - B5: `dsp.h:72`
  - B7: `dsp.h:36,80`
  - B8: `dsp.h:16-20`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (170 lines)
  - I1: `dsp.h:81-82,85-87,145-147`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 5, `WS2_AUDIO` 4, `WS2_POLY` 3, `ws::param` 3, `WS2_LINEAR` 2, `WS2_SUM` 2, `WS2_AUTOMATABLE` 1, `WS2_CV_UNI` 1, `WS2_LOG` 1, `WS2_MODULATABLE` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/macro

Source files scanned: 2 (67 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (64 lines)
  - B1: `dsp.h:17-18,21-23,27,30-33,35,37-45`
  - B3: `dsp.h:47`
  - B5: `dsp.h:49`
  - B7: `dsp.h:52,57-58`
  - B8: `dsp.h:30-33`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (64 lines)
  - I1: `dsp.h:53-54`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CV_UNI` 8, `WS2_LINEAR` 8, `ws::param` 8, `ws::port` 8, `WS_MACRO_LABEL_FIELDS` 3, `WS_MACRO_ROW_FIELDS` 3, `WS2_F_TEXT` 2, `WS_DEFINE_DATA_STRUCT` 2, `ws::DataFieldRules` 2, `WS2_AUDIO_RATE_OK` 1, `WS2_AUTOMATABLE` 1, `WS2_F_RECORD` 1, `WS2_MODULATABLE` 1, `WS_REGISTER_MODULE` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1, `ws::data_record` 1, `ws::data_slot` 1

### modules/macro_oscillator

Source files scanned: 3 (333 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (242 lines)
  - B1: `dsp.h:15-26,28-37`
  - B3: `dsp.h:65`
  - B4: `dsp.h:233-234`
  - B5: `dsp.h:152`
  - B6: `dsp.h:52-53`
  - B7: `dsp.h:66,153,155-156,160,165,185`
  - B8: `dsp.h:16-25`
  - B9: `dsp.h:233,236-237,239`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (242 lines)
  - I1: `dsp.h:122,133-138,141-142,145,160,180-181,186-187,190,201-206,211-212,217`
  - I2: `dsp.h:121`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 11, `WS2_LINEAR` 10, `ws::param` 10, `WS2_CV_BI` 5, `WS2_LARGE` 5, `WS2_AUDIO` 2, `WS2_AUTOMATABLE` 2, `WS2_GATE` 2, `WS2_OK` 2, `ws2_memory` 2, `ws::Block` 2, `WS2_CAPACITY` 1, `WS2_CV_UNI` 1, `WS2_FAST` 1, `WS2_INVALID` 1, `WS2_MODULATABLE` 1, `WS2_PER_VOICE` 1, `WS2_PITCH` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/midi_cc_to_cv

Source files scanned: 4 (243 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (131 lines)
  - B1: `dsp.h:12-17,19-21,24-27,32-33,35-37,39`
  - B3: `dsp.h:59`
  - B4: `dsp.h:128-129`
  - B5: `dsp.h:111`
  - B6: `dsp.h:87,126`
  - B7: `dsp.h:62,116-117`
  - B8: `dsp.h:36-37`
  - B9: `dsp.h:128-129`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (131 lines)
  - I1: `dsp.h:124`
  - I6: `dsp.h:88,92`

**Files with no engine/SDK token:** `config.h` (69 lines), `data_validation.h` (40 lines)

**Names (occurrences):** `ws::port` 9, `WS2_CV_BI` 8, `ws::data_range` 6, `WS_CC_ROW_FIELDS` 4, `WS2_F_F32` 3, `WS_DECLARE` 3, `WS_DESCRIBE` 3, `WS2_F_U8` 2, `WS2_OK` 2, `ws2_event` 2, `ws::data_field` 2, `WS2_CAPACITY` 1, `WS2_EVENT` 1, `WS2_EV_MIDI` 1, `WS2_F_BOOL` 1, `WS2_F_RECORD` 1, `WS2_INVALID` 1, `WS2_MIDI` 1, `WS2_NOTE_CHOKE` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::data_record` 1, `ws::data_slot` 1, `ws::rows` 1

### modules/midi_in

Source files scanned: 2 (56 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (53 lines)
  - B1: `dsp.h:7,9-10`
  - B3: `dsp.h:13`
  - B4: `dsp.h:50-51`
  - B5: `dsp.h:15`
  - B6: `dsp.h:12,17,21,29`
  - B7: `dsp.h:16-17,19,22,35`
  - B8: `dsp.h:9`
  - B9: `dsp.h:50-51`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (53 lines)
  - I1: `dsp.h:27`
  - I6: `dsp.h:17,22,29,37-38`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_NOTE_CHOKE` 4, `ws2_event` 4, `WS2_MIDI` 2, `WS2_OK` 2, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_EVENT` 1, `WS2_EV_MIDI` 1, `WS2_INVALID` 1, `WS2_LINEAR` 1, `WS2_POLY` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::param` 1, `ws::port` 1

### modules/midi_to_cv

Source files scanned: 2 (385 lines). Excluded as test code: trigger_test_support.h, tests.cpp.

**Used at the module boundary**

- `dsp.h` (382 lines)
  - B1: `dsp.h:7-19,21-29`
  - B3: `dsp.h:40`
  - B4: `dsp.h:379-380`
  - B5: `dsp.h:203`
  - B6: `dsp.h:34,60,71,128,161,213,225,297,330`
  - B7: `dsp.h:61,65-67,69,72,99,106,205,207-209,214,218-221,223,226,253-254,256-257,266`
  - B8: `dsp.h:8-18`
  - B9: `dsp.h:379-380`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (382 lines)
  - I1: `dsp.h:74-77,95,104-105,117,210,228-231,249,259,264-265,277,287`
  - I2: `dsp.h:59`
  - I6: `dsp.h:63,71,129,135,157,159,163,167,193-194,216,225,298,304,326,328,332,335,343,369-370`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 11, `WS2_NOTE_ON` 10, `WS2_LINEAR` 9, `ws2_event` 9, `ws::param` 9, `WS2_NOTE_CHOKE` 6, `WS2_CV_UNI` 4, `WS2_NOTE_OFF` 4, `WS2_MODULATABLE` 3, `WS2_EVENT` 2, `WS2_EX_PRESSURE` 2, `WS2_GATE` 2, `WS2_MIDI` 2, `WS2_NOTE_EXPRESSION` 2, `WS2_OK` 2, `WS2_PITCH` 2, `WS2_POLY` 2, `ws::Block` 2, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_CV_BI` 1, `WS2_EV_MIDI` 1, `WS2_EV_NOTES` 1, `WS2_INVALID` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/mix_filter

Source files scanned: 2 (184 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (181 lines)
  - B1: `dsp.h:15,18-22,24-26`
  - B3: `dsp.h:28`
  - B5: `dsp.h:43`
  - B7: `dsp.h:29,45-48,52`
  - B8: `dsp.h:19-22`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (181 lines)
  - I1: `dsp.h:49,54,59,71,80-81`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUDIO` 4, `ws::port` 4, `ws::param` 3, `WS2_AUTOMATABLE` 2, `WS2_LOG` 2, `WS2_MODULATABLE` 2, `WS2_POLY` 2, `WS2_SUM` 2, `WS2_LINEAR` 1, `WS2_STEPPED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/mixer

Source files scanned: 2 (20 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (17 lines)
  - B1: `dsp.h:6-9`
  - B3: `dsp.h:11`
  - B4: `dsp.h:14-15`
  - B5: `dsp.h:13`
  - B7: `dsp.h:11,13`
  - B8: `dsp.h:7-8`
  - B9: `dsp.h:14-15`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (17 lines)
  - I1: `dsp.h:13`
  - I4: `dsp.h:10`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUDIO` 3, `ws::port` 3, `WS2_CAPACITY` 2, `WS2_INVALID` 2, `WS2_LINEAR` 2, `WS2_OK` 2, `ws::param` 2, `PortRamp` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/monitor

Source files scanned: 3 (184 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (135 lines)
  - B1: `dsp.h:9-11`
  - B3: `dsp.h:25`
  - B4: `dsp.h:126-127`
  - B5: `dsp.h:77`
  - B6: `dsp.h:24`
  - B7: `dsp.h:38,78,88,90,108-109,112,114,116`
  - B8: `dsp.h:10-11`
  - B9: `dsp.h:126,129-130,132`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (135 lines)
  - I1: `dsp.h:120`
  - I6: `dsp.h:82,86,94,97`

**Files with no engine/SDK token:** `tap.h` (46 lines)

**Names (occurrences):** `ws::port` 3, `WS2_ANY` 2, `WS2_MESSAGE` 2, `WS2_MIDI` 2, `WS2_OK` 2, `ws2_memory` 2, `WS2_CAPACITY` 1, `WS2_EVENT` 1, `WS2_EV_MESSAGE` 1, `WS2_INVALID` 1, `WS2_LARGE` 1, `WS2_MSG_OSC` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws2_param` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/noise

Source files scanned: 2 (20 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (17 lines)
  - B1: `dsp.h:6-8`
  - B3: `dsp.h:11`
  - B4: `dsp.h:14-15`
  - B5: `dsp.h:13`
  - B7: `dsp.h:11,13`
  - B8: `dsp.h:7`
  - B9: `dsp.h:14-15`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (17 lines)
  - I1: `dsp.h:13`
  - I4: `dsp.h:9`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CAPACITY` 2, `WS2_INVALID` 2, `WS2_OK` 2, `PortRamp` 1, `WS2_AUDIO` 1, `WS2_LINEAR` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::param` 1, `ws::port` 1

### modules/notes_to_cv

Source files scanned: 2 (194 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (191 lines)
  - B1: `dsp.h:15-19,21`
  - B3: `dsp.h:29`
  - B4: `dsp.h:181-182`
  - B5: `dsp.h:91`
  - B6: `dsp.h:44,46,82,87,108,110,165,170`
  - B7: `dsp.h:60-61,68,93,95-97,123,126,128-129,131,139`
  - B8: `dsp.h:16-19`
  - B9: `dsp.h:181,184-185,187`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (191 lines)
  - I1: `dsp.h:38,67,98,102,133,138,156`
  - I2: `dsp.h:36`
  - I6: `dsp.h:83-84,166-167,172`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws2_event` 8, `ws::port` 5, `WS2_NOTE_ON` 4, `WS2_GATE` 2, `WS2_NOTE_CHOKE` 2, `WS2_NOTE_EXPRESSION` 2, `WS2_NOTE_OFF` 2, `WS2_OK` 2, `ws::Block` 2, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_CV_UNI` 1, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_INVALID` 1, `WS2_LINEAR` 1, `WS2_PITCH` 1, `WS2_POLY` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::param` 1

### modules/osc_in

Source files scanned: 4 (374 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (283 lines)
  - B1: `dsp.h:22-32,34-36,39-42,47-48,50,53-61,63`
  - B3: `dsp.h:85`
  - B4: `dsp.h:270-271`
  - B5: `dsp.h:164`
  - B6: `dsp.h:161,222`
  - B7: `dsp.h:92,171,182,193-194,196,198,206,241,258,265`
  - B8: `dsp.h:53-61`
  - B9: `dsp.h:270,273-274,276`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (283 lines)
  - I1: `dsp.h:218`
  - I6: `dsp.h:162,261`

**Files with no engine/SDK token:** `config.h` (45 lines), `data_validation.h` (43 lines)

**Names (occurrences):** `ws::data_range` 9, `ws::port` 9, `WS2_CV_BI` 8, `WS2_F_F32` 6, `WS_OSC_IN_ROW_FIELDS` 4, `WS_DECLARE` 3, `WS_DESCRIBE` 3, `WS2_F_ENUM` 2, `WS2_MESSAGE` 2, `WS2_MSG_OSC` 2, `WS2_OK` 2, `ws2_event` 2, `ws::data_field` 2, `ws::data_options` 2, `WS2_CAPACITY` 1, `WS2_EVENT` 1, `WS2_EV_MESSAGE` 1, `WS2_F_BOOL` 1, `WS2_F_RECORD` 1, `WS2_F_TEXT` 1, `WS2_F_U32` 1, `WS2_INVALID` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::data_record` 1, `ws::data_slot` 1, `ws::rows` 1

### modules/osc_out

Source files scanned: 4 (255 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (153 lines)
  - B1: `dsp.h:12-15,17-19,22-25,29-31,33-35,38-41,45-54,58`
  - B3: `dsp.h:67`
  - B4: `dsp.h:144-145`
  - B5: `dsp.h:82`
  - B7: `dsp.h:83,124`
  - B8: `dsp.h:46-54`
  - B9: `dsp.h:144,147-148,150`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (153 lines)
  - I1: `dsp.h:103`
  - I6: `dsp.h:125,134`

**Files with no engine/SDK token:** `config.h` (52 lines), `data_validation.h` (47 lines)

**Names (occurrences):** `ws::port` 9, `WS2_CV_BI` 8, `WS2_FIRST` 8, `WS_DECLARE` 6, `WS_DESCRIBE` 6, `ws::data_range` 5, `WS_OSC_OUT_FIELDS` 4, `WS_OSC_OUT_ROW_FIELDS` 4, `WS2_F_BOOL` 2, `WS2_F_TEXT` 2, `WS2_NOTE_ON` 2, `WS2_OK` 2, `ws::data_field` 2, `WS2_CAPACITY` 1, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_F_ENUM` 1, `WS2_F_F32` 1, `WS2_F_RECORD` 1, `WS2_INVALID` 1, `WS2_NOTE_CHOKE` 1, `WS2_NOTE_OFF` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws2_port` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::data_options` 1, `ws::data_record` 1, `ws::data_slot` 1

### modules/output

Source files scanned: 2 (19 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (16 lines)
  - B1: `dsp.h:6-8`
  - B3: `dsp.h:10`
  - B4: `dsp.h:13-14`
  - B5: `dsp.h:12`
  - B7: `dsp.h:12`
  - B8: `dsp.h:7-8`
  - B9: `dsp.h:13-14`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (16 lines)
  - I1: `dsp.h:12`
  - I3: `dsp.h:12`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUDIO` 2, `WS2_OK` 2, `ws::port` 2, `WS2_CAPACITY` 1, `WS2_INVALID` 1, `WS2_SUM` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws::Block` 1, `ws::Channel` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/poly_merge

Source files scanned: 2 (56 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (53 lines)
  - B1: `dsp.h:12,14-22`
  - B3: `dsp.h:26`
  - B5: `dsp.h:29`
  - B7: `dsp.h:40-41,47`
  - B8: `dsp.h:14-22`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (53 lines)
  - I1: `dsp.h:44-45`
  - I3: `dsp.h:33,43-44`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CV_BI` 9, `ws::port` 9, `WS2_FIRST` 8, `ws::Channel` 2, `ws::Signal` 2, `WS2_POLY` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/poly_split

Source files scanned: 2 (45 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (42 lines)
  - B1: `dsp.h:9-10,12-19`
  - B3: `dsp.h:22`
  - B5: `dsp.h:25`
  - B7: `dsp.h:27,30,33,35`
  - B8: `dsp.h:10,12-19`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (42 lines)
  - I1: `dsp.h:32,34`
  - I3: `dsp.h:32`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CV_BI` 9, `ws::port` 9, `WS2_FIRST` 8, `WS2_POLY` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws::Block` 1, `ws::Channel` 1, `ws::Info` 1, `ws::Setup` 1

### modules/quad_vca

Source files scanned: 2 (175 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (172 lines)
  - B1: `dsp.h:11-24,26-34`
  - B3: `dsp.h:36`
  - B5: `dsp.h:56`
  - B7: `dsp.h:37,57,69-70,72`
  - B8: `dsp.h:12-19,22-24`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (172 lines)
  - I1: `dsp.h:66,79-81,83,95,98,106,115,117,121,126`
  - I3: `dsp.h:74-75,79-80`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 13, `WS2_AUDIO` 9, `WS2_LINEAR` 9, `ws::param` 9, `WS2_CV_UNI` 4, `WS2_POLY` 4, `ws::Channel` 4, `WS2_AUTOMATABLE` 3, `WS2_MODULATABLE` 3, `WS2_AUDIO_RATE_OK` 1, `WS2_PER_VOICE` 1, `WS2_STEPPED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/quantizer

Source files scanned: 2 (242 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (239 lines)
  - B1: `dsp.h:13,17-21`
  - B3: `dsp.h:74`
  - B5: `dsp.h:178`
  - B7: `dsp.h:75,179-181,201-202,216-217`
  - B8: `dsp.h:18-21`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (239 lines)
  - I1: `dsp.h:160,193,197-198,205,220-222`
  - I2: `dsp.h:158`
  - I4: `dsp.h:59-60`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 4, `WS2_PITCH` 2, `WS2_POLY` 2, `WS2_TRIGGER` 2, `ws::Block` 2, `WS2_AUTOMATABLE` 1, `WS2_LINEAR` 1, `WS2_MODULATABLE` 1, `WS2_STEPPED` 1, `WS_REGISTER_MODULE` 1, `ws2_param` 1, `ws::Info` 1, `ws::Schmitt` 1, `ws::Setup` 1, `ws::Trigger` 1, `ws::param` 1

### modules/random

Source files scanned: 2 (190 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (187 lines)
  - B1: `dsp.h:17,21-22,24-26,31-35`
  - B3: `dsp.h:51`
  - B4: `dsp.h:132-133,139-141,152`
  - B5: `dsp.h:76`
  - B6: `dsp.h:82`
  - B7: `dsp.h:53,78-79,82,85`
  - B8: `dsp.h:21-22,24-26`
  - B9: `dsp.h:150,154-155,166,170,172,183`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (187 lines)
  - I1: `dsp.h:81,86,88,95,100,108,116`
  - I4: `dsp.h:38-39,63,157,181`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUTOMATABLE` 5, `WS2_LINEAR` 5, `ws::param` 5, `ws::port` 5, `WS2_INVALID` 4, `WS2_MODULATABLE` 3, `WS2_STEPPED` 3, `ws::Reader` 3, `ws::Schmitt` 3, `ws::Writer` 3, `WS2_CV_BI` 2, `WS2_FIRST` 2, `WS2_OK` 2, `WS2_TRIGGER` 2, `ws::Random` 2, `WS2_CAPACITY` 1, `WS2_GATE` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_transport` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/resonator

Source files scanned: 3 (202 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (150 lines)
  - B1: `dsp.h:8-9,12-16,18-25`
  - B3: `dsp.h:48`
  - B4: `dsp.h:141-142`
  - B5: `dsp.h:75`
  - B6: `dsp.h:40-41`
  - B7: `dsp.h:49,76,78,80,86,90`
  - B8: `dsp.h:13-16`
  - B9: `dsp.h:141,144-145,147`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (150 lines)
  - I1: `dsp.h:84,91-93,107`
  - I4: `dsp.h:29`

**Files with no engine/SDK token:** `comb_body.h` (49 lines)

**Names (occurrences):** `ws::param` 8, `WS2_LINEAR` 7, `WS2_POLY` 4, `ws::port` 4, `WS2_AUDIO` 2, `WS2_OK` 2, `ws2_memory` 2, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_INVALID` 1, `WS2_LARGE` 1, `WS2_LOG` 1, `WS2_MODULATABLE` 1, `WS2_PER_VOICE` 1, `WS2_PITCH` 1, `WS2_STEPPED` 1, `WS2_TRIGGER` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Block` 1, `ws::Info` 1, `ws::Random` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/reverb

Source files scanned: 2 (437 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (434 lines)
  - B1: `dsp.h:14,39-43,45-52`
  - B3: `dsp.h:168`
  - B4: `dsp.h:425-426`
  - B5: `dsp.h:297`
  - B6: `dsp.h:130-131`
  - B7: `dsp.h:169,300-303,306,339-342,346`
  - B8: `dsp.h:40-43`
  - B9: `dsp.h:425,428-429,431`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (434 lines)
  - I1: `dsp.h:228,235,244,246,248-251,314-316,318-319,322,333-334,348,350,353-358,405-406,420-421`
  - I2: `dsp.h:227,239`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::param` 8, `WS2_LINEAR` 7, `WS2_AUDIO` 4, `ws::port` 4, `WS2_LARGE` 3, `ws::Block` 3, `WS2_AUTOMATABLE` 2, `WS2_MODULATABLE` 2, `WS2_OK` 2, `WS2_POLY` 2, `WS2_SUM` 2, `ws2_memory` 2, `WS2_CAPACITY` 1, `WS2_INVALID` 1, `WS2_LOG` 1, `WS2_STEPPED` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/rhythm_lanes

Source files scanned: 2 (237 lines). Excluded as test code: test_fixture.h, tests.cpp.

**Used at the module boundary**

- `dsp.h` (234 lines)
  - B1: `dsp.h:14,16-17,19-20,22-55`
  - B3: `dsp.h:71`
  - B4: `dsp.h:193-194,198-200,209`
  - B5: `dsp.h:153`
  - B7: `dsp.h:72,154,156-157`
  - B8: `dsp.h:16-17,19-20`
  - B9: `dsp.h:207,211-212,216,224,228,231`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (234 lines)
  - I1: `dsp.h:138,146,158,160-161,165,176,186`
  - I2: `dsp.h:136`
  - I4: `dsp.h:66,75,229`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUTOMATABLE` 34, `WS2_LINEAR` 34, `ws::param` 34, `WS2_MODULATABLE` 32, `WS2_STEPPED` 22, `ws::port` 6, `WS2_CV_UNI` 4, `WS2_INVALID` 4, `ws::Reader` 3, `ws::Schmitt` 3, `ws::Writer` 3, `WS2_FIRST` 2, `WS2_OK` 2, `ws::Block` 2, `WS2_CAPACITY` 1, `WS2_GATE` 1, `WS2_TRIGGER` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Setup` 1

### modules/saturator

Source files scanned: 2 (203 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (200 lines)
  - B1: `dsp.h:12,15-19,21-25`
  - B3: `dsp.h:54`
  - B5: `dsp.h:103`
  - B7: `dsp.h:55,105-108,111`
  - B8: `dsp.h:16-19`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (200 lines)
  - I1: `dsp.h:99,109,116,144-145`
  - I2: `dsp.h:98`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 5, `ws::param` 5, `WS2_AUDIO` 4, `ws::port` 4, `WS2_AUTOMATABLE` 2, `WS2_MODULATABLE` 2, `WS2_POLY` 2, `WS2_SUM` 2, `ws::Block` 2, `WS2_STEPPED` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Setup` 1

### modules/scale_offset

Source files scanned: 2 (19 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (16 lines)
  - B1: `dsp.h:6-8`
  - B3: `dsp.h:10`
  - B4: `dsp.h:13-14`
  - B5: `dsp.h:12`
  - B7: `dsp.h:10,12`
  - B8: `dsp.h:7`
  - B9: `dsp.h:13-14`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (16 lines)
  - I1: `dsp.h:12`
  - I4: `dsp.h:9`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CAPACITY` 2, `WS2_CV_BI` 2, `WS2_INVALID` 2, `WS2_LINEAR` 2, `WS2_OK` 2, `ws::param` 2, `ws::port` 2, `PortRamp` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/slew

Source files scanned: 2 (18 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (15 lines)
  - B1: `dsp.h:6-8`
  - B3: `dsp.h:10`
  - B4: `dsp.h:12-13`
  - B5: `dsp.h:11`
  - B7: `dsp.h:10-11`
  - B8: `dsp.h:7`
  - B9: `dsp.h:12-13`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (15 lines)
  - I1: `dsp.h:11`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_CAPACITY` 2, `WS2_CV_BI` 2, `WS2_INVALID` 2, `WS2_LINEAR` 2, `WS2_OK` 2, `ws::param` 2, `ws::port` 2, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/spectral

Source files scanned: 4 (764 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (564 lines)
  - B1: `dsp.h:34,49-51,53-66,68-69`
  - B3: `dsp.h:74`
  - B4: `dsp.h:161,180`
  - B5: `dsp.h:130`
  - B6: `dsp.h:71-72`
  - B7: `dsp.h:75-77,79,132,134,158`
  - B8: `dsp.h:50-51`
  - B9: `dsp.h:177-178,182-183,186-187,189,191-192,204`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (564 lines)
  - I1: `dsp.h:133,135,211,279,282-284,288-290`
  - I2: `dsp.h:209,249`
  - I3: `dsp.h:135`
  - I4: `dsp.h:162,560`

**Files with no engine/SDK token:** `approx.h` (77 lines), `fft.h` (120 lines)

**Names (occurrences):** `ws::param` 16, `WS2_LINEAR` 15, `WS2_AUTOMATABLE` 10, `WS2_MODULATABLE` 9, `WS2_INVALID` 6, `WS2_AUDIO` 3, `ws::Block` 3, `ws::port` 3, `WS2_OK` 2, `WS2_STEPPED` 2, `WS2_SUM` 2, `ws2_memory` 2, `ws::Random` 2, `WS2_CAPACITY` 1, `WS2_LARGE` 1, `WS2_LOG` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Channel` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1

### modules/stereo_tool

Source files scanned: 2 (126 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (123 lines)
  - B1: `dsp.h:12,15-19,21-26`
  - B3: `dsp.h:31`
  - B5: `dsp.h:40`
  - B7: `dsp.h:32,42-45,49`
  - B8: `dsp.h:16-19`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (123 lines)
  - I1: `dsp.h:46,61-62,98`
  - I2: `dsp.h:97,103`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_LINEAR` 6, `ws::param` 6, `WS2_AUDIO` 4, `WS2_AUTOMATABLE` 4, `WS2_MODULATABLE` 4, `ws::port` 4, `WS2_STEPPED` 3, `ws::Block` 3, `WS2_POLY` 2, `WS2_SUM` 2, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Setup` 1

### modules/transient_shaper

Source files scanned: 2 (97 lines). Excluded as test code: tests.cpp.

**Used at the module boundary**

- `dsp.h` (94 lines)
  - B1: `dsp.h:12,15-19,21-23`
  - B3: `dsp.h:33`
  - B5: `dsp.h:49`
  - B7: `dsp.h:34,51-54,60`
  - B8: `dsp.h:16-19`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (94 lines)
  - I1: `dsp.h:66-67,79-80,86`
  - I2: `dsp.h:85`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUDIO` 4, `ws::port` 4, `WS2_LINEAR` 3, `ws::param` 3, `WS2_POLY` 2, `WS2_SUM` 2, `ws::Block` 2, `WS2_AUTOMATABLE` 1, `WS2_MODULATABLE` 1, `WS_REGISTER_MODULE` 1, `ws::Info` 1, `ws::Setup` 1

### modules/vca

Source files scanned: 2 (44 lines). Excluded as test code: none.

**Used at the module boundary**

- `dsp.h` (41 lines)
  - B1: `dsp.h:6-9`
  - B3: `dsp.h:12`
  - B4: `dsp.h:15-16`
  - B5: `dsp.h:21`
  - B6: `dsp.h:11`
  - B7: `dsp.h:23-25`
  - B8: `dsp.h:7-8`
  - B9: `dsp.h:15,18-19`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (41 lines)
  - I1: `dsp.h:26-27,29,35`
  - I4: `dsp.h:30-31,36`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::simd` 5, `ws::port` 3, `WS2_AUDIO` 2, `WS2_OK` 2, `ws2_memory` 2, `WS2_AUDIO_RATE_OK` 1, `WS2_AUTOMATABLE` 1, `WS2_CAPACITY` 1, `WS2_CV_UNI` 1, `WS2_INVALID` 1, `WS2_MODULATABLE` 1, `WS2_PER_VOICE` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_config` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::param` 1

### modules/vcf

Source files scanned: 2 (42 lines). Excluded as test code: none.

**Used at the module boundary**

- `dsp.h` (39 lines)
  - B1: `dsp.h:6-10`
  - B3: `dsp.h:14`
  - B5: `dsp.h:15`
  - B7: `dsp.h:16-17,20,22`
  - B8: `dsp.h:7-8`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (39 lines)
  - I1: `dsp.h:18-19`

**Files with no engine/SDK token:** none

**Names (occurrences):** `WS2_AUDIO` 3, `ws::port` 3, `ws::param` 2, `WS2_AUDIO_RATE_OK` 1, `WS2_AUTOMATABLE` 1, `WS2_LINEAR` 1, `WS2_LOG` 1, `WS2_MODULATABLE` 1, `WS2_PER_VOICE` 1, `WS_REGISTER_MODULE` 1, `ws::Block` 1, `ws::Info` 1, `ws::Setup` 1

### modules/vco

Source files scanned: 2 (64 lines). Excluded as test code: none.

**Used at the module boundary**

- `dsp.h` (61 lines)
  - B1: `dsp.h:6,8-11`
  - B3: `dsp.h:15`
  - B4: `dsp.h:16,23`
  - B5: `dsp.h:41`
  - B6: `dsp.h:54`
  - B7: `dsp.h:15,43-45,50-51,54`
  - B8: `dsp.h:8-10`
  - B9: `dsp.h:17,20-21,26-28,35,39`
- `module.cpp` (3 lines)
  - B2: `module.cpp:3`

**Used inside the maths**

- `dsp.h` (61 lines)
  - I1: `dsp.h:46`
  - I6: `dsp.h:55,57`

**Files with no engine/SDK token:** none

**Names (occurrences):** `ws::port` 4, `WS2_INVALID` 3, `WS2_AUDIO` 2, `WS2_CAPACITY` 2, `WS2_OK` 2, `WS2_AUDIO_RATE_OK` 1, `WS2_AUTOMATABLE` 1, `WS2_EVENT` 1, `WS2_EV_NOTES` 1, `WS2_MODULATABLE` 1, `WS2_NOTE_CHOKE` 1, `WS2_NOTE_ON` 1, `WS2_PER_VOICE` 1, `WS2_PITCH` 1, `WS2_POLY` 1, `WS2_UNSUPPORTED` 1, `WS_REGISTER_MODULE` 1, `ws2_event` 1, `ws::Block` 1, `ws::Info` 1, `ws::Reader` 1, `ws::Setup` 1, `ws::Writer` 1, `ws::param` 1

## 4. Inline DSP twins

Sites are `file:line`. "Shared" in the twin column means the formula exists in a shared file that the site does not use.

| # | What is duplicated | Site(s) | Twin site(s) | Differences seen |
|---|---|---|---|---|
| 1 | 4-pole zero-delay one-pole cascade low-pass: `g=tan(pi*min(hz,.45*rate)/rate)`, `a=g/(1+g)`, feedback sum `zero=a*zero+(1-a)*z`, per-stage `v=(stage-z)*a; y=z+v; z=y+v`, `abs(z)<1e-20 -> 0` | `modules/vcf/dsp.h:22,27,29,32` | `modules/ladder/dsp.h:20,36,46-47` | resonance scaling and feedback algebra differ (`vcf/dsp.h:23-28` `k=(3.2/.95)*resonance`; `ladder/dsp.h:34-40` `k=3*r`); ladder also has a `tanh` drive (`ladder/dsp.h:44`) and `PortRamp` smoothing, vcf recomputes `g` only when `hz` changes (`vcf/dsp.h:22`) |
| 2 | `tan(pi*f/rate)` prewarp of a cutoff | `modules/quad_vca/dsp.h:45` (257-entry table, TPT state-variable step `quad_vca/dsp.h:148-160`) | `modules/mix_filter/dsp.h:123`; `modules/vcf/dsp.h:22`; `modules/ladder/dsp.h:20`; `modules/guttr/guttr/engine.h:401,413,419` | `sdk/fastmath.h:6` `tan_small` exists; no module names it |
| 3 | Biquad with transposed direct form II: `y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y` | `modules/mix_filter/dsp.h:89-90,141-143` | `modules/guttr/guttr/common.h:55,74` | mix_filter designs Butterworth-type sections by bilinear prewarp (`mix_filter/dsp.h:107-118`, redesign at `119`); guttr `common.h:55-72` takes `aa0..bb2` and normalises |
| 4 | Biquad, direct form I (`y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2`), RBJ shelf and peak coefficients from `cos(w)`, `alpha` | `modules/eq/dsp.h:93-94,140-175,192` | none found (rows 3 and 4 are two different biquad forms in `modules/`) | `eq` also uses `std::pow(10,db/40)` for `A` (`eq/dsp.h:140,156,171`) |
| 5 | Sine oscillator from a `double` phase accumulator `phase += tau*hz/rate; wrap` | `modules/vco/dsp.h:48,51` (wrap by subtraction) | `modules/lfo/dsp.h:37,40` (wrap by `fmod`) | lfo also writes a phase output (`lfo/dsp.h:39`) and a transport-locked phase (`lfo/dsp.h:33-36`) |
| 6 | Sine from a `float` phase in 0..1 (`phase += step; phase -= floor(phase)`; `sin(2*pi*phase)`) | `modules/chaos_lite/dsp.h:118,132,134,151` | `modules/reverb/dsp.h:270-271,377-378` (`motion*sin(2*kPi*phase_a/b)`); `modules/rhythm_lanes/dsp.h:128` (`.5-.5*cos(2pi*u)`) | `vco`/`lfo` use phase in radians; chaos_lite, reverb and rhythm_lanes use turns |
| 7 | Equal-power crossfade `dry=cos(m*pi/2)`, `wet=sin(m*pi/2)` | `modules/delay/dsp.h:470-471` | `modules/delay/dsp.h:574-575`; `modules/reverb/dsp.h:328,330,412,417`; `modules/blend/dsp.h:169` | the two `delay` sites and the two `reverb` sites are inside two process paths of one file each (row 21) |
| 8 | Smoothing coefficient `1-exp(-1/(T*rate))` followed by `cur += coef*(target-cur)` for parameter smoothing (T = 5 ms) | `modules/mix_filter/dsp.h:31,103` | `modules/eq/dsp.h:35,74` | mix_filter and eq both T = 5 ms, `double`; mix_filter snaps within `1e-9` (`mix_filter/dsp.h:103`) |
| 9 | Same coefficient and update, other time constants | `modules/stereo_tool/dsp.h:32,120` (`kSmoothSeconds`, snap `kSnap`); `modules/compressor/dsp.h:33,62` (`float`); `modules/gate/dsp.h:32,67,69` (`float`); `modules/saturator/dsp.h:72,124-127` (10 ms); `modules/limiter/dsp.h:39,155-156` (written as `target+(cur-target)*exp(-1/(T*rate))`); `modules/transient_shaper/dsp.h:35,63` (written as `t+coef*(s-t)`); `modules/delay/dsp.h:77,453,533` (50 ms, slew-clamped `kSlew`); `modules/resonator/dsp.h:54` (12 ms) | rows 8 and 10; shared: `modules/port_state.h:12-21` | `float` and `double` mixed; T and snap rules differ per site |
| 10 | 5 ms sample-count linear ramp: `duration=max(1,uint32(rate*.005))`, step `(target-current)/remaining` | `modules/port_state.h:12-21` (`PortRamp`, `double`) | `sdk/signals.h:9-31` (`ws::LinearRamp`) | `PortRamp` has `last`/`rendered` fields and a state `write`/`read` (`port_state.h:18-19`); `LinearRamp` has `jump`, `constant()`; `LinearRamp` has no user in `modules/` |
| 11 | Linear glide `x += (target-x)/(rate*.05)` of delay time | `modules/reverb/dsp.h:241,252,274` | `modules/reverb/dsp.h:344,359,381`; `modules/delay/dsp.h:453,533` (50 ms, exponential `alpha`) | none |
| 12 | Peak follower with separate attack and release coefficients | `modules/compressor/dsp.h:76-77,105,109` (`double`; `exp(-1/(T*rate))`) | `modules/gate/dsp.h:75,79,84,97`; `modules/limiter/dsp.h:106,128`; `modules/transient_shaper/dsp.h:35,71-72`; `modules/envelope_follower/dsp.h:79-82,110-117`; `modules/quad_vca/dsp.h:40,47,150-152`; `modules/spectral/dsp.h:453-455`; `modules/guttr/guttr/engine.h:91-94` | coefficient direction differs: `compressor`, `gate`, `quad_vca`, `limiter`, `transient_shaper` use the pole `exp(-1/(T*rate))`; `envelope_follower` states `1-exp(-1/(T*rate))` (`envelope_follower/dsp.h:30`); `guttr` uses `1-exp(...)` |
| 13 | Level to dB and back: `20*log10`, `pow(10,db/20)`, `exp(db*0.11512925...)` | `modules/compressor/dsp.h:73,81` | `modules/transient_shaper/dsp.h:73,78`; `modules/gate/dsp.h:109`; `modules/limiter/dsp.h:66,91,97,147`; `modules/stereo_tool/dsp.h:107`; `modules/eq/dsp.h:140,156,171,183`; `modules/guttr/dsp.h:197` | `pow(10,..)` form versus `exp(..*ln10/20)` form |
| 14 | Comb body: fractional delay read `row[at]+fraction*(row[previous]-row[at])`, one-pole damping `low=delayed*(1-d)+low*d`, `x=input+low*feedback` | `modules/chaos_lite/comb_body.h:28-30` | `modules/resonator/comb_body.h:39-41` (file comment `resonator/comb_body.h:9` says it is adapted from the chaos_lite file); `modules/reverb/dsp.h:222-225` (read) and `reverb/dsp.h:281,388` (damping, written `low+=(delayed-low)*(1-damp)`) | resonator uses `loop.gain[tap]` with loop saturation; the two files differ by 3 includes/namespace lines and the loop struct |
| 15 | One-pole low-pass `y += a*(x-y)` as a tone control | `modules/delay/dsp.h:299-300` | `modules/saturator/dsp.h:74,178` | `delay` low-pass coefficient from `1-exp(-2pi*fc/rate)` (`delay/dsp.h:253,292`), same as `saturator/dsp.h:74` |
| 16 | DC blocker `y = x - x1 + R*y1` | `modules/chaos_lite/dsp.h:198-199` (`R=.995`, constant) | `modules/delay/dsp.h:306-308,320-322` (`R=1-2*pi*10/rate`, `delay/dsp.h:80`); `modules/saturator/dsp.h:75,164` (`R=1-2*pi*10/(2*rate)`) | none |
| 17 | `xorshift32` (`x^=x<<13; x^=x>>17; x^=x<<5`) | `modules/noise/dsp.h:13` (inline in `process`, then `(x>>8)*(1/8388608)-1`) | `modules/gate_delay/dsp.h:85-87`; `modules/groove/dsp.h:190-192`; `modules/guttr/guttr/common.h:45` | shared: `sdk/signals.h:46-63` `ws::Random` (PCG32, used by blend, chaos_lite, random, resonator, spectral); `ws::Random::bipolar` (`sdk/signals.h:57`) is the same `(x>>8)*(1/8388608)-1` scale as `noise/dsp.h:13` |
| 18 | Schmitt trigger `>.5 -> high`, `<.25 -> low`, else hold | `modules/blend/dsp.h:135`; `modules/resonator/dsp.h:94` | shared: `sdk/signals.h:35` `ws::Schmitt::process` (users: row in section 2) | none |
| 19 | Single-threshold gate test with no hysteresis (`>=.5f` / `>.5f` on a gate input) | `modules/function_envelope/dsp.h:29`; `modules/cv_to_notes/dsp.h:106`; `modules/gate_delay/dsp.h:209,222`; `modules/osc_out/dsp.h:108,110`; `modules/groove/dsp.h:366` | shared: `sdk/signals.h:35` (hysteresis `.25`/`.5`) | not the same maths as row 18: no low threshold at these sites |
| 20 | Pitch to frequency: `261.6255*2^oct` and `440*2^((key-69)/12)` | `modules/vco/dsp.h:49` (`261.6255653005986*pow(2,pitch)`), `modules/vco/dsp.h:55` (`440*pow(2,(key-69)/12)`) | `modules/chaos_lite/dsp.h:180,181,188` (`261.625565f*exp2(..)`); `modules/resonator/dsp.h:108` | `pow` versus `exp2` and `double` versus `float` |
| 21 | The same per-sample expression written twice in one file | `modules/delay/dsp.h:414-` (`process`: glide `453`, crossfade `470-471`; the file also has `settled_block` at `355` and `settled_after` at `371`) | `modules/delay/dsp.h:533,574-575`; `modules/reverb/dsp.h:239-281` (`process_core_sample`) and `reverb/dsp.h:297-388` (`process`); `modules/midi_to_cv/dsp.h:59-130` (`process_no_trigger`) and `midi_to_cv/dsp.h:203-299` (`process`); `modules/adsr/dsp.h:104-107` (stage chain in `process_default_gate`, from `93`), `adsr/dsp.h:141-144` and `adsr/dsp.h:156-164` (in `process`, from `118`) | the delay lines 453/533 and 470-471/574-575 are the same expressions at two sites; reverb damping at `246-247,281` and `350-352,388` |
| 22 | Gate-edge-to-timed-segment envelope: segment state `start`, `elapsed`, `length`; `llround(clamp(seconds,0,30)*rate)`; delay-wait `pending` count | `modules/adsr/dsp.h:71,77,93-110` | `modules/function_envelope/dsp.h:23,25,29-40` | adsr stages are linear segments (`adsr/dsp.h:104-107`); function_envelope shapes with `expm1(k*u)/expm1(k)` (`function_envelope/dsp.h:40`) |
| 23 | Non-finite sanitiser `isfinite(x)?x:0` as a private `static` function | `modules/stereo_tool/dsp.h:101`; `modules/compressor/dsp.h:92`; `modules/mix_filter/dsp.h:99`; `modules/gate/dsp.h:111`; `modules/eq/dsp.h:100`; `modules/transient_shaper/dsp.h:48` | `modules/gate/dsp.h:112` (`clean`: clamp or `lo`); `modules/envelope_follower/dsp.h:103` (`sanitize`); SDK: `sdk/wirescape_sdk.h:106` `ws::finite_samples` (checks a buffer, different function) | six one-line bodies with the same expression (two named `finite_or_zero`, four `finite`) |
| 24 | Denormal flush | `modules/delay/dsp.h:219` (`abs<1e-18f`); `modules/saturator/dsp.h:97` (`abs<1e-30f`) | inline `abs(z)<1e-20 -> 0` at `modules/vcf/dsp.h:32`, `modules/ladder/dsp.h:47`; `modules/envelope_follower/dsp.h:84-89` (calls to a `flush`) | thresholds differ |
| 25 | Tanh saturation | `modules/saturator/dsp.h:93,95`; `modules/ladder/dsp.h:44` (`tanh(drive*s)/drive`) | `modules/delay/dsp.h:217` (`tanh` soft limiter above a knee) | different transfer shapes |

Files the searches of the header matched to no second site: `modules/spectral/fft.h` and `approx.h`, `modules/macro_oscillator/resampler.h`, `modules/chaos_lite/coupler.h` and `drift.h`. The searches did not cover every possible idiom; a module absent from the table was not found by them, which is not a finding that it has no twin.

## 5. Counts

- Modules (folders): 50.
- Modules whose "inside the maths" list is empty (no I1-I6 token outside the declarations and hooks): none.
- Modules with at least one scanned file that names no engine/SDK token: chaos_lite, groove, guttr, midi_cc_to_cv, monitor, osc_in, osc_out, resonator, spectral.
- Shared helpers with zero users in `modules/`: `ws::LinearRamp`, `ws::fastmath::tan_small`.
- Modules reading `engine/`: host_keyboard, midi_in, midi_to_cv, notes_to_cv. Modules reading `host/`: monitor, osc_in, osc_out.
