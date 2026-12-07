<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Module trouble audit (2026-12-07)

This is a research note for the owner, not a ruling. It answers four questions:
- Which modules caused the most fixes, rework and failed gates?
- Why did they?
- Was the cause in the module or in the core (engine, host, Studio, tooling, process)?
- Which modules are candidates for a fresh build under a new ID?

It does not choose replacements. Treat it as input for a later Architect or owner decision.

## Sources
- All 1,564 issues and PRs of this repo, scored per module. The scoring:
  - Points come from fix words in titles, the `needs/*`, `fix-round/*`, `status/blocked` and `limitation found` labels, closed-unmerged PRs, and comment counts.
  - An item that names several modules is split between them.
- A code scan of all 57 module folders and the core tree, at `7028ac4`.
- The project's own record: proposals 0001, 0011, 0023, 0026, 0038 and 0040; `docs/workflow/RULINGS.md`; `facts/code/*`; `facts/tests/flaky.md`; `docs/context/planner/03_PLANNER_REVIEW.md`.
- A sequencer deep-dive. It included a fuzz run of the real Groove DSP under ASan+UBSan: 160 runs of 20k blocks, with random pattern swaps, transport edges and clock pulses.

**Caveats:**
- History covers about three weeks.
- Name matching is heuristic. Generic names such as gate, clock and output are under-counted.
- Some label hits are mandatory process gates, not defects. Design review on every MIX PR is one example.
- Ranks 1-6 rest on real engineering churn: rulings, closed-unmerged PRs and hundreds of comments. They do not rest on label counts.

---

## 1. Ranking: where the trouble was

Groove ranks first because of the owner's own report and its size, not its history score. Tier A holds the rebuild candidates; tier C needs no rebuild.

| # | Module / family | History score | Core hard-code hits | Main cause | Where the cause lives |
|---|---|---|---|---|---|
| 1 | **Sequencers: Groove** (+ clock conventions across Clock, Clock Div/Mult, Random, Rhythm Lanes) | 13.4 (3rd), 144 comments | 12 + ~800 host lines + ~2,100 Studio lines | Mega-module; edits restart it; transport faked with params; 3 clock conventions | **Both**, mostly module design |
| 2 | **OSC In / OSC Out** (+ Monitor) | 18.7 (2nd) / 7.0 | **49 / 46 / 36** (57% of all core hits) | Editors and config live in core; gate-edge and message-loss bugs | **Core** |
| 3 | **Delay** | **22.6 (1st)**, 236 comments on #314 | 0 | M7 switch-click floor rulings; state across rebuilds | Gate metric + core state hand-off; module now clean |
| 4 | **LFO** (old essentials.lfo) | 5.9; promotion closed unmerged twice | 4 + phase tap | Upgraded LFO broke legacy tests and cost (+123-190%); sent back (A248) | Module (per-sample param reads) + legacy tests |
| 5 | **CHAOS lite** | 12.2 | 0 | Naive saw/square aliasing (S7.3), 27 params, overlaps LFO family | Module |
| 6 | **GUTTR** | 11.0 | 0 | SDK gaps (4 "limitation found"), prepare-scratch, CPU budget | **Core/SDK + harness** |
| 7 | **ADSR / Function Envelope** | 10.7 / 2.6 | 3 / 3 | Fixtures hard-code 6 params; stock-card gate; CHOKE click | **Harness/process** |
| 8 | **Old essentials ports** (vco, vcf, ladder, vca, mixer, noise, slew, scale_offset, clock) | vco 6.4, vca 6.0, vcf 2.5 | vco 9, vca 4, others 1 | Bit-frozen ABI1 goldens blocked sound fixes; core special cases; tests only central | Mixed; old decisions |
| 9 | **MIDI / note chain** (midi_to_cv, notes_to_cv, host_keyboard, midi_in, midi_cc_to_cv, chord) | host_keyboard 3.1, chord 6.8 | 2 / 0 / 7 / 8 / 11 / 1 | Duplicate voice allocators; Windows pitch/gate #724; CPU-probe could not drive Chord | Core (device/host) + overlap |
| 10 | **Mixing set** (compressor, limiter, gate, eq, …) and **Logic set** | MIX 3.5-5.3; Logic ~0 | 0 | Reds came from process: stub baselines, declared-slot cap, `main` red, no network for fixers | **Process**; modules are fine |

**Least trouble:** blend, poly_split/merge, resonator, ab_switch, sample_hold, macro_oscillator, and the new CV-logic set. They are not rebuild candidates.

---

## 2. Sequencers in detail

**Crash claim.** No crash evidence was found:
- The Groove module tests pass under ASan+UBSan.
- The fuzz run found no faults and no non-finite outputs.
- None of the 67 Groove issues is a crash report.

The likely sources are the host or Studio path, or a case the fuzz run did not reach. **A repro is needed:** OS, patch, and what was pressed. Until then, the evidence shows the failures below ("feels broken"), not crashes.

### What goes wrong
1. **Edits restart or stop it.**
   - `bpm`, per-track speed, armed, mute and track count are construction config, not live data (`apps/studio/src/groove/livePattern.ts:254-265`).
   - Under 0005, a config change means a new instance, which needs a stopped Apply and a graph reload.
   - `save_state` keeps only loop count and RNG (`modules/groove/dsp.h:154`). Play position, phase and gates cannot survive a hand-off.
   - This is a direct hit on M4.
2. **Transport is faked with parameters.**
   - Start, stop, reset and mute are 10 params read as rising edges.
   - Studio sends 1, waits 60 ms with `setTimeout`, then sends 0 (`apps/studio/src/app/App.ts:~1607-1625`). It silently drops the press while a document is busy or a draft is visible.
   - This is the root of #771 (laggy, dropped and bunched stop presses). A146 then added a 400 ms double-STOP on top.
3. **Three clock conventions.**
   - Groove treats one pulse as a sixteenth, with no ppq setting.
   - Clock Div/Mult, Random and Rhythm Lanes treat one pulse as a beat, with `clock_ppq`.
   - Clock has its own BPM and `sync`. Groove has internal BPM, host tempo or external clock.
   - With an external clock, gate length comes from the last pulse period, so jitter changes gate lengths.
   - A host locate does not move the step position.
4. **Chord and pitch split.**
   - Pitch CV carries only the root. Chords exist only on the note-event port.
   - `notes_to_cv` defaults to 4 voices, but Groove chords have up to 5 notes.
   - A refused NOTE_OFF blocks the next NOTE_ON (`dsp.h:335`).
5. **Strict schema.**
   - Any unknown Groove key rejects the whole graph load (`host/document/runtime_module_config.h:102-215`).
   - There are two data models: a 12 KB Config and a 6 KB LivePattern. A legacy v1 POD and a UI projection sit between them.
6. **Scope creep.**
   - One module does two tracks, steps 8-64, speeds, ties, velocity, two S&H mods, gate lengths, chords, conditions, RNG, three tempo sources, queued bar-boundary commands, v1/v2 compatibility and telemetry.
   - It has 18 outputs, 8 of which are fake ports used only to draw the playhead.
   - GROOVE.md said not to add chords and conditions in S1. They were added anyway.
7. **Cost spread.**
   - About 920 module lines, about 800 host lines (parser, migration, validator, taps), about 2,100 Studio lines (`GroovePane.ts` alone is 1,141) and about 1,900 lines of Studio tests.
   - The real behaviour tests live in `host/document/`, not in the module folder.

**Rhythm Lanes** is a CV modulator, not a note sequencer. **There is no piano-roll module.** The "roll" is a Studio view of Groove's steps (`GroovePane.renderRoll`).

### Module vs core, for sequencers
- **Module-local:**
  - mega-scope;
  - the musical fields that stayed in config;
  - `save_state` that omits playback position;
  - commands built as params;
  - fake playhead ports;
  - the pulse = sixteenth convention;
  - the v1 compatibility rules.
- **Core:**
  - the only command path is `setParam`, so there is no momentary command or event input;
  - a config change replaces the module (0005);
  - the host parser, migration and validator are keyed by module ID;
  - the Groove editor is hard-wired into `App.ts` instead of a module-owned panel;
  - transport arrived late (TR1/TR3);
  - test fixtures are too small for many params.

### What the evidence points to (not new research)
- Split by job, each module small and fully live-editable:
  - a note step sequencer;
  - a clip / piano-roll player;
  - a trigger / drum sequencer;
  - per-module probability and condition add-ons, or a separate modifier module.
- Every musical field goes in live data. Nothing that changes while playing stays in config.
- One clock convention for every clocked module, for example pulses plus a `ppq` param.
- Transport as momentary controls or event inputs, not 1-then-0 params.
- Playhead from readouts (0029), not fake ports.
- Editors as module-owned panels (0015 / M12), not Studio code.

`docs/sequencer/README.md:16` forbids a "universal sequencer framework now". A split into focused modules does not conflict with that, but a shared clock and command convention needs an Architect ruling.

---

## 3. Other top modules: what kept going wrong

- **OSC In / Out, Monitor.**
  - Studio editor churn: SC6/C-2b went through #1094 and #1104 with design review and two fix rounds.
  - Row labels and defaults were Architect-held (#685, #721).
  - Message loss in the `loadGraph` commit window (#841), and a stuck gate (#326).
  - OSC Out raises an extra gate edge after `applyGraph` (#631, #635, #842).
  - Almost all of it sits in core: `runtime_module_config.h`, `io_data_migration.h`, `session.cpp` (about 10 sites), `ModuleCard.ts`, `App.ts`, `mappings.ts`, desktop IPC. **A new module ID alone fixes nothing here. The core has to stop special-casing them.**
- **Delay.**
  - M7 S7.6 switch crossfades: #314, #449, #456. #456 was blocked on an exact-row ruling and closed.
  - State hooks so a rebuild keeps the sound: #503, #520, #551, #554.
  - The module is now 818 clean lines with no core hits. The churn came from the click metric and state hand-off. **Low rebuild value.**
- **LFO.**
  - The new LFO reads params and rounds `clock_ppq` and `seed` every sample: +123% to +190% cost (#1396, A248).
  - It broke the legacy `port_behavior`, `runtime_patch` and `protocol` tests.
  - The old LFO is sine-only and has a core phase tap.
  - **Strong candidate for a fresh ID.** Keep the old one frozen for old patches.
- **CHAOS lite.** Aliasing (#428, #432, S7.3), blocked on a full capture. It has 27 params and overlaps the LFO family.
- **GUTTR.**
  - Telemetry channel, presets, accent colour and prepare-time allocation were all missing SDK features (#797-#800).
  - The CPU probe called `prepare` with no scratch (A177, #1051), which burned both fix rounds.
  - Its worst block is 2,261 µs against a 2,667 µs period.
  - Most of the trouble was **SDK/harness**.
- **ADSR.**
  - `dsp_fixture.h` holds 6 params, but ADSR has 7 (#664).
  - The stock-card gate failed on an undeclared card change (#1354, A240).
  - Patches without `feedback_block` failed below block size 32 (#663).
  - CHOKE click (#440, #444).
  - Mostly **harness and process**.
- **Old essentials ports.**
  - 13 modules were bit-compared against frozen ABI1 samples, so VCF, Ladder, ADSR, VCO and LFO fixes "are not module-local" (0011:14-19).
  - Known sound defects from 0001:
    - VCF loses up to 12 dB and cannot self-oscillate;
    - the Ladder peak sits at 527 Hz for a 1 kHz cutoff;
    - Reverb has +15.6 dB makeup into a hard clamp;
    - Macro Oscillator runs at 48 kHz only.
  - Several were fixed through S7.x rows.
  - `essentials.clock` has no presentation.json or demo, and its README says "no transport sync" while the code syncs.
- **MIDI / note chain.**
  - `midi_to_cv` has its own voice allocator alongside `notes_to_cv`.
  - Owner Windows pitch/gate issue #724.
  - The MIDI renderer UMP gap and singleton rejection (#719, #722).

---

## 4. Root causes: module build vs core

### Core, engine, tooling and process (a new module does not escape these)
1. **Module IDs in core code.** There are 228 logic hits; 0009 counted 38 on 2026-11-16, so the count has grown. 77% of them belong to 7 modules: osc_in, osc_out, monitor, output, groove, midi_cc_to_cv and vco. Hotspots:
   - `host/document/runtime_module_config.h` (546 lines of per-ID adapters);
   - `io_data_migration.h`;
   - `telemetry_taps.h:119-129`;
   - `host/sidecar/session.cpp`;
   - `engine/control/app_engine.cpp:147,260`;
   - `targets/web/web_engine.cpp` (a duplicate of session logic);
   - Studio `ModuleCard.ts`, `App.ts`, `mappings.ts`, `PanelBuilder.ts`, `PatchDoc.ts`;
   - `tools/gen_ui_catalogue.py:74-79`.
2. **A config change creates a new instance (0005).** Any module with musical settings in config restarts on edit. Groove steps, CC rows and OSC rows were all config blobs. Live data slots came later, and only part of the data moved.
3. **No alias table.** 0014:100 planned one, but none exists in host, engine or Studio. **A fresh ID for an existing module breaks every saved patch that uses the old ID** unless an alias or migration is built first. This is the most important prerequisite for the "new ID instead of fix" plan.
4. **Hand-kept registry and catalogue.** A new module still touches about 7 files:
   - `module_sets.json`;
   - `promotion_pins.json`;
   - `s0_catalogue.ndjson` and its provenance;
   - `known_module_ids.txt`;
   - `descriptor_inventory.json`;
   - the Studio catalogue;
   - `PATCH_DESIGNER_GUIDE.md`.

   A rename touches all of those, plus starters, `curated.ts`, `FakeEngine.ts` (a second TypeScript implementation of module behaviour), the bench sets, example patches and goldens.
5. **Frozen goldens.**
   - ABI1 bit-compare blocked sound fixes until the owner relaxed it on 2026-11-16.
   - Structural PRs still treat any golden difference as a defect.
6. **Commands only through `setParam`.** There are no momentary or event controls. This hits every sequencer and transport-style button.
7. **Editors built into Studio** (Groove, OSC) instead of module-owned panels. A closed set of pane kinds means each new kind edits three TypeScript places.
8. **Test harness limits.**
   - The fixture holds 6 params.
   - The CPU probe had no prepare scratch.
   - Catalogue-sync CTests drift by construction, so every new module turned T2 red (#652).
   - Flaky tests: `groove-stop-presses`, `abi2_sidecar_audio_recovery` on Windows, the protocol edit soak.
9. **Process.**
   - The stub-scaffold-then-compare plan (MIX-0, LOGIC-0) produced +174% to +1,858% "regressions" and about 35% of 51 PR-hours spent waiting.
   - Hosted fixers could not build natively.
   - 72% of commits were process-only (0023 H6).

### Module build (a fresh build fixes these)
1. **Scope too wide in one module** (Groove, CHAOS lite with 27 params, GUTTR with its own voice handling and clock).
2. **Per-sample parameter reads and per-sample double libm calls** (LFO A248; 78 sites in `facts/code/per_sample_math.md`).
3. **Naive DSP in old ports:** unbandlimited CHAOS waves, VCF/Ladder response, the Reverb makeup clamp, rate hard-coding.
4. **25 copied DSP helpers** instead of shared ones:
   - tan prewarp in 6 places;
   - xorshift copied while `ws::Random` exists;
   - 5 ms smoothing in about 10 modules;
   - private `beat_clock.h` copies.

   `ws::LinearRamp` and `tan_small` have no users.
5. **Inconsistent conventions between sibling modules:** clock ppq, and voice counts.
6. **Musical state kept in config, and `save_state` that leaves out playback state.**

---

## 5. Overlap: fresh modules could replace, not fix

| Old | Newer or overlapping | Note |
|---|---|---|
| lfo (48 lines, sine) | new complex LFO, function_envelope, chaos_lite | Freeze the old one for old patches |
| scale_offset (19 lines) | quantizer, scale module | The old port is trivial |
| random / noise | sample_hold, new random | Merge the jobs |
| vca / mixer | quad_vca, blend, mix_filter | Four gain and mix stages |
| vcf / ladder | mix_filter, eq, resonator | Old ABI1 ports with known response bugs |
| clock | clock_divmult, transport | Pick one clock convention |
| midi_to_cv | notes_to_cv + midi_in | Duplicate voice allocator |
| macro / midi_cc_to_cv / osc_in | — | All three are mapping sources, hand-listed in `mappings.ts:13` |

---

## 6. Suggested order before rebuilding (for a later decision)

1. **Core prerequisites, so that new IDs are cheap and safe:**
   - an alias and migration table for retired IDs;
   - generated registration, so no hand-kept lists;
   - momentary command and event controls;
   - the rule "musical state is live data";
   - module-owned panels;
   - a shared clock convention.

   Without these, each fresh module repeats the old costs.
2. **Sequencers.** Split Groove into focused modules on the prerequisites above. Freeze `sequencing.groove` for old patches. Get the crash repro first.
3. **OSC and Monitor.** Move them out of core into module-declared capabilities. A new ID does not help until that is done.
4. **LFO, CHAOS lite, scale_offset, the old random/noise and the old filters.** Replace them with the new modules under new IDs and freeze the old ones.
5. **Leave alone:** Delay (now clean), the Mixing set and the Logic set. Their trouble was process.
