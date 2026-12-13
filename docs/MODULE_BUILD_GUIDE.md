<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Building a new module with agents (start here)

This is the one page for adding a module to Wirescape 1.x, written for the owner and for any builder agent (ChatGPT, Codex, Claude). New module development and experiments belong in `wirescape-test`; promote a verified folder into the lab under the M3 PROMO-n contract. The owner's mixing set (proposal 0038, A260) is built in the lab, as one scaffold task followed by one DSP task per module. The lab discovers module folders automatically. No engine registration, protocol or ABI change is needed for a module without host services or configuration. Detail behind each step: [SDK_AUTHOR_GUIDE.md](SDK_AUTHOR_GUIDE.md) (§ numbers below point there).

## A. Owner: asking for a module
1. Open an issue titled `Module: <name>`. Describe what it does, how it sounds, the knobs and jacks you want, and any reference (another module or a prototype). That is enough; Compass (or any builder) turns it into a task file.
2. Then paste this into a fresh ChatGPT/Codex agent session:

```text
You are a Wirescape builder (repo kalharbi11/wirescape-test). Read AGENTS.md, then
docs/MODULE_BUILD_GUIDE.md and follow section B exactly for issue #<N>
(task file docs/tasks/<FILE>.md). Claim the issue, build on branch
task/<N>-<slug>, open one draft PR with "Closes #<N>", make CI green,
post the handoff, and ask for a T1 review from another session.
Stop and post a handoff if any Stop in AGENTS.md applies.
```

3. A different agent session reviews it (T1). You test the sound once it merges.

## B. Builder: the checklist (in order)
**0. Read only:**
- `AGENTS.md`;
- the issue and its task file;
- the SDK guide §1–§12 (§15 if you're porting a prototype);
- the closest example:

| Building | Copy from |
|---|---|
| processor (filter, gain, shaper, effect) | `sdk/template/` (smallest), or `modules/vca/` |
| source (LFO, random, noise, S&H) | `sdk/examples/random_source/` |
| notes/sequencer/arpeggiator | `sdk/examples/step_sequencer/` |
| a folder with its own CMake file (preferred for new modules) | `modules/quantizer/` |

**1. Fix the contract first.** Write `modules/<name>/README.md`:
- the module ID (`essentials.<name>` for first-party modules);
- every port and parameter ID, with its hint, unit, range and default;
- what an unpatched input reads, and any normalling;
- poly behaviour (who sets the channel count);
- what goes into saved state.

Once merged, these IDs are permanent (§2). If the task file already lists IDs, use them exactly.

**2. Write the module folder** `modules/<name>/`:
- `dsp.h`: the class (§3–§11). Its `ws::Info{id, name, version}`, ports, parameters and legacy indices are authoritative.
- `module.cpp`: SPDX line, `#include "dsp.h"`, `WS_REGISTER_MODULE(<ns>::<Class>)`. A small module can keep the entire class in this file.
- `tests.cpp`: copy the closest example's tests (§12: frame, rate and channel matrix; reset; state; CONSTANT; extremes; no allocation), then add behaviour tests with independent reference math.
- `DESIGN.md`: "original code", or the ported source with its pinned revision and licence. Porting without a licence entry is a Stop.
- Optional `module.cmake`: only for extra built-in sources/dependencies; use the supplied `module_target` archive target for dependencies and extra sources; use `module_entry_source` for source-local compiler options, never target-wide options that affect other wrappers. Existing special shared-library or test recipes can remain in a folder-local CMakeLists.txt. Ordinary modules need neither. Do not add a built-in `module.json`: the compiled descriptor is the source of truth.

**3. Lab discovery and presentation** (on promotion; no manual engine registrations):

| File | Action |
|---|---|
| `modules/<name>/module.cpp` | Drop the verified folder into the tree. Native and Web discover it with the same glob and generated registry. |
| `modules/<name>/presentation.json` | Ship the reviewed presentation with the same ID and port/parameter IDs. Add `"keywords": [...]` (3+ lowercase search words that are not the name: type, function, abbreviations such as vco or lfo, use, named inspirations such as mutable or modal). Studio's module search and double-click palette match them, and `tests/module-search.spec.ts` fails when a module has fewer than 3. `tools/gen_ui_catalogue.py` merges it; the stock `apps/studio/public/catalogue-presentation.json` is frozen since A123, so do not edit it. Enforced by `tools/foundation/tests/test_ui_catalogue.py`. |
| `bench/module_sets.json` | Append the approved ID to `experimental`; do not change the frozen Golden set. Enforced by `abi2_wire_describe_equality` (`tools/mb1/test_wire_describe.py`). |
| `tools/foundation/fixtures/promotion_pins.json` | Append the folder name to `promoted_presentation`, keeping the list sorted. Enforced by `tools/foundation/tests/test_ui_catalogue.py`. |
| Generated catalogue (regenerate) | Run `python tools/gen_ui_catalogue.py --describe build/native/wire-describe` after the build. Enforced by `abi2_wire_describe_equality`. |
| `host/sidecar/testdata/s0_catalogue.ndjson` | Update it from the regenerated catalogue, and add a bullet to `host/sidecar/testdata/S0_PROVENANCE.md` that gives the new size and sha256. Enforced by `abi2_sidecar_snapshot_tests`. |
| `docs/PATCH_DESIGNER_GUIDE.md` | Add a section covering ports, ranges, normalling and one usable wiring. No test enforces this; the reviewer checks it (C, "the patch guide is updated"). |
| `apps/studio/public/wirescape_modules.json`, `tools/foundation/fixtures/known_module_ids.txt`, `tools/mb1/descriptor_inventory.json` | Generated by `tools/gen_ui_catalogue.py` from the rebuilt `wire-describe`; never hand-edit them. |

**4. Patch-facing docs, in the same PR:**
- a section in `docs/PATCH_DESIGNER_GUIDE.md` covering ports, ranges, normalling and one usable wiring;
- optional: a custom card layout in `apps/studio/src/panels/layouts.ts` (otherwise the generic panel is used);
- optional: a library patch in `apps/studio/patches/` (see its README).

**5. Run locally** (devices stay off):

```sh
python tools/dev.py build --headless
python tools/gen_ui_catalogue.py --describe build/native/wire-describe
python tools/gen_ui_catalogue.py --check --describe build/native/wire-describe
python tools/dev.py test
cd apps/studio && npm ci && npm test
```

No local build (e.g. ChatGPT without a shell)? Push the draft and let CI build it. Read the failing job's log tail, not the whole log.

**6. PR and handoff:**
- **PR body:** `Closes #<N>`, tier T1, the test results, `Patch guide impact: updated`, and anything this guide didn't explain.
- **Mark ready** when guard, linux-arm64, windows-x64 and sanitizers are green.
- **Handoff:** post the template from `AGENTS.md`.
- **Pi CPU check:** heavy DSP (FFT, many voices, convolution) adds a `pi-run:` CPU line (§12).

## C. Reviewer (another session, T1)
Check:
- IDs match the task;
- The descriptor's stable legacy indices and port/parameter IDs match the contract;
- §8 realtime rules in `process`/`reset` (no allocation, locks, I/O or logging);
- the tests use independent math and include the no-allocation test;
- folder discovery works without core registration edits; the native projection, known IDs and generated UI catalogue agree with wire-describe;
- the patch guide is updated;
- the required checks are green on the exact head.

Then post `Approved for merge <sha7>` and a `Signed:` line.

## Stops (post a handoff, set `status/blocked`)
Any of these stops the build:
- editing `sdk/include/wirescape/*.h` or `sdk/*.h`;
- changing an existing module's IDs;
- a new dependency;
- ported code without a licence;
- loosening a test;
- engine, sidecar or protocol edits (those make it T2).
