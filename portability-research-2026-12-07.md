<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Portability, modularity and outside code: research notes

*Independent Claude session working with the owner (not a lab role). Repo read at `e448293`
(2026-12-05). Written 2026-12-07 (ET). Input for decisions, not a ruling: in the lab a design becomes
binding only as an Architect proposal.*

**How to read the claims**
- Claims about this repo cite the file they come from.
- Claims about outside projects (Faust, hvcc, Cardinal, MetaModule, MiniDexed, Surge on ARM) are from
  memory and were not checked in this session.
- Every CPU or cost figure is an estimate. Nothing here was measured on hardware.

---

## 1. The owner's goal

- **One module source** for the app, plugins and many hardware targets: Daisy first, but also Teensy,
  ESP32 and Raspberry Pi. Daisy is one platform, not *the* platform.
- **Modules as an open library.** People can take Wirescape modules, put them together (headless or in
  code) and use them in their own projects without any Wirescape UI.
- **Patches anyone can compile**, with room to add their own non-Wirescape C++.
- **Outside DSP brought in without rewriting it** or losing its sound (for example Surge, the basis of
  the original Chaos).
- **Hardware work alongside SDK work, not after it.** Hands-on case studies should show what is
  hard-coded and must be separated.

---

## 2. What exists and what is planned

### Design: [`proposals/0013-portability.md`](proposals/0013-portability.md)
- **No engine on the microcontroller.** The live engine (edits while playing, undo) stays on desktop
  and Pi. A microcontroller runs a **compiled patch**: generated code that calls each module's
  `process` in a fixed order over buffers assigned at build time.
- **One planner** turns a patch into a **patch plan**. The engine and the compiler both use it.
- **`wire/rt`:** the host arithmetic (knob smoothing, modulation sum, tapers, poly rules) moves out of
  the engine into a small portable library both sides call.
- **A test that needs no hardware:** generated code built for desktop must sound bit-identical to the
  engine playing the same patch.
- **Strict first:** only portable-tier modules, a fixed channel count, no edits. Anything else is
  refused with the module and the reason.
- **Board files** (`boards/<id>.json`) hold chip, RAM, flash, codec and pins. Daisy is just the first
  board file.
- **One `surface` list** maps controls to parameters: pins on hardware, parameters in a plugin.
- **Guarantees F1–F7, B1–B2, D1–D5, R1–R2** (0013 §2) are rules for all later work: no 16-literal
  voice arrays, host-allocated memory, any block size, stable parameter IDs, and so on.

### Policy: [`docs/specs/EMBEDDED_PORTABILITY.md`](docs/specs/EMBEDDED_PORTABILITY.md)
- "Daisy Seed example, not a universal profile."
- Recommends reusable DSP in `dsp.h` with `module.cpp` as a thin wrapper, "when practical". It is not
  mandatory.
- Warns against "a platform abstraction framework merely to satisfy a hypothetical board."

### Facts measured so far
- [`facts/repo/cortex-m7/`](facts/repo/cortex-m7/README.md): all 37 catalogue modules plus the SDK
  template **compile** for Cortex-M7 (76 of 76 across `fpv5-d16` and `fpv5-sp-d16`). The file also
  lists each module's code size and the double-precision and soft-float calls it pulls in.
- [`facts/repo/module_memory.md`](facts/repo/module_memory.md): per-module state and large-memory
  needs.
- [`facts/compare/daisy_seed_board.md`](facts/compare/daisy_seed_board.md): board facts.
- **No linked firmware, no timing, nothing run on a board.**

### Where it sits in the plan
- [M10](docs/workflow/milestones/M10.md) (the build work) is **parked behind M8** (SDK) on the
  [roadmap](docs/workflow/ROADMAP.md).
- The Daisy build (XD1), compiler prototype (XP1) and CLAP (XC1) experiments moved to `wirescape-test`
  and "gate nothing" ([0026 §14](proposals/0026-post-ob1-replan.md)). Whether they ran could not be
  checked from here; the lab docs show them only as plans.
- M8 is now "need-driven": a row starts only for a named limitation. Hands-on experiments are what
  name those limitations, but nothing currently makes them happen.

---

## 3. What is hard-coded today

| Issue | Where | Effect off-desktop |
|---|---|---|
| **Every module is sized for 16 voices** | `WS2_MAX_CHANNELS 16u` in [`module2.h`](sdk/include/wirescape/module2.h); `std::array<…,16>` in VCO, VCF, Ladder. The fix (0013 F4, a build-time constant) is not done | Every mono instance carries 16 voices of state. Fine on Daisy, wasteful on ESP32 |
| **Double-precision maths per sample, kept on purpose** to match reference output | VCO: double `sin` and `pow` per sample. VCF: `tan` whenever cutoff changes. Ladder: `tan` per sample. LFO: `fmod`, `sin` (cortex-m7 facts) | Cortex-M7 (Daisy, Teensy 4.x) has double hardware but software `sin`/`pow`/`tan`: works at a cost. **ESP32 has single-precision hardware only: very costly** |
| **Knob smoothing and modulation mixing live in the engine** | [`engine/render.cpp`](engine/render.cpp) ~475–541; the 0013 `wire/rt` move is not done | A module run outside Wirescape sounds different unless this is copied |
| **Module maths is tied to Wirescape types** | `dsp.h` reads through `ws::Block` (`b.in(0).ch(c)`, `b.param(0).value(c,i)`, `b.split`) | Using a module elsewhere needs the SDK plus a host shim, not just `filter.Process(x)`. Chaos Lite's `comb_body.h` is plain C++: the better pattern |
| **Large memory needs** | Delay 768 KB at 48 kHz, Reverb 260 KB, Chaos Lite 74 KB per voice (module_memory.md) | Fine with Daisy's 64 MB SDRAM; too big for a plain Teensy 4.0 (1 MB RAM) |
| **Modules are GPL-3.0; only the SDK is MIT** | each module's `LICENSE`; AGENTS.md | Firmware that uses a module must be GPL. Surge-derived code can't be relicensed |

**Already right for hardware:**
- All memory comes from the host, with fast and large hints that map onto internal RAM and SDRAM.
- No heap use and no global state (`.bss` = 0 everywhere).
- Any block size and sample rate; seeded random behaviour.
- Stable parameter string IDs and a plain C module interface.

---

## 4. Comparison: Mutable Instruments

- Mutable's code (MIT) is split into three layers: `plaits/dsp/` (pure DSP), `drivers/` (hardware)
  and `ui.cc` (front panel).
- The DSP is called as `Voice::Render(patch, modulations, out, size)`, with plain `Patch` and
  `Modulations` structs. It depends only on Mutable's small helper library, `stmlib`.
- That shape is why the Daisy, VCV, Max and Arduino ports were each a thin wrapper.

Wirescape modules are more structured: a self-describing plugin format, closer to "CLAP for hardware".
That is better for an app that patches things together, and heavier for someone who only wants one
filter.

---

## 5. Module, patch, or both: one outside face

### Three shapes of the same instrument
- **A. One large module.** Chaos Lite today: one struct with its own oscillators, filter, LFO, comb
  body and drift written inline.
- **B. A patch of essential modules** (VCO, Ladder, LFO, Mixer, Compressor…).
- **C. A patch packaged as one module**, with its own knobs and ports, that others drop into their
  patch or compile to hardware.

### The gap, and its history
- [`ABI2_PLAN.md`](docs/specs/ABI2_PLAN.md) D16 planned subpatches: "a saved patch shown as one module
  with a front panel… the host flattens it into the graph at prepare." It even said "The CHAOS front
  panel = a subpatch with a panel."
- The spec's D16 is "Reserved", and 0013 says sub-patches "are not designed here."
- Chaos was built as shape A instead.

### Owner's principle
Big module, several essentials, or a special module plus essentials should all be the same thing.
Special modules just have parts already combined, and those parts should be replaceable in code.

### Proposed layer model
```
Layer 1  COMPONENTS  plain C++ blocks: Init(rate) / Set...() / Process()
                     no Wirescape types; a library anyone can use (ideally MIT)
Layer 2  MODULES     components + a descriptor (ports, params) = thin adapter
                     a "special" module = several components combined in code
Layer 3  PATCHES     modules + wires; a patch can present a module face
                     (subpatch), so it nests anywhere a module goes
```
- Every layer shows **the same outside face**: ports, parameters, note events, memory needs.
- Swapping a part inside a special module becomes a one-line type change.

**Where the repo is:** Layer 2 is strong. Layer 3 runs but can't be packaged as a module. Layer 1
mostly doesn't exist: `essentials.ladder`, `essentials.vcf`, `essentials.lfo` and Chaos Lite's own
filter and LFO are separate, unshared code. The SDK helpers are small (`LinearRamp`, `Schmitt`,
`Random`, `tan_small`). M8-3 "shared helpers" is about removing duplication, not a component layer.

---

## 6. Case studies

### Daisy Seed 7-voice VA synth (github.com/Nettech15/Daisy-Seed-7-Voice-VA-Synthesizer)
- About 1,400 lines of its own code.
- **`vasynth.h/.cpp`:** a synth class built from DaisySP parts: `Oscillator osc_[7]`, `Adsr eg_a_[7]`,
  `LadderFilter flt[7]`.
- Every DaisySP part has the same shape: `Init(sample_rate)`, `SetFreq()`, `SetRes()`,
  `Process(float)`. **That shared shape is why swapping a filter is a one-line type change.**
- **`main.cpp`:** the audio callback, USB MIDI, a long CC-to-parameter `switch`, QSPI flash presets.
- In layer terms: DaisySP = components, `VASynth` = special module, `main.cpp` = board plus surface.
- **Weakness:** parameter mapping and preset storage are hand-tangled in `main.cpp`. Wirescape's
  descriptors and surface would handle that part better.

### Plaits → Macro Oscillator: a port that kept the sound
- Upstream Mutable code fetched unchanged by hash
  ([`CMakeLists.txt`](modules/macro_oscillator/CMakeLists.txt)).
- About 242 lines of adapter ([`dsp.h`](modules/macro_oscillator/dsp.h)).
- Small patches only: global random state made per-instance, one signed shift, Windows-compiler fixes.
- Output tested against unpatched upstream.
- It was easy because Plaits is already component-shaped.

### Surge → Chaos: a rewrite that lost the sound
- The original Chaos was a Python prototype running **two complete Surge XT instances** plus Surge
  effects, with a 766-entry parameter catalogue
  ([`CHAOS_DECOMPOSITION.md`](docs/design/ports/CHAOS_DECOMPOSITION.md)).
- The study found Surge is not built from separable parts: whole-engine dependencies, x86-only SSE
  code (ARM needs a translation library), a 32-frame internal block. Tape was dropped by decision.
- Chaos Lite's [DESIGN.md](modules/chaos_lite/DESIGN.md) says: "Original Wirescape code… No Surge or
  SST DSP is included." Its README says it "does not reproduce the legacy CHAOS sound."

**Lesson:** the cost of bringing code in depends almost entirely on whether it is already
component-shaped.

### Estimate: VA synth as a Wirescape module (not tried)
- DaisySP is MIT and plain C++, so it compiles on desktop unchanged.
- Remove `daisy_seed.h` and the QSPI preset code; presets become Wirescape state.
- Loop its per-sample `Process` inside `process`; route note events to `NoteOn`/`NoteOff`.
- Turn about 35 `VASynthSetting` fields into a parameter table that calls the `Set*()` methods.
- **Conflict:** it assigns its own 7 voices internally, while Wirescape gives each voice a channel.
  Simplest: a mono-channel instrument with internal voices.
- **About 250–350 lines of adapter, roughly a day**, mostly the parameter table.

---

## 7. Wrapping outside code

### A wrapper changes how code connects, not what it needs
Whether something can run on a Daisy depends on the wrapped code, not the wrapper.

### The six jobs of a wrapper
| Job | Foreign side (examples) | Wirescape side |
|---|---|---|
| **Describe** | Surge's 766 parameters, Faust sliders, Pd receive names | ports and parameters with stable IDs, ranges, units |
| **Time** | Surge renders 32 samples at a time; DaisySP one sample at a time | any block size: buffer it and report latency |
| **Notes** | engine assigns its own voices | one channel per voice, or "mono channel, internal voices" |
| **Memory** | its own `new`/`malloc`, files on disk | host-provided memory with fast and large hints |
| **State** | its own preset format | `save_state` / `load_state` |
| **Honesty** | — | declares tier, licence, source version, and whether output is repeatable |

### Surge as-is
- **Whole-engine wrapper:** notes in, stereo out; 20–40 hand-picked parameters; a 32-sample buffer;
  memory and wavetable files loaded at setup. The sound is kept exactly.
- Wirescape modules can go before and after it, and the result saved as one custom synth.
- **Runs on:** desktop and headless renderer; as a plugin; **a Pi 5 as the headless Player** (Surge
  builds for ARM64 Linux, from memory; to confirm by building).
- **Not on Daisy, and no wrapper fixes that:** Surge's four-voices-at-once x86 vector code becomes slow
  scalar code on the Cortex-M7, which has no float vector unit. It also expects desktop RAM, files and
  CPU.
- **Middle path for Daisy:** wrap Surge's *parts* (Classic oscillator, sst-filters, sst-waveshapers)
  from unchanged sources. If Chaos's character comes mainly from those, much of it could reach Daisy.
  Unmeasured; a compile and timing test settles it.
- **Both can coexist:** "CHAOS (Surge)" (desktop tier, exact sound, desktop and Pi) and "Chaos Lite"
  (portable tier, Daisy). 0013's compiler already refuses desktop-tier modules with a reason.

### Two classes of hardware
| Class | Examples | What runs there |
|---|---|---|
| **Microcontroller** | Daisy, Teensy, ESP32 | portable-tier modules only, in a compiled patch |
| **Linux board** | Pi 5, Pi Zero 2, Bela, MetaModule-style boards | desktop-tier modules too: whole engines and the real Wirescape engine |

**Platform notes:**
- **Teensy 4.0/4.1:** same Cortex-M7 family as Daisy, so it is the cheapest second target and proves
  the board adapter is thin. Only 1 MB RAM unless a 4.1 has PSRAM.
- **ESP32:** single-precision hardware only, so it stress-tests the float-versus-double question. Not
  first.
- **Pi Zero:** runs the real engine; it tests the same thing as the Pi 5 with less CPU. Skip for now.

### Worth it? What it opens, ranked
Staying "C++ only, rewrite when porting" doesn't lose C++ libraries, which can all be wrapped. It loses
**the communities that write DSP in other forms**, and the **exact sound** of engines that get
rewritten.

1. **Plain C++ class adapter:** DaisySP, Mutable, Airwindows (hundreds of MIT effects), STK, sst.
   Cheapest, biggest payoff, mostly portable.
2. **Faust: the single biggest win.**
   - A DSP language with a large standard library.
   - It already exports the same source to Daisy, Teensy, ESP32, VCV and plugins.
   - A Wirescape adapter would turn any Faust program into a module automatically.
   - Already listed as an idea in [`ABI2_PLAN.md`](docs/specs/ABI2_PLAN.md) (line ~400).
3. **Pure Data through hvcc:** turns Pd patches into plain C; plugdata already exports to Daisy this
   way.
4. **Whole-engine wrappers, on demand:** Surge, Dexed (MiniDexed runs it on a bare-metal Pi), Vital.
   Desktop and Pi tier.
5. **A VCV Rack module shim:** the largest open module library. Cardinal compiles about a thousand VCV
   modules into one plugin, and 4ms MetaModule runs ported ones on Cortex-A hardware. A large API and
   per-module licences, so later.
6. **Hosting compiled plugins (CLAP, VST3, LV2):** desktop only. Defer.
7. **Python, Lua or WebAssembly scripts:** prototyping on desktop and Pi; never on Daisy.

### Licences
- Each module carries its licence, and an export collects them.
- One GPL part (Surge, most VCV modules) makes the whole export GPL.
- An all-MIT patch (DaisySP, Mutable, Airwindows) stays usable in anyone's commercial project.

### Honest costs
- Each adapter is maintained code; engines need curation (30 of Surge's 766 parameters).
- Foreign code may use global random state, threads or denormal tricks (Plaits needed a patch). The
  bit-identical tests only cover code whose output is repeatable.
- Some engines allocate or lock on preset changes. Desktop tier can tolerate that off the audio thread
  if tested.
- **Edits without restart (the owner's top wish):** a foreign engine's state usually can't be carried
  across a swap.

### Strategic option
DaisySP already is an MIT, hardware-proven component library in exactly the Layer-1 shape. Wirescape
could align its component layer to the same `Init/Process` shape so DaisySP parts and Wirescape parts
mix freely. The trade-off is sound quality: some DaisySP blocks are simpler, and Wirescape keeps double
precision on purpose to match its reference output.

---

## 8. Compile by anyone: the export shape

Shift focus from "an automatic compiler makes firmware" to **"the export is a plain C++ project a
person owns."**
- **The exported patch is one readable class:** `Patch::Init(rate, memory)`, `SetParam(id, value)`,
  `NoteOn/NoteOff`, `Process(in, out, frames)`. The generated code is the wiring order written out as
  normal C++ calls.
- **The user owns `main.cpp`:** libDaisy, the Teensy Audio library or ESP-IDF; their knobs, MIDI and
  extra code. Adding a non-Wirescape effect is one line in their audio callback.
- **Non-Wirescape code inside a patch is a first-class node:** any class with `Init/Process` plus a
  small declaration of ports and parameters. The SDK template is already 23 lines, so a wrapper macro
  for DaisySP-shaped classes is realistic.
- **The 0013 compiler then automates this same project.** It isn't the only way in, and its output
  stays hand-editable.

Settle the layers and the export shape first; the compiler is automation of something people can
already do by hand.

---

## 9. Control-surface overlap (decide soon)

Three representations of "the knobs a person touches" are forming separately:
1. **Macro modules as Player pages**, written to `player.json` by the bundle export (SC4).
2. **The `surface` section** in 0013, for hardware pins and plugin parameters.
3. **Lock Structure / Player preview**, which [0030](proposals/0030-lock-structure-player-preview.md)
   also builds from Macro pages.

0013 asked for **one list, three uses**.

**Suggestion:** Macro knobs are the surface for knobs. A pot sets a Macro knob on hardware, a plugin
exposes it as a parameter, the Player shows it as a page control. `surface` only adds what Macros can't
express (buttons, gate and CV jacks, LEDs) and pin assignments.

---

## 10. Queue guidance while decisions are open

Issue numbers only where confirmed in the repo; the Architect should check the rest against the board.

### A. Completely safe (no change needed)
- **LFO performance fix, then LFO promotion** (#1042, after wirescape-test #106).
- **Mix-bus example patch.**
- **Player:** engine pin update; OSC validation; UI guide.
- **Windows telemetry.**
- **libremidi compatibility.**
- **Install tooling:** T-SHARED #767, then #734.
- **M8-1 module readouts** (M8-1a note, M8-1b build): host service, does nothing on hardware.
- **M8-2 prepare-time scratch memory** ([0031](proposals/0031-m8-2-prepare-scratch.md)).
- **M10 S1:** dump the execution order of the bundled patches on three platforms.
- **M10 S6 CLAP facts**, if still open.
- **M11:** K4 Scope, K5 MIDI Out, K8 Recorder, K9 device bridge, with their dependencies as written.
- **M12:** P0 facts, generic panes, developer mode.

### B. Safe with guards
| Item | Guard |
|---|---|
| **Player: protocol compatibility** | New commands go in the engine, host or desktop group, and engine-group commands carry no path or device (0013 R1). The `hello` catalogue only gains fields, so tier and licence can be added later |
| **Player: Macro labels** | Labels stay in the Macro data slot (as now). Player pages and `player.json` must not become a separate control-surface format (§9) |
| **All module promotions and new modules** (flag batches, mixing set, M11 K1 Logic and Math) | No new per-voice arrays sized with the literal 16 (F4); maths in plain helper classes where practical; float unless double is justified; tier declared honestly. New code only; no existing sound changes |
| **M11 K2: Stereo Out, Bus Send/Return** | Planner edges and patch fields only add; a bus must be expressible in a compiled fixed-order patch, not only the live engine |
| **SC5c tool host, SC5d Python editor** | A Studio tool, off the audio path. Doesn't settle "Python as a module language" |
| **M10 R1 `wire/rt`** | Needed whatever is decided. Plain C++, no engine types, licensable as MIT, usable outside the engine. Golden output identical, instruction counts within 1 % |
| **M12 custom panels and sandbox (P3)** | A panel binds to a module's ports and parameters, not only its type ID, so a patch-as-module can carry one |
| **Experiments:** XD1 Daisy build, XC1 single-module CLAP, plus those in §11 | Build only, in wirescape-test or scratch, gating nothing; each ends in a findings note |

### C. Hold
| Item | Why |
|---|---|
| **M5 PV2b–PV5**, patch format and protocol | The decisions get written here: patch-as-module storage, non-Wirescape code nodes, tier and licence in the catalogue, the control surface |
| **M8-3 shared SDK helpers**, and unnamed "module independence" rows | The component-layer decision in disguise. Written now in the Wirescape-tied style, they'd be redone. Reframe as the first plain components |
| **M10 A2 Daisy adapter in the lab, PL1 planner and plan file, SF1 `surface`, CP1 compiler, CP2 compiler golden test** | The export shape and the surface decision change what these produce. Experiments continue instead |
| **M11 K6 Wavetable, K7 asset loader and Sampler** | Depend most on component structure and how hardware stores tables and samples (flash or SDRAM, not files). Build component-first, after the decision |
| **Lock Structure, Player preview** | Already parked by the owner. When revived, define "locked" as "could be compiled", so lock mode previews what a hardware export accepts |
| **M9 live recompile and hot-swap** | Already parked; no change. A wrapped foreign engine usually can't carry its state across a swap |

### Suggested lanes
- **Add an "architecture decisions" lane:** adapter contract, component layer, patch-as-module, export
  shape. It ends in a design note that unblocks M5, M8-3, M10 and Wavetable/Sampler.
- **Move the Daisy and CLAP experiments into that lane** as its evidence source.

---

## 11. Experiment plan (evidence for the decisions)

| # | Experiment | Answers | Needs hardware? |
|---|---|---|---|
| 1 | **Inbound:** wrap the VA synth as a module, DaisySP unchanged | How easy is bringing outside code in; the C++ class adapter | No |
| 2 | **Layer 1:** extract the Ladder's maths into a plain `core.h`; swap it into the VA-synth module and a Chaos-style module | Are special modules' parts replaceable across the boundary | No |
| 3 | **Outbound:** export VCO → Ladder → VCA + ADSR + LFO (six knobs: pitch, cutoff, resonance, env amount, decay, LFO rate) as a plain C++ class plus a Daisy `main.cpp`; add a non-Wirescape DaisySP effect after it | The export shape, compile by anyone, mixing in outside code | Build: no. Flash: owner |
| 3a | Same exported class on Teensy 4.0, only the board adapter changed | Is the platform seam thin | Owner flashes |
| 3b | Add Delay or Reverb | SDRAM placement for large memory | Owner flashes |
| 4 | **Surge whole-engine wrapper** + Wirescape effects, rendered headless and on the Pi path | Exact-sound foreign engines; the desktop/Pi tier | Pi (owner) |
| 5 | **Faust → module generator**, compared with `faust2daisy` on the same code | Can one source serve both paths | No |
| 6 | (optional) Compile and time sst filter and waveshaper for Cortex-M7 | Can Chaos's key parts reach Daisy | Timing: owner |

**Method for step 3:**
1. Render the patch headless as the reference WAV.
2. Write a host shim (about 200 lines): memory arena, fixed buffers, fixed call order, a smoothing
   stand-in.
3. Build on desktop and compare with the reference: bit-identical, or name the first differing frame
   and why.
4. Add libDaisy and ADC knobs; the owner flashes and reads the CPU meter.

**Expected findings (hypotheses):** 16-voice arrays; double-maths cost; missing `wire/rt` smoothing;
building note events from gate or MIDI; Daisy's 128 KB internal flash (0013 A4), so maybe the
bootloader layout.

Each finding becomes a named M8 row, which is how the lab's need-driven M8 is meant to work.

---

## 12. Open decisions

1. **Component layer:** adopt Layer 1 (plain `Init/Process` components, ideally MIT) as a convention
   for new and hardware-bound modules? Align its shape with DaisySP?
2. **Patch as module:** revive ABI2_PLAN D16 subpatches as the same outside face as a module, nestable
   and compilable.
3. **Export shape:** a generated plain C++ `Patch` class plus a user-owned `main.cpp`, with the compiler
   as automation on top.
4. **Adapter contract:** the six jobs plus tier, licence and repeatability. Which families first
   (suggested: C++ class, Faust, then Surge whole-engine)?
5. **Control surface:** Macro knobs as the knob surface; `surface` only for other controls and pins.
6. **Licensing:** keep essentials GPL, or make some or all of Layer 1 MIT for the open-library goal?
7. **Precision and channels for the portable tier:** a float policy for new portable code, and doing
   F4 (a build-time channel maximum).
8. **Where experiments live:** `wirescape-test`, or a scratch branch.

---

## 13. Sources read

**Lab:**
- [`proposals/0013-portability.md`](proposals/0013-portability.md)
- [`docs/specs/EMBEDDED_PORTABILITY.md`](docs/specs/EMBEDDED_PORTABILITY.md)
- [`docs/specs/ABI2_PLAN.md`](docs/specs/ABI2_PLAN.md) (D16, line ~212 "any language that can export
  C", line ~400 Faust)
- [`docs/workflow/milestones/M8.md`](docs/workflow/milestones/M8.md),
  [`M10.md`](docs/workflow/milestones/M10.md), [`M11.md`](docs/workflow/milestones/M11.md),
  [`SC.md`](docs/workflow/milestones/SC.md)
- [`docs/workflow/ROADMAP.md`](docs/workflow/ROADMAP.md)
- [`proposals/0026-post-ob1-replan.md`](proposals/0026-post-ob1-replan.md) §14
- [`proposals/0030-lock-structure-player-preview.md`](proposals/0030-lock-structure-player-preview.md)
- [`facts/repo/cortex-m7/README.md`](facts/repo/cortex-m7/README.md),
  [`facts/repo/module_memory.md`](facts/repo/module_memory.md)
- [`docs/design/ports/CHAOS_DECOMPOSITION.md`](docs/design/ports/CHAOS_DECOMPOSITION.md)
- [`sdk/include/wirescape/module2.h`](sdk/include/wirescape/module2.h),
  [`sdk/wirescape_sdk.h`](sdk/wirescape_sdk.h)
- `modules/vco`, `vcf`, `ladder`, `chaos_lite`, `macro_oscillator`, `macro`
- [`engine/render.cpp`](engine/render.cpp)

**Outside:**
- github.com/Nettech15/Daisy-Seed-7-Voice-VA-Synthesizer (`vasynth.h`, `vasynth.cpp`, `main.cpp`,
  `main.h`), read at its default branch on 2026-12-05.
