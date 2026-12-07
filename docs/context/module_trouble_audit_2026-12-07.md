<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Wirescape lab: which modules caused the most trouble, and why

**Type:** factual research note. Problems are stated with evidence. Solutions appear only as **suggestions** and are not decisions.
**Date:** 2026-12-07 (ET) · **Repo state:** `kalharbi11/wirescape-lab` at `7028ac4`
**Author:** Claude (cloud research session, no lab role). Four research subagents helped; the main session spot-checked key claims.

---

## 1. Summary

- **The sequencers are the most problematic category.**
  - Groove does too many jobs in one module.
  - Musical edits stop it, because many of its settings are construction config rather than live data.
  - Its Start/Stop buttons are faked with parameters.
  - Clocked modules use three different clock conventions.
  - We found **no evidence of crashes**. The tests, a sanitizer fuzz run and the issue history show none (§4).
- **OSC In, OSC Out and Monitor are problematic mainly because of the core, not the modules.** Their editors and settings logic live inside host and Studio code.
- **Delay had the most history churn.** That churn came from a click-measurement gate and from keeping state across rebuilds. The module itself is now clean.
- **The old LFO, CHAOS lite and the old basic ports** (VCO, VCF, Ladder and others) have real module-level problems. Newer modules already overlap them.
- **The Mixing and Logic sets failed checks for process reasons**, not module reasons.
- **The biggest shared cause is the core.** The core names specific modules in many places, and the registry and catalogue files are edited by hand. There is no alias table for old module IDs. A changed setting replaces the module.
  - These costs follow every module, old or new.
  - Without an alias table, a fresh module ID breaks old saved patches.

---

## 2. Method

| Source | What was done |
|---|---|
| GitHub history | All 1,564 issues and PRs (about 3 weeks of activity) were scored per module. See the scoring rules below. |
| Code scan | All 57 module folders: lines of code, ports and params, tests, realtime-safety. The core tree (engine, host, apps, tools, sdk, targets) was searched for module IDs. |
| Written record | Proposals 0001, 0005, 0011, 0014, 0023, 0026, 0038 and 0040, plus `docs/workflow/RULINGS.md`, `facts/code/*`, `facts/tests/flaky.md`, `docs/sequencer/*` and `docs/context/planner/03_PLANNER_REVIEW.md`. |
| Groove test | The module tests were built under ASan+UBSan. A fuzz run then drove the real DSP: 160 runs of 20,000 blocks on 1 and 16 channels, with random pattern swaps, start, stop, reset, mute, clock pulses and a refusing event sink. |

The history score used these rules:
- Fix words in titles count (fix, bug, crash, regression, revert, broken, click).
- So do the labels `needs/*`, `fix-round/*`, `status/blocked` and `limitation found`, PRs closed without merging, and comment counts.
- An item that names several modules is split between them.

**Evidence marks used below:**
- **[V]** The main session checked it directly in the source.
- **[R]** A subagent reported it with a file or issue reference, and the main session did not re-check it.

**Limits:**
- History covers only about three weeks.
- Module-name matching is heuristic. Generic names such as gate, clock and output are under-counted.
- Some labels are mandatory process gates, not defects. Every MIX PR got design review, for example.
- The ranking is a guide, not a measurement.

---

## 3. Ranking

| Rank | Module / family | History score* | Core code naming it† | Main problem | Main blame |
|---|---|---|---|---|---|
| 1 | **Sequencers**: Groove, plus clock conventions across Clock, Clock Div/Mult, Random and Rhythm Lanes | 13.4, 144 comments | 12, plus about 800 host lines and 2,100 Studio lines | Scope; edits stop it; faked transport; clock mismatch | **Module design**, then core |
| 2 | **OSC In / OSC Out**, plus Monitor | 18.7 / 7.0 | 49 / 46 / 36 | Editors and config inside core; gate and message bugs | **Core and Studio** |
| 3 | **Delay** | 22.6 (highest); #314 alone has 236 comments | 0 | Click-floor rulings; state across rebuilds | **Test gate and core state hand-off** |
| 4 | **LFO** (old `essentials.lfo`) | 5.9; promotion closed twice | 4, plus phase tap | Upgrade cost +123–190%; broke legacy tests | **Module** (new build); legacy tests |
| 5 | **CHAOS lite** | 12.2 | 0 | Aliasing waveforms; 27 params; overlaps LFOs | **Module** |
| 6 | **GUTTR** | 11.0 | 0 | Missing SDK features; CPU budget; probe harness | **SDK and test tools** |
| 7 | **ADSR / Function Envelope** | 10.7 / 2.6 | 3 / 3 | Test fixture too small; card-change gate; CHOKE click | **Test tools and process** |
| 8 | **Old basic ports**: VCO, VCF, Ladder, VCA, Mixer, Noise, Slew, Scale Offset, Clock | VCO 6.4, VCA 6.0, VCF 2.5 | VCO 9, VCA 4, others 1 | Sound fixes blocked by frozen references; known sound defects | **Old core decision (ABI1)**, then module |
| 9 | **MIDI / note chain**: MIDI to CV, Notes to CV, Host Keyboard, MIDI In, MIDI CC to CV, Chord | 3.1 to 6.8 | 2 / 0 / 7 / 8 / 11 / 1 | Duplicate voice allocators; device-path bugs | **Core (device and host)** |
| 10 | **Mixing set and Logic set** | 3.5 to 5.3, and about 0 | 0 | Red checks during the build-out | **Process** |

\* The weighted score described in §2. It is a relative guide only.

† "Core code naming it" counts places in production code outside the module folder that refer to this module's ID [R]. Tests, JSON data and docs are excluded. The total across all modules is 228.

**Least trouble:** blend, poly split/merge, resonator, A/B switch, sample & hold, macro oscillator, and the new CV-logic modules (compare, arithmetic, min/max, logic).

---

## 4. Sequencers (rank 1)

### 4.1 What exists
- **Groove (`sequencing.groove`)** is the only note sequencer.
  - **Module code:** about 920 lines. Its surface is 3 inputs, 18 outputs, 10 params and 1 data slot [R].
  - **Code outside the module:** about 800 host lines (config parser, data migration, validator, telemetry taps) and about 2,100 Studio lines. `GroovePane.ts` alone is 1,141 lines [R].
- **Rhythm Lanes** has four Euclidean CV lanes. It outputs CV only, so it is a modulator, not a note sequencer [R].
- **Clock** and **Clock Div/Mult** are clock sources.
- **No piano-roll module exists.** The "roll" is a Studio view of Groove's own steps [R].

### 4.2 Problems found

**P-S1. Crashes are not confirmed.** [R]
- The module tests pass under ASan+UBSan.
- The fuzz run (§2) produced no sanitizer faults and no non-finite outputs.
- None of the 67 Groove-related issues or PRs is a crash report.
- The only defect tickets are #368 (mouse wheel), #771 (stop lag) and #1249 (flaky Studio test).
- If crashes happen, they are most likely in the host or Studio path. A reproduction is needed.

**P-S2. Musical edits stop the sequencer.** [V]
- BPM, per-track speed ("divisor"), armed, mute and track count are *construction* edits (`apps/studio/src/groove/livePattern.ts:254-265`).
- Under the core rule in proposal 0005, a changed config means a new module instance. The edit therefore needs a stopped Apply and a graph reload, and the new Groove starts stopped.
- Groove's `save_state` saves only the loop count and RNG per track (`modules/groove/dsp.h:154-159`). Play position, phase and open gates cannot survive a hand-off.
- This conflicts with the owner's top goal: edits that never restart the patch (M4).
- **Blame:** the module design, which left musical fields in config, and the core, where a config change replaces the module.

**P-S3. Start, Stop, Reset and Mute are faked with parameters.** [V]
- Studio sets a param to 1, waits 60 ms with `setTimeout`, then sets it to 0, and queues repeats.
- It silently refuses the press while a document is busy or a draft is visible (`apps/studio/src/app/App.ts:1607-1625`).
- This is the structural cause of #771: stop presses were laggy, dropped or bunched together.
- A later fix added a 400 ms double-STOP inside the module (A146). Its Studio test then needed a flake fix (#1249) [R].
- **Blame:** the core and Studio, because the only command path is `setParam` and there is no momentary or event control. The module design is also to blame for building on it.

**P-S3a. An unapplied draft never plays.** [R]
- Studio keeps an editing draft separate from the applied pattern (`GrooveSession.ts:20-24`).
- **Blame:** Studio design.

**P-S4. Three incompatible clock conventions.** [R]
- In Groove, one clock pulse means one sixteenth note, and there is no ppq setting.
- Clock Div/Mult, Random and Rhythm Lanes treat a pulse as a beat and have a `clock_ppq` param.
- Clock has its own BPM and `sync`. Groove can also use its internal BPM or host tempo.
- Groove derives gate length from the last measured pulse period, so clock jitter changes gate lengths.
- A host locate does not move Groove's step position.
- **Blame:** the module builds. No shared convention was set.

**P-S5. Chords and pitch are split.** [V/R]
- Pitch CV and gate carry only the chord root. The full chord exists only on the note-event output [R].
- `notes_to_cv` defaults to 4 voices (`modules/notes_to_cv/dsp.h:21`) [V], but a Groove chord can hold 5 notes.
- If the event sink refuses a NOTE_OFF, the next NOTE_ON is not sent [R].
- **Blame:** the module design.

**P-S6. Too much in one module.** [R]
- Groove's features: 2 tracks, 8–64 steps, speeds, ties, velocity, two sample-and-hold mods, gate lengths, chords, conditions, an RNG, three tempo sources, bar-quantised queued commands, v1/v2 compatibility and telemetry.
- 8 of the 18 outputs exist only to draw the playhead in the UI.
- Its own plan (`docs/sequencer/GROOVE.md`) said not to add chords or probabilities at that stage. They were added anyway.
- **Blame:** the module design, plus scope decisions.

**P-S7. Strict schema and two data models.** [R]
- The host parser for Groove config rejects unknown keys, so a patch can fail to load.
- There are two data models: a 12 KB config and a 6 KB live pattern. A legacy v1 layout and a Studio projection sit between them.
- **Blame:** the module design and core coupling.

**P-S8. Tests sit in the wrong place.** [R]
- The module folder's own test covers little. The real behaviour tests are in `host/document/`, which needs the whole app engine.
- **Blame:** the test tools, because the module-level fixture is too limited.

### 4.3 Module vs core, for sequencers

| Module design | Core / Studio / tools |
|---|---|
| Mega-scope; fake playhead ports | Only `setParam` for commands |
| Musical fields kept in config | A config change replaces the module (0005) |
| `save_state` without play position | Host parser, migration, validator and taps keyed by Groove's ID |
| Pulse = sixteenth vs ppq elsewhere | Groove editor hard-wired into Studio (`App.ts`, `GroovePane.ts`) |
| v1 compatibility rules | Transport arrived late (TR1/TR3) |
| Chord-size vs voice-count mismatch | Module test fixture too small |

---

## 5. Other top modules

### 5.1 OSC In / OSC Out / Monitor (rank 2). Blame: core and Studio
- **Studio editor churn.**
  - The OSC In editor went through two fix rounds and design review (#1094, #1104).
  - Row labels and defaults were held for rulings (#685, #721).
- **Message loss.**
  - OSC In messages may drop in the `loadGraph` commit window (#841).
  - There was a stuck gate (#326) and enqueue refusals (#494).
- **Extra gate edge.** OSC Out raises an extra gate after `applyGraph` (#631, #635, #842).
- **Core code naming these three: 131 of the 228 references.** [R] They appear in:
  - the host config adapters and data migrations;
  - `host/sidecar/session.cpp`, at about 10 sites;
  - Studio `ModuleCard.ts`, `App.ts` and `mappings.ts`;
  - desktop IPC.
- A new module with a new ID would not avoid any of this while the core keeps the special cases.

### 5.2 Delay (rank 3). Blame: the test gate and the core state hand-off
- **Switch-click crossfades** (#314, #449, #456) needed rulings on the click floor. #456 was blocked and closed unmerged.
- **State hooks** that keep the sound across a rebuild (#503, #520, #551, #554).
- **Current code:** 818 lines, no core references, no realtime-safety issues found [R].

### 5.3 LFO (rank 4). Blame: the module build and the legacy tests
- **Cost.** [V] The upgraded LFO reads parameters and rounds `clock_ppq` and `seed` every sample. Its cost rose +123% to +190%, and 16 graph rows rose by up to +71% (`docs/workflow/RULINGS.md` A248).
- **Legacy tests.** It changed sync behaviour, which broke tests in `port_behavior_tests`, `runtime_patch_tests` and `protocol_tests`.
- **Outcome.** The promotion PRs #1042 and #1396 were closed, and the work went back to the test repo.
- **The old LFO** is sine-only and has a core telemetry phase tap.

### 5.4 CHAOS lite (rank 5). Blame: the module
- Its saw and square waves were not band-limited (proposal 0001; #428, #432; fix row S7.3, blocked until a full capture passed).
- It has 27 params and overlaps the LFO family.

### 5.5 GUTTR (rank 6). Blame: the SDK and test tools
- **Missing SDK features**, filed as four "limitation found" issues (#797–#800): telemetry channel, presets, panel accent colour and prepare-time allocation.
- **CPU probe harness.** The probe called `prepare` with no scratch memory, so GUTTR's correct refusal failed the check. This burned both fix rounds (#1051, A177).
- **CPU budget.** Its worst block is 2,261 µs against a 2,667 µs period at 16 voices (proposal 0001).

### 5.6 ADSR / Function Envelope (rank 7). Blame: test tools and process
- **Fixture size.** `dsp_fixture.h` held 6 params, and ADSR has 7 (#664).
- **Card gate.** The stock-card gate failed on an undeclared card change (#1354, A240), and the fixer pushed nothing.
- **Small blocks.** Patches without `feedback_block` could not prepare below block size 32 (#663).
- **CHOKE click** (#440, #444).

### 5.7 Old basic ports (rank 8). Blame: an old core decision, then the modules
- **Frozen references.** [V] 13 modules were compared bit-for-bit against frozen ABI1 samples, so "VCF, Ladder, ADSR CHOKE, VCO and LFO fixes are not module-local" (`proposals/0011-sound-quality-order.md:14-19`). The 13 are vco, lfo, vcf, adsr, vca, clock, function_envelope, ladder, mixer, noise, output, scale_offset and slew.
- **Known sound defects** in proposal 0001 [R]. Several were later fixed through S7.x rows.
  - VCF loses up to 12 dB at high resonance and cannot self-oscillate.
  - The Ladder resonance peak sits at 527 Hz for a 1 kHz cutoff.
  - Reverb has +15.6 dB wet makeup into a hard clamp.
  - Macro Oscillator runs at 48 kHz only.
- **Clock module.** It has no presentation file or demo, and its README says "no transport sync" while the code syncs [R].

### 5.8 MIDI / note chain (rank 9). Blame: the core device path, then overlap
- `midi_to_cv` has its own voice allocator alongside `notes_to_cv` [R].
- **Device-path bugs:** an owner Windows pitch/gate issue (#724), a MIDI renderer UMP gap and singleton rejection (#719, #722).
- **CPU probe:** it could not drive Chord without a unique graph config (#718).

### 5.9 Mixing set and Logic set (rank 10). Blame: process
- **Stub baselines.** Nine stub modules were merged first. Each real DSP PR was then compared with its own stub, which showed +174% to +1,858% "regressions". About 35% of 51 PR-hours went to waiting (`proposals/0040-production-window-review.md`).
- **Other reds:**
  - `main` turned red from a folder-order pin;
  - the declared-slot cap held only 3 modules;
  - hosted fixers had no network for a dependency, so they could not build (#1381, #1498, #1500).
- **No module bugs** were found to explain the red checks.

---

## 6. Causes that affect many modules

### 6.1 Core and engine
| # | Problem | Evidence | Effect |
|---|---|---|---|
| C1 | Core code names specific modules: 228 production references [R], against 38 counted on 2026-11-16 in proposal 0009. 77% come from 7 modules: osc_in, osc_out, monitor, output, groove, midi_cc_to_cv and vco. | Hotspots listed below this table | Fixing or replacing those modules means editing the core |
| C2 | A changed config makes a new module instance | proposal 0005; proposal 0001 "Too much is config" | Edits restart sequencers, envelopes and held notes |
| C3 | **No alias table for retired or renamed module IDs.** It was planned in proposal 0014 [R]. [V] No alias code was found in host, engine control or Studio source. | proposal 0014; code search | A fresh ID for an existing module breaks every saved patch that uses the old ID |
| C4 | Commands can only be parameters | `App.ts:1607-1625` [V] | Buttons are fragile (sequencers) |
| C5 | Frozen ABI1 bit-compare | 0011:14-19 [V] | Sound fixes were blocked in 13 modules. The owner relaxed the rule for bundled patches on 2026-11-16 |

The hotspots for C1 [R]:
- `host/document/runtime_module_config.h` (546 lines of per-module adapters);
- `host/document/io_data_migration.h`;
- `host/document/telemetry_taps.h:119-129`;
- `host/sidecar/session.cpp`;
- `engine/control/app_engine.cpp:147,260`;
- `targets/web/web_engine.cpp`, which duplicates session logic.

### 6.2 Studio app
| # | Problem | Evidence | Effect |
|---|---|---|---|
| U1 | Module editors live in Studio code: Groove, OSC In/Out, Monitor | `GroovePane.ts` (1,141 lines); `ModuleCard.ts`; `App.ts`; `mappings.ts` [R] | UI work for a module means editing the app |
| U2 | A closed set of pane kinds: each new kind edits three TypeScript places | proposal 0001 [R] | Panel cost per module |
| U3 | `FakeEngine.ts` copies module behaviour in TypeScript | code scan [R] | A second implementation to keep in step |

### 6.3 Registry and catalogue tooling
| # | Problem | Evidence | Effect |
|---|---|---|---|
| T1 | A new module edits about 7 hand-kept files (listed below) | `docs/MODULE_BUILD_GUIDE.md` step 3 [R] | Merge conflicts; a catalogue PR blocked every other one; a rename is very costly |
| T2 | Hand-edited `catalogue-presentation.json` | proposal 0026 [R] | Two promotion PRs always conflicted |

The hand-kept files for T1: module sets, promotion pins, S0 catalogue and its provenance, known IDs, the descriptor inventory, the Studio catalogue and the patch guide.

### 6.4 Test tools
| # | Problem | Evidence | Effect |
|---|---|---|---|
| H1 | The test fixture had room for 6 params only | #664; Rhythm Lanes needed its own fixture | Red checks for larger modules |
| H2 | Catalogue-sync tests drift by construction | #652; planner review | Every new module turned the full suite red |
| H3 | The CPU probe gave no prepare scratch | #1051, A177 | GUTTR failed for a correct behaviour |
| H4 | Chronic flaky tests: `groove-stop-presses`, Windows `abi2_sidecar_audio_recovery`, the protocol edit soak | `facts/tests/flaky.md` [R] | Unrelated red on many PRs |

### 6.5 Module builds
| # | Problem | Evidence |
|---|---|---|
| M1 | Too much in one module: Groove, CHAOS lite (27 params), GUTTR (its own voice handling and clock) | §4, §5 |
| M2 | Per-sample parameter reads and double-precision math | LFO (A248); 78 per-sample libm sites (`facts/code/per_sample_math.md`) [R] |
| M3 | 25 copied DSP helpers instead of shared ones (listed below) | `facts/code/module_coupling.md` [R] |
| M4 | No shared conventions between sibling modules: clock ppq, voice counts | §4 P-S4, P-S5 |
| M5 | Musical state in config; `save_state` that omits playback position | §4 P-S2 |

The copied helpers in M3 include tan prewarp in 6 places, xorshift copied while `ws::Random` exists, 5 ms smoothing in about 10 modules, and private `beat_clock.h` copies.

### 6.6 Process
| # | Problem | Evidence |
|---|---|---|
| W1 | Stub-first scaffolding, then comparing against the stub | 0040 |
| W2 | Hosted builders and fixers could not build natively; fixers were started on reds they could not fix within their paths | 0040, #1381, #1496 |
| W3 | Heavy process share: 72% of commits were process-only at one review | proposal 0023 H6 [R] |

### 6.7 Overall blame (qualitative)
- **Core, Studio and tools (C1–C4, U1–U3, T1–T2, H1–H3)** explain most of the *repeated* cost. They hit old and new modules alike, and they are why fixes spread outside the module folder.
- **Module builds (M1–M5)** explain the *behaviour* problems users notice: sequencer stops, aliasing, LFO cost, sound defects.
- **Process (W1–W3)** explains most of the red checks on the Mixing and Logic sets.

---

## 7. Overlap between old and new modules

| Older module | Overlaps with | Observation |
|---|---|---|
| lfo (48 lines, sine only) | new multi-shape LFO, function_envelope, chaos_lite | The old one has core references |
| scale_offset (19 lines) | quantizer, scale module | The old one is trivial |
| random, noise | sample_hold, new random | Overlapping jobs |
| vca, mixer | quad_vca, blend, mix_filter | Four gain and mix stages |
| vcf, ladder | mix_filter, eq, resonator | Old ports with known response defects |
| clock | clock_divmult, transport | Different clock conventions |
| midi_to_cv | notes_to_cv + midi_in | Duplicate voice allocator |
| macro, midi_cc_to_cv, osc_in | — | All three are mapping sources, hand-listed in Studio `mappings.ts:13` |

---

## 8. Suggestions (not decisions)

These follow from the problems above. None is a ruling, and each needs its own design decision.

**For a "fresh module, new ID" approach:**
- **S1.** Before replacing modules, consider building an **alias or migration table for old IDs** (C3). Without one, old saved patches break.
  - Alternatively, keep old modules frozen and hidden, but still loadable.
- **S2.** Consider **generated registration** in place of the hand-kept files (T1). Otherwise each new module repeats the catalogue cost.
- **S3.** Consider requiring new modules to **declare their needs** (config, editor, telemetry, I/O) instead of the core checking their ID (C1).

**For sequencers:**
- **S4.** Consider splitting Groove's jobs into smaller focused modules:
  - a note step sequencer;
  - a clip or piano-roll player;
  - a trigger or drum sequencer;
  - probability and conditions as an option or a separate modifier.
- **S5.** Consider a rule that **every musical field is live data**: nothing that changes while playing lives in config (P-S2, C2).
- **S6.** Consider **one clock convention** for all clocked modules, for example pulses plus a `ppq` param (P-S4).
- **S7.** Consider **momentary or event controls** for Start, Stop and Reset instead of 1-then-0 params (P-S3, C4).
- **S8.** Consider drawing the playhead from module readouts (proposal 0029) instead of fake output ports, and moving editors into module-owned panels (proposal 0015).
- **S9.** Before treating Groove as crashing, **collect a reproduction**: OS, patch, and the steps.

**For other modules:**
- **S10.** OSC In/Out and Monitor: consider moving their logic out of the core first (S3). A new ID alone does not remove the core references.
- **S11.** Old LFO, CHAOS lite, Scale Offset, the old Random and Noise, and the old filters: consider replacing them with the newer overlapping modules and freezing the old ones.
- **S12.** Delay, the Mixing set and the Logic set: the evidence does not point to a rebuild. Their trouble was the test gate and the process.

**Possible conflict with current docs:**
- `docs/sequencer/README.md:16` [V] says: "Do not add a speculative universal sequencer framework now."
- A split into focused modules does not conflict with that line.
- A shared clock and command convention probably needs an explicit design decision.

---

## 9. Open questions
1. Groove crashes: what platform, which patch, and which steps reproduce them?
2. Should old module IDs stay loadable when a replacement module ships, through aliases or frozen copies?
3. Which shared conventions should new sequencers follow: clock ppq, commands, live data?
