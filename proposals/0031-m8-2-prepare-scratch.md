<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0031 — Prepare-time scratch (M8-2): a module borrows memory during `prepare`; the host takes it back

> **Status: RULED (A169, cloud Architect run 2026-11-30).** Sections 1–8 are the design as amended by §9.
> Source: `docs/workflow/milestones/M8.md` row M8-2 (line 30); limitation LR-6 (lab #800; wirescape-test LR-6;
> `modules/guttr/DESIGN.md:241-242`); portability `proposals/0013-portability.md` F2 (line 45).
> Items marked **TO VERIFY** are checked by the named job. Line numbers are as read on 2026-11-30.

## 1. Problem and non-goals
Today a module can already get memory in `prepare`: `ws2_host.alloc(ctx,bytes,align,hint)`
(`sdk/include/wirescape/module2.h:62-65`), implemented by `Instance::allocate` (`engine/instance.h:60-74`).
Every block it returns stays on `Instance::allocations` until `clear_instance()` (`instance.h:55-58`),
i.e. until the instance is destroyed. There is no "borrow and give back". GUTTR needs 768 KB of FFT scratch
only while `prepare` builds its tables (`modules/guttr/DESIGN.md:126,241`); it stays allocated for the
life of every instance. The only real need found is that one (grep of `modules/` for `new`, `vector`,
`malloc`: only `modules/guttr/benchmark.cpp:47,115` (tool code) and test support allocate;
`modules/guttr/dsp.h:53` is a single permanent `WS2_LARGE` block). So the need is real but single-module.
Non-goals: no scratch in `process` (persistent buffers stay `FAST`/`LARGE` allocs); no sharing between
instances; no change to sound, patches, IDs or `abi_version` (2).

## 2. Descriptor change (declared, like memory today)
The size is config dependent (GUTTR's depends on sample rate), so it goes where memory is already
declared: append to `ws2_memory` (`module2.h:79`, today `fast_bytes,large_bytes,alignment`):
```
size_t scratch_bytes, scratch_alignment;   /* prepare-time only; 0 = none; alignment 0 = 32 */
```
- Appending is gated by `ws2_memory.struct_size` exactly as the host already initialises it
  (`engine/build.cpp:64`: `ws2_memory memory{sizeof(memory),0,0,0}`); an old module that writes only
  the old size leaves the new fields 0. The SDK adapter fills them from an optional
  `T::memory_requirements` return (`sdk/wirescape_sdk.h:276-279`).
- **Cap 64 MiB** (`Instance::allocate` already refuses above 128 MiB, `instance.h:63`; GUTTR needs 0.75).
  Alignment must be a power of two, at most 4096; the host raises it to 32 like `allocate` (`instance.h:66`).
- **TO VERIFY order:** `setup` calls `prepare` (`build.cpp:63`) before `memory_requirements` (`build.cpp:65`),
  and `memory_requirements` takes a `ws2_config` only. J2 must call it first, or add a second early call;
  the post-prepare check at lines 65-66 must still run on the permanent total.

## 3. Module side
Append to `ws2_config` (`module2.h:67-70`): `void *scratch; size_t scratch_bytes;` (both 0 when none).
`prepare(self,config,host)` is the only call that sees them (`module2.h:121`; `build.cpp:63`).
- **Lifetime: the `prepare` call.** The host frees it when `prepare` returns, success or failure. The
  module must not keep the pointer, not read it from `reset` or `process`, and must leave nothing in it
  that its permanent state points at. Contents on entry are unspecified (not zeroed), so no clearing cost
  for modules that do not ask.
- **Reset:** the M8 row says "releases it at reset"; reset runs many times on live instances
  (`engine/render.cpp:828`, `engine/edit.cpp:36`) and never re-runs `prepare`, so there is nothing to
  release there. Recommendation: release at the end of `prepare` (open point 1).
- **Edit with a kept instance (M4):** a kept instance is not re-prepared; `setup` runs only for new or
  rebuilt nodes (`build.cpp:367,453`; **TO VERIFY** `engine/edit.cpp` replace path), so an edit never needs
  scratch again and cannot restart a kept module. A replaced node (different module, `adopt`,
  `module2.h:131`) prepares its new instance with its own scratch, off the audio thread.
- SDK: `ws::Setup` (`sdk/wirescape_sdk.h:124`) gains `scratch()` returning a `{ptr,bytes}` view; no engine
  header, no OS call (0013 F1, line 43). GUTTR then drops its FFT buffer from its permanent layout.

## 4. Host side
- In `Engine::Impl::setup` (`engine/build.cpp:41`): after `query_ports`, read `scratch_bytes`; allocate one
  aligned block with `::operator new(..., std::nothrow)` on the control thread (same call as
  `instance.h:67`), put pointer and size in the `ws2_config` it builds (lines 44-50), call `prepare`,
  then free it unconditionally, before `finish_prepare`. It is never put on `Instance::allocations`, so
  it cannot leak into `clear_instance()` and is not counted in `requested_fast/large`.
- Failure: `fail(...)` like `build.cpp:60,63`. Nothing of scratch exists after `prepare`, so `process` allocates nothing
  (counters: `engine/control/app_engine_tests.cpp:92`).
- Concurrency: `setup` runs on the control thread during build/prepare (`build.cpp:453`), never in render.
  One scratch block is live at a time (nodes set up serially, `build.cpp:452-453`): peak is the largest, not the sum.

## 5. Daisy-class story and protocol
Protocol: none; scratch is not in the patch, catalogue or telemetry.
`0013` F2: all memory is declared before `prepare` and host-allocated (line 45). On firmware the host glue
takes `scratch_bytes` from the same declaration and hands a pointer into a **static arena shared by all
instances' prepare calls**: a bump region reused after each `prepare`, sized at link time to the largest
declared scratch. No heap, no OS call, deterministic for the patch-to-firmware path. Whether SDRAM
holds 0.75 MB at the Daisy's RAM is a fact for `facts/` (0013 S5, line 185), unmeasured here.

## 6. Tests and witness
Witness: **GUTTR** is the only consumer (J4, module owner). A tiny SDK witness first: `sdk/examples/random_source`
(or a new test module in `engine/tests/sdk_tests.cpp`) declares 4 KB and fills it in prepare.
1. Header: `engine/tests/header_c99.c` compiles with the new fields; struct_size gating: an old-size
   `ws2_memory` gets 0 scratch (no crash, unchanged behaviour).
2. Core: a test module records the scratch pointer in `prepare`; assert non-null, aligned, the size
   asked, and (via a counting `operator new/delete` or sanitizer) that the block is freed before `setup`
   returns and `allocations` is unchanged. `prepare` failure still frees. A request over the cap fails.
3. Edit (M4): keep a node through an edit (`engine/tests/staged_tests.cpp` style); assert its `prepare`
   is not called again and the audio stays continuous; add a node with scratch in the same edit, and assert
   it prepares off the audio thread.
4. GUTTR: golden 24 identical (W1); `memory_requirements().large_bytes` falls by about 768 KB; its
   `DESIGN.md` limitation (line 241) and the LR-6 row are closed in the same PR.

## 7. Split (about 300 changed lines each; one `engine/` writer at a time, M8.md line 64)
| Job | Paths | Content | Depends |
|---|---|---|---|
| J1 SDK header + helper | `sdk/include/wirescape/module2.h`, `sdk/wirescape_sdk.h`, `engine/tests/header_c99.c` | `ws2_memory` and `ws2_config` fields, `Setup::scratch()`, C99 test | M8-2 ruling |
| J2 engine | `engine/build.cpp`, `engine/instance.h`, `engine/tests/sdk_tests.cpp`, `engine/tests/staged_tests.cpp` | order fix, allocate/free around prepare, validation, tests 1-4 | J1 |
| J3 GUTTR | `modules/guttr/dsp.h`, `modules/guttr/tests.cpp`, `modules/guttr/DESIGN.md` | move FFT scratch to prepare scratch, close LR-6 | J2 |
Class C; merge `architect`, contract review (M8.md row M8-2). Control paths untouched.

## 8. What would overturn this, and open points
- A module found that needs scratch in `process` or at reset time (e.g. a block-sized work buffer
  larger than `FAST` RAM): then a separate `process`-time arena, a different design.
- Measurement that the 768 KB held per GUTTR instance is not a real cost on the target (Daisy fact S5, or
  desktop RAM at 16 voices-per-instance counts): LR-6 would then be a nice-to-have; stop after J1.
- The host unable to call `memory_requirements` before `prepare` without an ABI change: then `scratch_bytes`
  moves to a descriptor field computed from the sample rate by a new callback, same shape.
- M8 H1 (rename to `wire/module.h`) landing first: re-spell the structs only.
**Open points (recommendation first):**
1. **Release at end of `prepare`, not at reset.** Recommended; reset is per-block-rate and never re-prepares.
   Alternative: keep the M8 row wording; the module then could rely on scratch in reset, which a kept
   instance would not have after an edit, a hidden M4 hazard. Architect to confirm reading of the row.
2. **Declare in `ws2_memory`, pass in `ws2_config`** (above), not a new `ws2_host` free callback. A
   `host->release(ptr)` callback is smaller to add but lets modules free late or twice, and does not
   give Daisy a fixed arena.
3. **Cap 64 MiB.** Recommend; GUTTR needs 0.75 MiB, the existing alloc cap is 128 MiB.
4. **Not zeroed.** Recommend; zeroing costs time, and GUTTR fills what it uses.
5. **Order of `memory_requirements` vs `prepare`** (`build.cpp:63-65`): recommend one early call to read
   scratch plus the existing late check kept. TO VERIFY side effects of calling it twice (SDK adapter, line 276, is pure).
6. **Witness:** GUTTR alone, or an SDK example first? Recommend a small test module in `sdk_tests.cpp`, then GUTTR.
## 9. Rulings (A169)
1. **Scratch is released when `prepare` returns**, whether it succeeds or fails, not at reset. The M8 row's "at reset"
   wording is amended to match. Reset never re-prepares, and a kept instance is never re-prepared, so edits do
   not restart anything (M4).
2. Declared in `ws2_memory` and passed in `ws2_config`, both appended and `struct_size`-gated. No `ws2_host` free
   callback. `abi_version` stays 2.
3. The cap is 64 MiB. Alignment is a power of two up to 4096, raised to 32. The memory is not zeroed.
4. `memory_requirements` is pure by contract: it depends only on `ws2_config`. `setup` calls it once before
   `prepare` to read `scratch_bytes`, and keeps the existing check after `prepare`.
5. The witness is a test module in `engine/tests/sdk_tests.cpp`, then GUTTR (J3), which closes LR-6 #800 with golden
   unchanged.
6. **Order with M8-1b:** both change `module2.h` and `engine/`, so they share the one `engine/` writer.
   - M8-2 J1 waits for M8-1b J1.
   - M8-2 J2 waits for M8-1b J2.
   - M8-2 J3 waits for M8-1b J5, because both change GUTTR.

Overturned by §8, or by a second module that needs scratch outside `prepare`.

Signed: claude-architect, 2026-11-30
