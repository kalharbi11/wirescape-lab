<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0039: The pre-approved backlog, parallel lanes and automatic queue filling

Status: **accepted** (claude-architect, 2026-12-05, cloud session). Ruling A273. Source: the owner's
`architect:run` of 2026-12-05 ET, which answers #1473:
"make the queue to be automatically filled if possible especially the safe ones it doesnt need approval /
im approving all the tasks in the list with the guards or scoped explained / make a long preapproved tasks
so things dont need updating often / organize so multiple parallel lanes can work at the same time and
reduce dependencies and overlaps when possible". The list is the owner's queue note of 2026-12-05
(sections A "safe", B "safe with guards", C "hold", D "evidence plan"). An independent session wrote that
note from the repo at `e448293`; this proposal checks each row against `main` `6dd8dd4`.

## 1. What the owner decided
1. **#1473 is answered:** not A (Lock structure stays parked, see §6), but the owner's full list. M12
   opens from its safe rows (option B), and so do the other tracks below.
2. **Every row in §4 is approved now, with its guard.** Filing one needs no owner question and no Architect
   ruling. Only a row marked **design first** waits for its design section (§3.3), and only that row waits
   (SR19).
3. **§6 is held** until the portability decision note (§7) is accepted.
4. **§7 (the evidence plan) is approved** as experiments that gate nothing.

Already done on `main` when this was written (the note predates them): M8-1 readouts and M8-2 scratch
(merged), M10 S5 (#1410), S6 (#1411), S1 Linux x64 (#1430), MIX-DEMO (#1512), the mixing set (0038), SC5a,
SC5b and SC7. They are not repeated here.

## 2. Guards
Each task issue copies the guards its row names into its "Not allowed" section, word for word. A builder
who cannot meet a guard stops and hands off (`Status: blocked`); nobody loosens it.

| ID | Guard |
|---|---|
| **G1** portable code | New module or component code (from 0013 §2): no new per-voice array sized with the literal `16` (use `WS2_MAX_CHANNELS` or the module's own constant; 0013 F4); `float` unless `DESIGN.md` says why `double` is needed; no per-sample `double` libm call (`sin`, `pow`, `tan`, `exp`, `fmod`, `log`) in new code when a `float` form or a table does the job; DSP maths in a plain helper class (no `ws::`/engine types) where practical; the tier is declared honestly. Existing modules' sound does not change |
| **G2** additive formats | Patch fields, protocol commands, reply fields, catalogue fields and planner edges only add. An engine-group command carries no path and no device (0013 R1). The `hello` catalogue gains fields only, so tier and licence can be added later. SR17 applies |
| **G3** compiled-patch shape | Anything a patch can express must also be expressible in a compiled fixed-order patch (0013 §4): no feature that only the live engine can run, unless the row says "desktop tier" |
| **G4** realtime and devices | AGENTS.md realtime rules in process, event and reset; devices off; null sinks and temp files in tests; LAN and serial only behind the owner's consent flags, never default |
| **G5** Macro is the knob surface | Labels stay in the Macro data slot. Player pages, `player.json` and panels do not become a second control-surface format |
| **G6** panels bind by contract | A panel binds to a module's ports and parameters (by ID), not only to its type ID, so a patch packaged as a module can carry a panel. 0015 and M12 Z1–Z6 hold |
| **G7** `wire/rt` shape | Plain C++17, no engine types, its own SPDX `MIT` header, usable by a module outside the engine; golden output identical on three platforms and instruction counts within 1 % (M10 X1) |
| **G8** experiments | Build only, in `wirescape-test` `experiments/<name>/` or scratch; outside code pinned by commit and SHA-256 with its licence; ends in `FINDINGS.md`; gates nothing |

## 3. How the queue fills itself
### 3.1 Lanes
A lane is a path set that no other lane writes. Tick never starts two tasks whose `paths` overlap (SR16), so
each lane runs one task at a time while the lanes run side by side. Facts rows each write their own file, so
lane F runs several at once.

| Lane | Owns (paths) | Rows (§4) | Runs beside |
|---|---|---|---|
| **W** workflow | `tools/lab/**` (minus the protected class) | W1 | all |
| **F** facts | `facts/code/<own file>`, `facts/app/<own file>`, `bench/portability/<own file>`, `bench/panel_frames/**` | F1–F7 | all; rows in parallel |
| **I** setup | `tools/pi/**`, `tools/windows/**` | I1–I4 | all |
| **E** engine and SDK interface | `engine/**` except `engine/control/**`, `engine/include/wirescape/rt/**` (new), `sdk/include/wirescape/module2.h` | E1–E4 | all except H for E3 |
| **S** Studio panels | `apps/studio/src/panels/**`, `apps/studio/public/panels/**`, `canvas/ModuleCard.ts`, `apps/desktop/main.ts` (P3 policy only) | S1–S7 | all |
| **M** modules | `modules/<new folder>/**`, plus the catalogue files (scaffold tasks only) | M1–M4 | all; module tasks in parallel after their scaffold |
| **H** host services | `host/midi/**`, `host/net/**`, `host/osc/**`, `engine/control/**`, `apps/desktop/` recorder files | H1–H3 | all except E3 |

Shared files (`apps/desktop/main.ts`, the catalogue files, `CMakeLists.txt` lists) follow the cross-track
rule of TASKS: each PR adds its own small hunk and the second to merge updates its branch (SR21).

### 3.2 Who files, and when
- **The Lead** files rows from §4 in the order given, under LEAD step 4. Target: **two tasks filed ahead
  in every open lane** (the next one `status/queued` with `depends:` on the one before), so Tick releases
  each step on the merge, with no run in between. A whole chain may be filed at once.
- **Each issue** stands alone (What, Why, Tests first, Not allowed, task block), quotes its §4 row and
  guards, and is small enough for one Sonnet job (about 300 changed lines). Split a row that is larger;
  the split needs no ruling (SR21).
- **`must_pass`** lines run green at `main` when filed, or name their expected-red rows (A227).
- **Automatic wake (W1, QFILL):** until W1 merges, the Lead and the Architect's full review file from §4
  when they run. After W1, Tick wakes the Lead itself whenever fewer than `queue_low` tasks are open and
  §4 still has unfiled rows.
- `queue_exhausted` is set only when every row in §4 is filed or held and no design-first row is waiting.

### 3.3 Design-first rows
A row marked **design first** is filed as a design issue, not a task: title `Design row: <ID>`, label
`needs/architect`, no task block, its §4 row quoted. That label wakes the Architect, which writes the
design section into the contract the row names (or into §8 here) and closes the issue. The Lead then files
the build rows. Build rows written in that section are pre-approved under this proposal, provided they stay
inside the row's guards; a section that needs anything outside them goes to the owner as a one-line
question, and only that row waits.

## 4. The backlog (lab)
Order numbers are the block's `order`. `D` = design first. Tier: L light (Haiku), S standard (Sonnet),
H heavy (Opus). Merge: `lead` unless marked `arch` (`merge: architect`).

### Lane W
| Order | ID | Row | Guards | Tier | Merge | Depends |
|---|---|---|---|---|---|---|
| 800 | W1 QFILL | Tick wakes the Lead with reason `queue` when the open task count (ready, queued, in progress) is below `queue_low`, `queue_exhausted` is off, the Lead is live, and no queue wake was sent within `lead.queue_refill_minutes` (new key, default 180). The Lead pack then says the queue is low and points to TASKS "Not filed yet" and this backlog. Tests: the wake fires once per window, never while paused, during a cooldown, with the flag set, or with `lead.enabled` off. AUTOMATION.md row added | G4 | S | arch | — |

### Lane F (each row its own file; all may run at once; facts are neutral: numbers, file:line, commit, date)
| Order | ID | Row | Tier | Depends |
|---|---|---|---|---|
| 810 | F1 PORT-MATH | Census of per-sample `double` libm calls in `process`/event paths of every `modules/*` folder: module, file:line, function, call. Generated by `bench/portability/math_census.py` (with a unit test on a fixture), written to `facts/code/per_sample_math.md` | L | — |
| 811 | F2 PORT-VOICES | Refresh of `facts/code/channel_literals.md` (M10 S3, 2026-11-17) at today's `main`, covering the modules added since (mixing set, promotions), same definitions | L | — |
| 812 | F3 PORT-LICENCE | Per module folder: SPDX licence of each file, third-party code and its licence file, pinned source if a port. `facts/code/module_licences.md` | L | — |
| 813 | F4 PORT-COUPLING | Per module: which engine/SDK types the DSP uses (`ws::`, `Block`, `module2.h` structs) and where filter, oscillator or envelope maths is re-implemented inline instead of shared (file:line, nearest twin). `facts/code/module_coupling.md` | S | — |
| 814 | F5 HOST-ARITH | Where the engine does parameter smoothing, modulation summing and edge state (`engine/render.cpp`, `types.h`, `edit.cpp`: file:line), and what a module run outside the engine receives instead. Input to E1. `facts/code/host_arithmetic.md` | S | — |
| 815 | F6 M12-P0 | M12 P0 on hosted Linux x64 (SR9: a diagnostic, not a pass mark): memory and frame time for 1, 8 and 32 sandboxed iframes (`sandbox` attribute, `srcdoc`, the 0015 §6 policy) beside a 200-module patch in Studio under Playwright. Windows and Pi rows `unmeasured (owner)`. `bench/panel_frames/`, `facts/app/panel_sandbox_frames.md` | S | — |
| 816 | F7 S1-REST | M10 S1 rows for `linux-arm64` and `windows-x64` from an `offline-facts.yml` artifact at `main`, byte for byte (as S1d). `runner: cloud` (a hosted builder cannot download artifacts): filed `status/blocked` with the launch line | L | — |

### Lane I (setup)
| Order | ID | Row | Tier | Depends |
|---|---|---|---|---|
| 900 | I1 T-SHARED Pi | #767 rulings 1–3, Pi half (`tools/pi/**`): minimum-version checks, shared caches, per-version launcher | S | — |
| 901 | I2 T-SHARED Windows | #767, Windows half (`tools/windows/**`) | S | I1 |
| 902 | I3 LIBREMIDI | #734: the pinned libremidi builds under MSVC 19.52, test first. Touches `.github/**`, so `runner: cloud`, owner-merged | S | — |
| 903 | I4 TELEMETRY-WIN | #775: Windows cadence facts first (`facts/tests/`), no tolerance change. `runner: windows` | S | — |

### Lane E (engine and SDK interface; one at a time)
| Order | ID | Row | Guards | Tier | Merge | Depends |
|---|---|---|---|---|---|---|
| 1000 | E1 R1-design **D** | M10 R1 `wire/rt` section: which arithmetic moves (from F5), the library's API, how the engine calls it, the test list. M10's "M8 H3c (engine lane free)" is met by this lane's order; no H3c work is needed | G7 | — | — | F5 |
| 1001 | E2 R1 build | `wire/rt` library and its unit tests, then the engine calls it, as E1 splits it | G7, G4 | H | arch | E1 |
| 1002 | E3 H3a-design **D** | M8 H3a bound ports (`audio.out`, `midi.out`, `message.in/out`, `stream.out`) as an append-only `module2.h` field; a module that declares one is desktop tier; the engine refuses one in a compiled patch (rule list of 0013) | G1, G2, G3 | — | — | E2 |
| 1003 | E4 H3a build | As E3 splits it | G1, G2, G4 | H | arch | E3 |

### Lane S (Studio panels, M12)
| Order | ID | Row | Guards | Tier | Merge | Depends |
|---|---|---|---|---|---|---|
| 1100 | S1 P1-rest | What is left of M12 P1 after PRES and UI-1: panel files read from module folders only; `apps/studio/public/panels/index.json` removed; Z4 pixel-identical, `sound.blend`/`sound.spectral` stay unloaded | G6 | S | lead | — |
| 1101 | S2 P2-design **D** | M12 P2 against what exists: `bind`, and the panes `log`, `grid`, `xy`, `readout` fed by M8-1 readouts (which replace H3b for P2) | G6 | — | — | S1 |
| 1102 | S3 P2 build | As S2 splits it: the panes, then the monitor log and Macro grid move onto them | G6 | S | lead | S2 |
| 1103 | S4 P3-design **D** | M12 P3 sandbox and broker; the live-panel limit from F6 | G6, Z1 | — | — | S1, F6 |
| 1104 | S5 P3 build | Sandbox, broker, `wire-panel.js`, the nine security tests (0015 §6) | G6, Z1 | H | arch | S4 |
| 1105 | S6 SC5c note **D** | SC5c tool-host design note (SC.md:35), on the P3 sandbox; a Studio tool, off the audio path. It does not settle "Python as a module language" | G4 | — | — | S5 |
| 1106 | S7 SC5c/SC5d build | As S6 splits it | G4 | S | lead | S6 |
| 1107 | S8 DEV-design **D** | M12 P7 developer mode: which parts need no M9 L4 (parked), and those parts' build rows | G6 | — | — | S5 |

### Lane M (modules)
| Order | ID | Row | Guards | Tier | Merge | Depends |
|---|---|---|---|---|---|---|
| 1200 | M1 LOGIC-design **D** (written: §8.1, A274) | M11 K1 Logic and Math as one set built in the lab the 0038 way (one scaffold that registers every ID, then one folder per task): the module list from 0014:115, IDs, ports, parameters, test rows. M11's "M8 H4a" is not a gate: the set uses `module2.h` as the mixing set did | G1 | — | — | — |
| 1201 | M2 LOGIC-0 / LOGIC-n | Scaffold (`arch`), then one task per module, parallel | G1 | S | arch / lead | M1 |
| 1202 | M3 PROMO LFO | #1042, already filed; runs when wirescape-test #106 merges (§5) | G1 | S | arch | test #106 |
| 1203 | M4 SCOPE | M11 K4 Scope module and its Studio pane binding, on M8-1 readouts | G1, G6 | S | lead | S3 |

### Lane H (host services, desktop tier; one at a time; after E4)
| Order | ID | Row | Guards | Tier | Merge | Depends |
|---|---|---|---|---|---|---|
| 1300 | H1 MIDI-OUT **D**, then build | M11 K5: host output path on a null sink, then the module | G2, G4 | H | arch | E4 |
| 1301 | H2 RECORDER **D**, then build | M11 K8: file chosen by the desktop app, written off the audio thread; tests write temp files only | G2, G4 | S | arch | H1 |
| 1302 | H3 DEVICE-BRIDGE **D**, then build | M11 K9: LAN OSC behind `--confirm-lan`, serial endpoint; tests use localhost and fakes | G2, G4 | H | arch | H2 |
| 1303 | H4 STEREO-BUS **D**, then build | M11 K2 Stereo Out and Bus Send/Return: planner edges only add, and a bus works in a compiled fixed-order patch | G2, G3 | H | arch | E4 |

## 5. Other repositories
They have their own pools; this section is their lane plan, and their own rules for review and merge
apply.
- **wirescape-headless (sessions; no automatic loop).** In order: engine pin update (`LAB_PIN` at a lab
  `main` that holds the mixing set); OSC validation #45; protocol compatibility #44 (G2); Macro labels #46
  (G5); the UI building guide from lab #939. Each is one PR; #44 and #46 touch different files and may run
  at once.
- **wirescape-test (agent loop, paused).** The loop has been paused since 2026-12-01 22:02 UTC (`agent/paused` on
  test #95). A codex-lead session added the label while the job sandbox of test #98 / PR #103 was hardened
  (egress limit, exact-bundle scan). The 2026-12-01 Architect review kept the pause until its validation
  step V5 passes. PR #103 is still open with changes requested (last update 2026-12-02). The owner keeps
  the pause (2026-12-05). Queued there, and waiting for the loop: LFO-PERF #106 (which releases lab #1042),
  then the §7 experiments.

## 6. Held (not filed)
| Item | Why | Reopens |
|---|---|---|
| M5 PV2b–PV5 (patch format, protocol) | Where the decisions of §7 get written: a patch packaged as a module, foreign code nodes, tier and licence in the catalogue, the control surface | §7's decision proposal accepted |
| M8-3 shared SDK helpers, unnamed "module independence" rows | The component-layer decision in disguise; helpers written now would use the `ws::`-coupled style and be redone | Same; then reframed as the first plain components |
| M10 A2 Daisy adapter, PL1 planner and plan file, SF1 `surface`, CP1 compiler, CP2 compiler golden | The export shape (a generated plain C++ class plus a user-owned `main.cpp`) and the control-surface decision change what these produce | Same; experiments continue meanwhile |
| M11 K6 Wavetable, K7 asset loader and Sampler; K3 Transport | K6/K7 depend most on component structure and on hardware storage (flash or SDRAM, not files); K3 waits for P3 and is not in the owner's list | Same; K3 after S5 if the owner asks |
| Lock Structure, Player preview (S-6a/S-6b) | Parked by the owner (2026-11-30). When revived, "locked" means "could be compiled": fixed graph, fixed voice count, only parameter changes | The owner raises it |
| M9 live recompile and hot-swap | Parked. A wrapped foreign engine usually cannot carry its state across a swap | After M8 |

## 7. The evidence plan (experiments, `wirescape-test`, G8)
Goal (owner): one module source for the app, plugins and many hardware targets; modules usable without
the app; patches anyone can export and compile with their own C++; outside DSP brought in without a
rewrite. Rows, each one bundle of at most three tasks, in this order:
1. **XD1** Daisy build only (already planned in test TASKS).
2. **XC1** one module as a CLAP plugin (already planned).
3. **XV1** wrap the Daisy Seed 7-voice VA synth as a module, DaisySP unchanged.
4. **XL1** the Ladder's maths as a plain component, swapped into XV1.
5. **XE1** a small patch (VCO, Ladder, VCA, ADSR, LFO) exported as a plain C++ class plus a Daisy
   `main.cpp`, bit-identical on desktop first.
6. **XS1** the whole Surge engine wrapped, Wirescape effects after it, rendered headless (desktop/Pi tier).
7. **XF1** a Faust-to-module generator, compared with `faust2daisy`.

Their `FINDINGS.md` files feed one Architect decision proposal (three layers: plain components, modules as
thin adapters, patches with a module face; export as a plain C++ project; an adapter kit; two hardware
classes; Macro as the one knob surface; a licence on every module, collected on export). That proposal
reopens §6. It is written when XV1, XL1 and XE1 have findings, or earlier if the owner asks.

## 8. Design sections written under §3.3
(the Architect appends one subsection per design-first row, or writes it in the named contract and
links it here.)

### 8.1 M1 LOGIC: the Logic and Math set (A274, 2026-12-05)
Six small modules from 0014 §5 ("compare, AND / OR / XOR / NOT, min / max, add, multiply, sample and hold,
switch"), built the 0038 way: **LOGIC-0** registers all six with final IDs, ports and parameters and stub
DSP; **LOGIC-1 to LOGIC-6** each change only their own folder and run in parallel. The 0014 line is grouped
into six modules (the four gates in one, add and multiply in one) because a patch needs them together and
six IDs keep the catalogue small. IDs are permanent once LOGIC-0 merges.

**Shared rules (all six).**
- Built in the lab under the same exception and guide rules as 0038 §1 (test matrix, realtime, no heap, no
  SDK, engine, sidecar or protocol edits). Generic panels only. Category `Utility`. Tier: portable.
- **G1 in practice.** Per-voice state is sized `WS2_MAX_CHANNELS`, never `16`. State is `float`. No `double`
  libm call. The maths sits in `modules/<name>/core.h`: plain C++17, includes only `<cmath>`, `<cstdint>`,
  `<algorithm>`, no `ws::` type and no SDK header; `dsp.h` only adapts ports to it. `tests.cpp` tests
  `core.h` directly as well as through the descriptor.
- **Ports.** CV inputs `WS2_CV_BI`, `WS2_POLY`, unpatched 0. Gate inputs `WS2_GATE`, `WS2_POLY`, unpatched 0,
  **high when ≥ 0.5** (as `modules/gate_delay/dsp.h:209`), except where a module has its own threshold.
  Outputs are `WS2_POLY` with the block's channel count (as `modules/scale_offset/dsp.h:12`). Gate outputs
  are exactly 0.0 or 1.0.
- **Edges.** A rising edge is a gate going from low to high between two samples. After `reset()` the
  previous value is low, so an input already high on the first sample is an edge.
- **Extremes.** A non-finite input reads as 0. CV outputs are clamped to ±16. State recovers after
  `reset()`.
- **State.** Nothing is saved beyond the parameters (0038 §2); `save_state` writes a version word only.
- Stepped parameters: `WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE`, step 1, labels in
  `presentation.json`. Continuous: `WS2_MODULATABLE | WS2_AUTOMATABLE`, read per sample (no smoothing:
  these are control maths, except the switch fade).
- A module with no parameters uses `std::array<ws2_param, 0> params{}` (as `modules/poly_merge/dsp.h:23`).
- Demo: `modules/<name>/demos/default.json`, one patch using stock sources that shows the module working
  on Monitor or audibly.

**The modules** (parameters: ID, name, range, default, taper).
1. **`essentials.compare` Compare.** In `a`, `b` (CV). Out `greater`, `less` (gate). Params `threshold`
   Threshold −1–1, 0, linear; `hysteresis` Hysteresis 0–0.5, 0.01, linear. `greater` turns on when
   a − b > threshold + h/2 and off when a − b < threshold − h/2; `less` is always its complement. Tests:
   the band holds state both ways; h = 0 is strict `>`; complement on every sample.
2. **`essentials.logic` Logic.** In `a`, `b` (gate, with this module's threshold). Out `and`, `or`, `xor`,
   `not_a` (gate). Param `threshold` Threshold 0.1–0.9, 0.5, linear (an input is high when ≥ threshold).
   Tests: the full truth table on every channel; threshold edges at exactly the threshold value.
3. **`essentials.min_max` Min/Max.** In `a`, `b` (CV). Out `min`, `max` (CV). No parameters. Tests:
   against `std::min`/`std::max` on a sweep; `min ≤ max` on every sample; a NaN input reads 0.
4. **`essentials.arithmetic` Arithmetic.** In `a`, `b` (CV). Out `sum` (a + b), `difference` (a − b),
   `product` (a × b, where an unconnected `b` (no `WS2_CONNECTED`) counts as 1, so the product passes `a`).
   No parameters. All outputs clamped to ±16. Tests: exact results against reference maths; the clamp; the
   unconnected-`b` product is bit-identical to `a`.
5. **`essentials.sample_hold` Sample & Hold.** In `in` (CV), `trigger` (gate). Out `out` (CV). Param `mode`
   Mode 0–1, 0, stepped, labels `Sample`, `Track`. Sample: on each rising edge `out` takes `in` and holds
   it. Track: `out` follows `in` while `trigger` is high and holds while it is low. Held value 0 after
   `reset()`. Tests: the sampled value is the input at the edge sample, at every block boundary position;
   track mode on a ramp; per-channel independence.
6. **`essentials.ab_switch` A/B Switch.** In `a`, `b` (`WS2_ANY`, unpatched 0), `select` (gate). Out `out`
   (`WS2_ANY`). Params `mode` Mode 0–1, 0, stepped, labels `Gate`, `Toggle`; `fade` Fade 0–50 ms, 1,
   linear. Gate: `select` high chooses `b`. Toggle: each rising edge flips; `reset()` chooses `a`. The
   switch crossfades linearly over `fade` (0 switches on the sample). At rest the output is
   **bit-identical** to the chosen input (`==`, not a tolerance). Tests: the fade length in samples at four
   rates; at-rest identity; toggle on edges only.

**Tasks** (TASKS "Logic set").
- **LOGIC-0**, standard, `merge: architect`: the six folders (`dsp.h` with the final descriptor and stub
  DSP: every output 0; `core.h` stub; `module.cpp`, `CMakeLists.txt`, `presentation.json`, a `tests.cpp`
  covering the descriptor, stub output and no allocation, a contract `README.md`, `DESIGN.md` saying
  "scaffold: DSP in LOGIC-n"), the A260 registration list, the folder-order pin in
  `tools/foundation/tests/test_ui_catalogue.py` (A264(1)), and one "Logic set" section in
  `docs/PATCH_DESIGNER_GUIDE.md`.
- **LOGIC-1 to LOGIC-6**, one per module in the order above, `depends:` LOGIC-0, `merge: lead`,
  `review: none` (control maths, not sound). Light: logic, min/max, arithmetic. Standard: compare,
  sample & hold, A/B switch. Each changes only `modules/<name>/` and never the descriptor.
- **M1 paired.** The LOGIC-n base is a stub, so each PR's `module/essentials.<id>/*` rows are declared as
  `"basis": "stub"` entries at 1.3× its measured maximum (A268), all six at once if needed.
- Overturned if a module needs a widget or an SDK field the app lacks (it moves to its own row and the
  others go on), or the owner moves the set to `wirescape-test`.

## 9. What would overturn this
- A §4 row that turns out to need a held decision (§6): the row moves to §6 with one line, and nothing else
  waits.
- W1 wakes the Lead more often than it files (two wakes in a row with nothing filed): the window doubles.
- The owner reorders lanes or moves a row; the owner's word wins over this order.

Signed: claude-architect, 2026-12-05
