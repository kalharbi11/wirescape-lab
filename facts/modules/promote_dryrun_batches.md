<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Promotion dry runs: `promote.py --verify`, flag batches A and B (2026-12)

Dry run of `python3 tools/promote.py --verify` for the 13 modules of flag batches A and B (0024 §4.6), for the P8 step of A249. Nothing was copied into `modules/`. Each command was run with the read-only input `wirescape-test` as `--test-url` and the lab checkout as `--lab-url`. No module.json was compared.

- **Lab commit:** `23804dacac4bdeb213d58a26c3b931f8e9aaf4df` (branch `task/1404-p8b-promote-py-verify-dry-runs-for-flag`, same tree as `main` at that commit)
- **wirescape-test SHA:** `d443a88beec1e8dc43404bf3e9f86b589de9720e` (from `/opt/inputs/wirescape-test.sha`; `kalharbi11/wirescape-test` main)
- **Date (ET):** 2026-12-04, about 16:10 ET
- **Machine:** hosted runner, agent job
- **Command, per module:** `python3 tools/promote.py --verify --commit d443a88beec1e8dc43404bf3e9f86b589de9720e --module <folder> --test-url /opt/inputs/wirescape-test --lab-url "$PWD"`

Conventions in the hunks: `-` is the line in wirescape-test only (the lab differs), `+` is the line in the lab only. "Flag-only" means every changed line pair is equal once `MODULATABLE` (`WS2_MODULATABLE`) and the `|` next to it are removed.

## Summary

| Module | Batch | Verify exit | Verify header line | First failing line (verbatim) |
|---|---|---|---|---|
| `chord` | A | 1 (FAIL) | `verify modules/chord/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  only in kalharbi11/wirescape-test@d443a88: DESIGN.md` |
| `cv_to_notes` | A | 1 (FAIL) | `verify modules/cv_to_notes/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 635b0aa2cf7a vs e886f1b5e9b8)` |
| `groove` | A | 1 (FAIL) | `verify modules/groove/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 10 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  only in kalharbi11/wirescape-test@d443a88: CMakeLists.txt` |
| `host_keyboard` | A | 1 (FAIL) | `verify modules/host_keyboard/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 7 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 a3c7fd0bdb57 vs 5971cca3442f)` |
| `midi_in` | A | 1 (FAIL) | `verify modules/midi_in/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 7 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 00892f9177d9 vs 068a6640ae86)` |
| `midi_to_cv` | A | 1 (FAIL) | `verify modules/midi_to_cv/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 9 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 95b142404038 vs 068a6640ae86)` |
| `notes_to_cv` | A | 1 (FAIL) | `verify modules/notes_to_cv/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 47c8007cf4a0 vs 0ffc81ce2aed)` |
| `quantizer` | A | 1 (FAIL) | `verify modules/quantizer/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 d8140bd6b5cb vs 907615998b61)` |
| `delay` | B | 1 (FAIL) | `verify modules/delay/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 9 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 237f77caf5f6 vs 29573253f331)` |
| `reverb` | B | 1 (FAIL) | `verify modules/reverb/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 78c924c28919 vs 422cb40c5c5e)` |
| `quad_vca` | B | 1 (FAIL) | `verify modules/quad_vca/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 b5fa084faf5c vs 577deac5640e)` |
| `chaos_lite` | B | 1 (FAIL) | `verify modules/chaos_lite/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 11 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: DESIGN.md (sha256 5fa02704460a vs f532bc778a9c)` |
| `spectral` | B | 1 (FAIL) | `verify modules/spectral/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 10 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213` | `  bytes differ: CMakeLists.txt (sha256 4e0a18a0913a vs 3e8362512bc6)` |

Each module's verify output has one problem header (`modules/<folder>/ differs from kalharbi11/wirescape-test@d443a88 (module.json excluded):`) and then the listed lines. The first failing line is the first line after that header. No `override is stale` line was printed for any module.

## Per module

### `chord` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/chord/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  only in kalharbi11/wirescape-test@d443a88: DESIGN.md`.
2. **File-level differences** (8 files, `module.json` excluded):
   - bytes differ: `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `DESIGN.md`, `demos/default-triad.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 48 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (2 other hunks)**.
     hunk at wirescape-test line 368:
     ```diff
     -
     -static void effective_modulation() {
     -    const auto *desc = ws::Module<Chord>::descriptor();
     -    REQUIRE(desc->param_count == 8);
     -    const char *ids[] = {"enable1","shift1","enable2","shift2","enable3","shift3","enable4","shift4"};
     -    for (uint32_t i = 0; i < 8; ++i) {
     -        REQUIRE(std::strcmp(desc->params[i].id, ids[i]) == 0);
     -        REQUIRE(desc->params[i].flags == (WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE));
     -    }
     -    // Host supplies effective signals, not setParam changes. All four enables
     ... (37 more lines)
     ```
     hunk at wirescape-test line 416:
     ```diff
     -    effective_modulation();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`chord/dsp.h`): `essentials.chord`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): no.
5. **Last commits touching the folder** (`git log -3`):
   - `c69d4d3 2026-11-27 MOD-7-chord (#26): stepped modulation for chord controls (#40)`
   - MOD-7 in the subject of a listed commit (batch A): yes.

### `cv_to_notes` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/cv_to_notes/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 635b0aa2cf7a vs e886f1b5e9b8)`.
2. **File-level differences** (8 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/cv-note-roundtrip.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 50 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (3 other hunks)**.
     hunk at wirescape-test line 10:
     ```diff
     -#include <string_view>
     ```
     hunk at wirescape-test line 313:
     ```diff
     -
     -static void mod7_descriptor_and_effective_legato() {
     -    const auto *d = ws::Module<CvToNotes>::descriptor();
     -    REQUIRE(d->param_count == 1 && d->input_count == 3 && d->output_count == 1);
     -    const auto &p = d->params[0];
     -    REQUIRE(std::string_view(p.id) == "legato" && p.legacy_index == 0);
     -    REQUIRE(p.flags == (WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE));
     -    REQUIRE(p.minimum == 0 && p.maximum == 1 && p.initial == 0 && p.step == 1);
     -    for (uint32_t channels : {1u, 16u}) {
     -        Rig a(48000., channels);
     ... (38 more lines)
     ```
     hunk at wirescape-test line 362:
     ```diff
     -    mod7_descriptor_and_effective_legato();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`cv_to_notes/dsp.h`): `essentials.cv_to_notes`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): no.
5. **Last commits touching the folder** (`git log -3`):
   - `1ca56bf 2026-11-27 MOD-7-cv_to_notes (#29): legato modulation (#55)`
   - MOD-7 in the subject of a listed commit (batch A): yes.

### `groove` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/groove/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 10 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  only in kalharbi11/wirescape-test@d443a88: CMakeLists.txt`.
2. **File-level differences** (10 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`
   - only in wirescape-test: `CMakeLists.txt`, `demos/transport.json`, `presentation.json`, `tests.cpp`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 10 line(s) removed, 10 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`groove/dsp.h`): `sequencing.groove`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `49b17a7 2026-11-30 P0 (lab #974): pin lab main, drop private beat_clock.h (LR-8) (#94)`
   - `ed24cc8 2026-11-27 PIN-next (#35): integrate lab MB1 and #683/#724 (#57)`
   - `6a7aeb8 2026-11-27 MOD-7-groove: make ten edge controls modulatable (#43)`
   - MOD-7 in the subject of a listed commit (batch A): yes.

### `host_keyboard` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/host_keyboard/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 7 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 a3c7fd0bdb57 vs 5971cca3442f)`.
2. **File-level differences** (7 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/keyboard-notes.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 64 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (2 other hunks)**.
     hunk at wirescape-test line 563:
     ```diff
     -
     -struct OctaveCv {
     -    static constexpr ws::Info info{"test.keyboard_octave_cv", "Octave CV", 1};
     -    static constexpr std::array<ws2_port, 0> inputs{};
     -    static constexpr std::array outputs{ws::port("cv", "CV", WS2_CV_BI)};
     -    static constexpr std::array<ws2_param, 0> params{};
     -    void prepare(const ws::Setup&) {}
     -    void reset() {}
     -    void process(ws::Block& b) {
     -        b.out(0).set_channels(1);
     ... (53 more lines)
     ```
     hunk at wirescape-test line 628:
     ```diff
     -        octave_modulation();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`host_keyboard/dsp.h`): `host.keyboard`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `76b6c5a 2026-11-27 MOD-7-host_keyboard: enable stepped octave modulation (#30) (#44)`
   - MOD-7 in the subject of a listed commit (batch A): yes.

### `midi_in` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/midi_in/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 7 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 00892f9177d9 vs 068a6640ae86)`.
2. **File-level differences** (7 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `tests.cpp`
   - only in wirescape-test: `demos/idle-identity.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `tests.cpp`: 73 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (3 other hunks)**.
     hunk at wirescape-test line 4:
     ```diff
     -#include "../../engine/engine2.h"
     -#include "../../tests/native/abi2/test_modules.h"
     -#include <cstring>
     ```
     hunk at wirescape-test line 8:
     ```diff
     -
     -static void audit_channel_filter_exclusion() {
     -    const auto *d = ws::Module<MidiIn>::descriptor();
     -    REQUIRE(d->param_count == 1 && d->input_count == 0 && d->output_count == 1);
     -    REQUIRE(std::strcmp(d->outputs[0].id, "midi") == 0 && d->outputs[0].kind == WS2_EVENT);
     -    const auto &p = d->params[0];
     -    REQUIRE(std::strcmp(p.id, "channel_filter") == 0 && p.legacy_index == 0);
     -    REQUIRE(p.flags == (WS2_STEPPED | WS2_AUTOMATABLE));
     -    REQUIRE(p.minimum == 0 && p.maximum == 16 && p.initial == 0 && p.step == 1);
     -    wirescape::engine2::Engine engine(wirescape::engine2::Config{});
     ... (59 more lines)
     ```
     hunk at wirescape-test line 78:
     ```diff
     -    audit_channel_filter_exclusion();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`midi_in/dsp.h`): `midi.in`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `b4df03b 2026-11-27 test(midi_in): verify setParam-only filter exclusion and source release (#32) (#59)`
   - MOD-7 in the subject of a listed commit (batch A): no.

### `midi_to_cv` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/midi_to_cv/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 9 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 95b142404038 vs 068a6640ae86)`.
2. **File-level differences** (9 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/active-ump.json`, `demos/idle-identity.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 3 line(s) removed, 3 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 98 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (2 other hunks)**.
     hunk at wirescape-test line 541:
     ```diff
     -
     -struct PerformanceCv {
     -    static constexpr ws::Info info{"test.midi_performance_cv", "Performance CV", 1};
     -    static constexpr std::array<ws2_port, 0> inputs{};
     -    static constexpr std::array outputs{ws::port("sustain", "Sustain", WS2_CV_BI),
     -                                        ws::port("range", "Range", WS2_CV_BI),
     -                                        ws::port("apply", "Apply", WS2_CV_BI)};
     -    static constexpr std::array<ws2_param, 0> params{};
     -    void prepare(const ws::Setup&) {}
     -    void reset() {}
     ... (87 more lines)
     ```
     hunk at wirescape-test line 644:
     ```diff
     -    performance_modulation();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`midi_to_cv/dsp.h`): `midi.to_cv`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `2cd729f 2026-11-28 LR-13 (#76): add active raw UMP offline regression (#77)`
   - `0bbabb6 2026-11-27 MOD-7-midi_to_cv: stepped performance modulation (#31) (#47)`
   - MOD-7 in the subject of a listed commit (batch A): yes.

### `notes_to_cv` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/notes_to_cv/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 47c8007cf4a0 vs 0ffc81ce2aed)`.
2. **File-level differences** (8 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `tests.cpp`
   - only in wirescape-test: `demos/default-voices.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `tests.cpp`: 127 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (3 other hunks)**.
     hunk at wirescape-test line 5:
     ```diff
     -#include "../../tests/native/abi2/test_modules.h"
     ```
     hunk at wirescape-test line 393:
     ```diff
     -
     -static void audit_voices_exclusion() {
     -    const auto *d = ws::Module<NotesToCv>::descriptor();
     -    REQUIRE(d->param_count == 1 && d->input_count == 1 && d->output_count == 4);
     -    REQUIRE(std::strcmp(d->inputs[0].id, "notes") == 0 && d->inputs[0].kind == WS2_EVENT);
     -    const char *ids[]{"pitch","gate","velocity","trig"};
     -    for (uint32_t p = 0; p < 4; ++p)
     -        REQUIRE(std::strcmp(d->outputs[p].id, ids[p]) == 0 && d->outputs[p].kind == WS2_SIGNAL);
     -    const auto &p = d->params[0];
     -    REQUIRE(std::strcmp(p.id, "voices") == 0 && p.legacy_index == 0);
     ... (113 more lines)
     ```
     hunk at wirescape-test line 517:
     ```diff
     -    audit_voices_exclusion();
     -    voice_count_frame_zero_audit();
     -    one_channel_host_voice_cap_audit();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`notes_to_cv/dsp.h`): `essentials.notes_to_cv`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): no.
5. **Last commits touching the folder** (`git log -3`):
   - `148c1c8 2026-11-27 test(notes_to_cv): audit structural voice-count exclusion and read cadence (#33) (#60)`
   - MOD-7 in the subject of a listed commit (batch A): no.

### `quantizer` (batch A)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/quantizer/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 d8140bd6b5cb vs 907615998b61)`.
2. **File-level differences** (8 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/default-major.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 2 line(s) removed, 2 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (1 other hunk)**.
     hunk at wirescape-test line 11:
     ```diff
     -// A stepped switch: no host smoothing, integer values, cable modulation is allowed.
     +// A stepped switch: no host smoothing, integer values, no cable modulation.
     ```
   - `tests.cpp`: 76 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (3 other hunks)**.
     hunk at wirescape-test line 7:
     ```diff
     -#include "../../engine/engine2.h"
     -#include "../../tests/native/abi2/test_modules.h"
     -#include <cstring>
     ```
     hunk at wirescape-test line 467:
     ```diff
     -
     -static void test_mod7_effective_block_settings() {
     -    const auto *d = ws::Module<Quantizer>::descriptor();
     -    REQUIRE(d->param_count == 16 && d->input_count == 2 && d->output_count == 2);
     -    const char *ids[]{"scale","root","shift","octave","n0","n1","n2","n3","n4","n5","n6","n7","n8","n9","n10","n11"};
     -    const float lo[]{0,0,-7,-3,0,0,0,0,0,0,0,0,0,0,0,0};
     -    const float hi[]{13,11,7,3,1,1,1,1,1,1,1,1,1,1,1,1};
     -    const float def[]{1,0,0,0,1,0,1,0,1,1,0,1,0,1,0,1};
     -    for (uint32_t p = 0; p < 16; ++p) {
     -        REQUIRE(std::strcmp(d->params[p].id, ids[p]) == 0 && d->params[p].legacy_index == p);
     ... (62 more lines)
     ```
     hunk at wirescape-test line 540:
     ```diff
     -    test_mod7_effective_block_settings();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`quantizer/dsp.h`): `essentials.quantizer`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `8cd6679 2026-11-27 MOD-7-quantizer (#27): stepped modulation at block boundaries (#58)`
   - MOD-7 in the subject of a listed commit (batch A): yes.

### `delay` (batch B)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/delay/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 9 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 237f77caf5f6 vs 29573253f331)`.
2. **File-level differences** (9 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/default-stereo.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 102 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (2 other hunks)**.
     hunk at wirescape-test line 953:
     ```diff
     -
     -// Effective parameter rows may change within a block. Test the original
     -// sample cadence, rather than merely changing the stored value per block.
     -static void batch_b_effective_rows() {
     -    const auto *desc = ws::Module<Delay>::descriptor();
     -    const uint32_t expected = WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE;
     -    REQUIRE(desc->params[kDivision].flags == expected);
     -    REQUIRE(desc->params[kMode].flags == expected);
     -    REQUIRE(desc->param_count == 6);
     -    const char *ids[] = {"time", "division", "feedback", "tone", "mode", "mix"};
     ... (91 more lines)
     ```
     hunk at wirescape-test line 1055:
     ```diff
     -    batch_b_effective_rows();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`delay/dsp.h`): `fx.delay`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `54142f0 2026-11-27 MOD-9-delay (#62): stepped division and mode modulation (#70)`
   - MOD-9 in the subject of a listed commit (batch B): yes.

### `reverb` (batch B)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/reverb/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 78c924c28919 vs 422cb40c5c5e)`.
2. **File-level differences** (8 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/default-tail.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 99 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (7 other hunks)**.
     hunk at wirescape-test line 9:
     ```diff
     -#include <cstring>
     ```
     hunk at wirescape-test line 80:
     ```diff
     -    Stereo run(const Samples &l, const Samples &r, uint32_t block = kFrames, bool right_connected = true,
     -               const Samples *freeze = nullptr) {
     +    Stereo run(const Samples &l, const Samples &r, uint32_t block = kFrames, bool right_connected = true) {
     ```
     hunk at wirescape-test line 83:
     ```diff
     -        REQUIRE(!freeze || freeze->size() == l.size());
     ```
     (4 more other hunks not quoted; 3 is the limit)
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`reverb/dsp.h`): `fx.reverb`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): no.
5. **Last commits touching the folder** (`git log -3`):
   - `3bfbca2 2026-11-27 MOD-9-reverb (#63): stepped freeze modulation audit (#72)`
   - MOD-9 in the subject of a listed commit (batch B): yes.

### `quad_vca` (batch B)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/quad_vca/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 8 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 b5fa084faf5c vs 577deac5640e)`.
2. **File-level differences** (8 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/default-vca.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 143 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (3 other hunks)**.
     hunk at wirescape-test line 5:
     ```diff
     -#include "../../engine/engine2.h"
     ```
     hunk at wirescape-test line 334:
     ```diff
     -
     -void test_mod9_modes() {
     -    const auto *d = ws::Module<quad_vca::QuadVca>::descriptor();
     -    REQUIRE(d->param_count == 9 && d->input_count == 8 && d->output_count == 5);
     -    for (uint32_t k = 0; k < 4; ++k) {
     -        const auto &p = d->params[4 + k];
     -        REQUIRE(p.flags == (WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE));
     -        REQUIRE(p.minimum == 0.f && p.maximum == 1.f && p.initial == 0.f && p.step == 1.f);
     -        REQUIRE(d->params[k].flags == (WS2_MODULATABLE | WS2_PER_VOICE | WS2_AUDIO_RATE_OK | WS2_AUTOMATABLE));
     -    }
     ... (129 more lines)
     ```
     hunk at wirescape-test line 476:
     ```diff
     -    test_mod9_stateless_contract();
     -    test_mod9_modes();
     -    test_mod9_engine_cables();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`quad_vca/dsp.h`): `essentials.quad_vca`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `e0d41e2 2026-11-27 MOD-9-quad_vca (#64): four mode modulation audit (#71)`
   - MOD-9 in the subject of a listed commit (batch B): yes.

### `chaos_lite` (batch B)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/chaos_lite/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 11 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: DESIGN.md (sha256 5fa02704460a vs f532bc778a9c)`.
2. **File-level differences** (12 files, `module.json` excluded):
   - bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/default-chaos.json`, `presentation.json`
   - only in lab: `presets.json`
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `dsp.h`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **yes**.
   - `tests.cpp`: 106 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (2 other hunks)**.
     hunk at wirescape-test line 414:
     ```diff
     -
     -static void mod9_stepped_streams() {
     -    const auto* d = ws::Module<chaos_lite::ChaosLite>::descriptor();
     -    REQUIRE(d->param_count == 27 && d->input_count == 4 && d->output_count == 2);
     -    constexpr uint32_t slots[] = {3, 4, 9, 22, 26};
     -    constexpr float low[] = {-3.f, -3.f, 0.f, 0.f, 0.f};
     -    constexpr float high[] = {3.f, 3.f, 2.f, 2.f, 3.f};
     -    constexpr float initial[] = {0.f, -1.f, 0.f, 0.f, 0.f};
     -    for (uint32_t k = 0; k < 5; ++k) {
     -        const auto& p = d->params[slots[k]];
     ... (94 more lines)
     ```
     hunk at wirescape-test line 520:
     ```diff
     -    mod9_stepped_streams();
     -    mod9_engine_cables();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`chaos_lite/dsp.h`): `essentials.chaos_lite`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): yes.
5. **Last commits touching the folder** (`git log -3`):
   - `3cbf701 2026-11-28 MOD-9-chaos_lite (#65): five stepped modulation audit (#73)`
   - MOD-9 in the subject of a listed commit (batch B): yes.

### `spectral` (batch B)

1. **Verify:** exit 1 (FAIL). Header: `verify modules/spectral/ against kalharbi11/wirescape-test@d443a88beec1e8dc43404bf3e9f86b589de9720e: 10 file(s) compared, module.json excluded; override, base 23804da equals LAB_PIN be8b213`. First failing line: `  bytes differ: CMakeLists.txt (sha256 4e0a18a0913a vs 3e8362512bc6)`.
2. **File-level differences** (10 files, `module.json` excluded):
   - bytes differ: `CMakeLists.txt`, `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
   - only in wirescape-test: `demos/default-morph.json`, `presentation.json`
   - only in lab: none
3. **Source files that differ** (the `module.cpp` line): `module.cpp` does not differ.
   - `CMakeLists.txt`: 1 line(s) removed, 1 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (1 other hunk)**.
     hunk at wirescape-test line 5:
     ```diff
     -target_link_libraries(abi2_spectral_tests PRIVATE wirescape_engine2)
     +target_link_libraries(abi2_spectral_tests PRIVATE wirescape_sdk2)
     ```
   - `dsp.h`: 3 line(s) removed, 3 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (2 other hunks)**.
     hunk at wirescape-test line 56:
     ```diff
     -        ws::param("curve", "Morph curve", 0, 1, 0, "", kStepMod, WS2_LINEAR, P_CURVE, 4, 1),
     -        ws::param("pitch", "Morph pitch", 0, 1, 0, "", kStepMod, WS2_LINEAR, P_PITCH, 4, 1),
     +        ws::param("curve", "Morph curve", 0, 1, 0, "", kStep, WS2_LINEAR, P_CURVE, 4, 1),
     +        ws::param("pitch", "Morph pitch", 0, 1, 0, "", kStep, WS2_LINEAR, P_PITCH, 4, 1),
     ```
     hunk at wirescape-test line 64:
     ```diff
     -        ws::param("phase", "Interleave phase", 0, 1, 0, "", kStepMod, WS2_LINEAR, P_PHASE, 4, 1),
     +        ws::param("phase", "Interleave phase", 0, 1, 0, "", kStep, WS2_LINEAR, P_PHASE, 4, 1),
     ```
   - `tests.cpp`: 159 line(s) removed, 0 added (wirescape-test vs lab); every changed line only adds or removes a MODULATABLE flag: **no (3 other hunks)**.
     hunk at wirescape-test line 5:
     ```diff
     -#include "../../engine/engine2.h"
     ```
     hunk at wirescape-test line 806:
     ```diff
     -
     -void test_mod9_stepped_hop_streams() {
     -    const auto* d = ws::Module<Spectral>::descriptor();
     -    REQUIRE(d->param_count == 16 && d->input_count == 2 && d->output_count == 1);
     -    constexpr uint32_t step = WS2_STEPPED | WS2_AUTOMATABLE;
     -    const auto& size = d->params[spectral::P_SIZE];
     -    REQUIRE(size.flags == step);
     -    REQUIRE(size.minimum == 0 && size.maximum == 3 && size.initial == 2 && size.step == 1);
     -    for (uint32_t slot : {uint32_t(spectral::P_CURVE), uint32_t(spectral::P_PITCH), uint32_t(spectral::P_PHASE)}) {
     -        const auto& p = d->params[slot];
     ... (146 more lines)
     ```
     hunk at wirescape-test line 966:
     ```diff
     -    test_mod9_stepped_hop_streams();
     -    test_mod9_engine_cables();
     ```
4. **Sidecars in wirescape-test:** presentation.json: yes; panel.json: no; presets.json: no.
   - Module ID (`spectral/dsp.h`): `sound.spectral`. In `apps/studio/public/catalogue-presentation.json`: yes. In `STOCK_PANELS` (`tools/gen_ui_catalogue.py:73`): no.
5. **Last commits touching the folder** (`git log -3`):
   - `f32de69 2026-11-28 MOD-9-spectral (#66): stepped hop modulation audit (#80)`
   - MOD-9 in the subject of a listed commit (batch B): yes.

## Not verified

- No PASS was reached for any module; none is recorded.
- The verify ran against the local path `/opt/inputs/wirescape-test`, not the public GitHub URL that `promote.py` uses by default. The commit fetch and the byte comparison are the same; the network fetch was not exercised.
- Tests (`tests.cpp`, CMake) were not run. The verify does not build them.
- `MOD-7` and `MOD-9` were matched as literal text in the commit subject only. Commit bodies and DESIGN.md text were not used.
