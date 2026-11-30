<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0029 — Module readouts (M8-1a): a module publishes a few values per block, the UI reads them

> **Status: RULED (A166, cloud Architect run 2026-11-30).** Sections 1–8 are the design, as amended by §9. Items still marked **TO VERIFY** are checked by the named build job, which records what it found in its PR.
> Source: `docs/workflow/milestones/M8.md` rows M8-1a/M8-1b; `proposals/0028-owner-directive-plan.md` W2 row M8-1
> (line 63); limitation LR-2 (`modules/guttr/DESIGN.md:233-234`).

## 1. Problem and non-goals
GUTTR has seven live values the package showed (active throats, f0, Rd, jitter %, shimmer %, low-mid
cut, limiter reduction) that have no channel to Studio (`modules/guttr/DESIGN.md:233`). Sequencers and
envelopes want the same. Today the host observes only a fixed engine-side list of taps: parameters,
output samples, osc pitch, event counts (`engine/engine2.h:22-27`), and the sidecar maps them to
hard-coded protocol fields (`host/document/telemetry_taps.h:129-165`; `docs/specs/ENGINE_PROTOCOL.md:178-182`).
A module cannot say anything about itself. `telemetry` in the schema is an untyped `object`
(`docs/specs/protocol.schema.json:1737-1739`).

Non-goals: no audio-rate or per-voice data (that is `scope`/streams, H3b); no module-to-module
channel; no UI-to-module path (that is `setParam`/data slots); no UI design (S-5 owns it, `review: design`);
no change to sound, patches, IDs (W1, W3); no `wire.telemetry` stream capability (H3b stays open).

## 2. Descriptor change (static, like ports)
Add a fixed-size record, declared in the descriptor and never changed after `entry()`:
```
typedef struct ws2_readout {
    uint32_t struct_size; const char *id,*name,*unit;   /* id: stable string, like a port id */
    float minimum,maximum; uint32_t hint; uint32_t decimals;  /* hint: 0 number, 1 bar, 2 count, 3 on/off */
} ws2_readout;
#define WS2_MAX_READOUTS 8u
```
and append `uint32_t readout_count; const ws2_readout *readouts;` to `ws2_descriptor` after
`replace_fade_ms` (`sdk/include/wirescape/module2.h:116-133`). Appending follows the existing additive
pattern (`WS2_MAX_PARAMS` raised "additive, #402", line 19; data slots, lines 103-104, 130).
- **Cap 8.** GUTTR needs 7 (list above); 8 equals `WS2_MAX_DATA_SLOTS` (line 87), so the host's
  fixed arrays are small (8 floats = 32 bytes per instance). A bigger cap is a later additive bump.
- The host rejects `readout_count > WS2_MAX_READOUTS` or a null table like it rejects other bad
  descriptors (`engine/build.cpp:352-353`). Ids must be unique and non-empty. **TO VERIFY**
  `engine/build.cpp:350-360` for the validation style; whether `abi_version` stays 2 or the size check
  alone gates it (`ws2_descriptor.struct_size`); M8 H1 (rename to `wire/module.h`) is open, so use today's header.
- The catalogue gains optional `readouts:[{id,name,unit,minimum,maximum,hint,decimals}]` per module,
  generated from the descriptor like ports and parameters (`docs/specs/ENGINE_PROTOCOL.md:155`;
  generator **TO VERIFY**: `engine/control/module_registry.cmake`, `tools/promote.py:33`). The patch
  document never stores readouts (W3). They are not parameters, not ports, not saved.

## 3. Module side
Append to `ws2_process` (`module2.h:108-115`; old modules already tolerate a shorter struct, see
`sdk/wirescape_sdk.h:19`, `legacy_process_size`): `uint32_t readout_count; float *readouts;`.
- `readouts` points at a host-owned `float[readout_count]`, valid only during `process`. A module that
  declares none gets `readout_count=0`, `readouts=nullptr` and pays nothing (W7 "behaves exactly as before").
- The module writes any subset, any number of times; the host takes the value present **at the end of the
  block**. Rule: write plain finite floats; the host replaces non-finite values with 0 on copy. No call,
  no callback, no heap, no engine header; it is a pointer to floats, so it stays in the portable tier
  (`0013` F1; W7). On Daisy-class hardware the same array is a static buffer the board glue reads.
- An unwritten slot keeps its last value (the host does not clear it), so a module may update a slow
  value (e.g. Rd) every Nth block with no extra work.
- SDK: a small MIT helper in `sdk/include/wirescape/` (e.g. `Readouts` view with `set(i, v)`), plus the
  `WIRESCAPE_MODULE` declaration macro row for readouts (**TO VERIFY** the macro shape in `sdk/wirescape_sdk.h`).

## 4. Host side (audio thread writes, control thread reads, no locks)
Reuse the existing seqlock; do not invent a second one. Today: render writes `Layout::tap_values`/
`tap_counts` (`engine/layout.h:39-40`) between two `tap_sequence.fetch_add` calls with `tap_frame`
(`engine/render.cpp:744-767`); `Engine::read_telemetry` retries up to 3 times and returns frame 0 (never
a torn snapshot) (`engine/render.cpp:869-890`); it is control-owner-only (`engine/engine2.h:46,74`).
- Add `Tap::Readout` (`engine/engine2.h:23`) with `node` and `index = readout slot`; the sampler loop
  (`render.cpp:745-766`) reads from the instance's host-owned float array. One readout = one tap, so the
  seqlock, the layout-swap copy (`render.cpp:855-856`) and `read_telemetry` need no new mechanism.
- The array is per `Instance`, preallocated at build (`engine/build.cpp`, the place that fills
  `tap_values`, lines 432-436), sized `readout_count`, 16-byte aligned; `process` receives its pointer.
  Instance state survives layout swaps, so a kept module keeps its last values (**TO VERIFY**:
  `engine/types.h` Instance lifetime vs `Layout` lifetime; if the array must live in `Layout`, copy it as
  `render.cpp:855` does for taps).
- Cost: one relaxed float store per subscribed readout per block; zero for modules with none and for
  unsubscribed instances (see 5). Realtime rules hold: no allocation, lock, I/O, exception, JSON
  (`AGENTS.md` Rules; W6 "wait-free, bounded").
- Control side: `host/document/telemetry_taps.h` (`sample`, line 128) already turns taps into JSON on the
  control thread at the telemetry tick; it gets a `Field::Readout` case that emits the id/value pair.
  No module ID appears in core code: the tap plan is built from the descriptor's readout table (W5; the
  grep in section 6 enforces it).

## 5. Protocol (SR17: spec, schema, regenerate, drift check in the same PR)
- **Subscribe, only for instances the UI watches.** New command `subscribeReadouts` `{moduleIds:[uint32]}`
  (replace semantics; empty list = none; at most 8 instances; `limit` error beyond), capability
  `telemetry.readouts` advertised in `hello` (`docs/specs/ENGINE_PROTOCOL.md:155`, capabilities list).
  Unknown module id: `not-found`; module without readouts: accepted, emits nothing. The subscription is
  control-thread state; render only sees which taps exist (taps for unsubscribed instances are not built,
  so no render cost). **TO VERIFY**: whether changing the tap list needs a replan/layout rebuild
  (`engine/edit.cpp:580-590`, `host/document/telemetry_taps.h` plan build). If it does, the alternative
  is "always tap every readout (<=8 floats per declaring instance) and filter at JSON time"; the cost is
  tiny, and this is simpler. The Architect picks one.
- **Push shape:** inside the existing `telemetry` push, new optional key
  `readouts: { "<nodeId>": { "<readoutId>": number, ... } }`. Same 30 Hz cap, latest-sample-wins, same `gen`
  rule, cleared on graph commit (`ENGINE_PROTOCOL.md:178-182`). Absent key or entry = "not available";
  no fabricated values (matches the spec's "actual observations only", section 7 title).
  Non-finite values are omitted. Values are not clamped to `[minimum,maximum]` (display hints only).
- **Schema rows** in `docs/specs/protocol.schema.json`: the `subscribeReadouts` request and reply; the
  `readouts` object (additionalProperties number) under `Telemetry`, which is `type:object` today
  (line 1737), so tighten only the new key; catalogue module gains `readouts` array (additive, optional;
  v0 clients ignore it, `ENGINE_PROTOCOL.md:36`). Drift: **TO VERIFY** the generator/check named in SR17
  (`docs/workflow/STANDING.md:74-76`), and `tests/protocol/`, `host/sidecar/protocol_tests.py`.
- Studio side (S-5, not in this note): the TS client reads `catalogue.readouts` and `telemetry.readouts`.
  No patch field, no app dependency in the module description (the descriptor is app-free).

## 6. Witness module and tests
**Witness: GUTTR** is the real need (7 readouts) but large. Recommended: a **simple witness first** and
GUTTR second. Use `sdk/examples/step_sequencer` (current step index, gate state) or `random_source`
(last value) as the SDK witness: it proves the SDK, ABI, host and protocol with a tiny diff. GUTTR then
adds its 7 declarations as a separate small job (module owner paths `modules/guttr/`), with golden
unchanged (W1). Which one counts as "the witness" for acceptance is an Architect decision.
Tests (all device-free; `AGENTS.md` "Devices off"):
1. **Realtime safety:** extend the existing allocation counters (`engine/control/app_engine_tests.cpp:92`
   `live_allocations`, `engine/control/midi_host_tests.cpp:178`) so a block with readout writes and a
   read from the control thread shows zero allocations; plus a sanitizer/TSAN note if the lab has one
   (**TO VERIFY** CI workflows). The core fixture: writer thread vs reader thread, assert no torn pair
   (module writes `v` and `-v` in two slots; reader never sees mismatch), like `read_telemetry` tests.
2. **Descriptor validation:** cap, duplicate id, null table refused; module with none unchanged
   (`engine/tests/sdk_tests.cpp`, `engine/tests/engine_tests.cpp`).
3. **Schema:** new rows validate; drift check green; negative samples (9 ids, non-number value).
4. **End to end:** sidecar null-audio run (`host/sidecar/protocol_tests.py` style): load patch with
   witness, `subscribeReadouts`, render N blocks, assert `telemetry.readouts` carries the known values at
   <=30 Hz, nothing after unsubscribe, cleared after `loadGraph` with new `gen`.
5. **W5 grep** pasted in the PR: no witness/GUTTR module ID string in `engine/` or `host/` outside tests.
6. **W1/W2:** golden 24 identical; instruction counts for a module with none: no row worse.

## 7. Split for M8-1b (about 300 changed lines each)
| Job | Paths | Content | Depends |
|---|---|---|---|
| J1 SDK header + helper | `sdk/include/wirescape/module2.h`, `sdk/wirescape_sdk.h`, `sdk/template/`, `engine/tests/header_c99.c` | `ws2_readout`, `WS2_MAX_READOUTS`, descriptor and process fields, SDK helper, C99 compile test | M8-1a |
| J2 engine core | `engine/build.cpp`, `engine/types.h`, `engine/engine2.h`, `engine/render.cpp`, `engine/edit.cpp`, `engine/layout.h`, `engine/tests/` | validate, per-instance array, `Tap::Readout`, seqlock copy, torn-read + allocation tests | J1 |
| J3 control + protocol | `host/document/telemetry_taps.h`, `host/sidecar/protocol.cpp`, `docs/specs/ENGINE_PROTOCOL.md`, `docs/specs/protocol.schema.json`, generated files, `tests/protocol/` | catalogue field, command, push key, schema, drift | J2 |
| J4 witness | `sdk/examples/step_sequencer/` (or `random_source`), `host/sidecar/*_tests.py` | declare readouts, write them, e2e test | J3 |
| J5 GUTTR | `modules/guttr/` (module.cpp, panel.json only if the Architect allows) | 7 readouts, golden unchanged | J4 |
Class C (engine writer); one writer in `engine/` at a time (M8.md "Writers"). Merge: architect, contract
review (M8.md row M8-1b). Control paths (`.github/**`, `tools/lab/**`) not touched. S-5 (Studio) is separate, after J4.

## 8. What would overturn this
- A measured instruction-count regression over 1% (W2) on a module with no readouts: move the copy behind a
  per-layout "any readouts" flag.
- Evidence that `Tap` kinds cannot carry a module-owned float array without a layout rebuild per subscribe:
  then always tap, filter at JSON time (section 5).
- GUTTR needing more than 8 values or vector data: raise the cap or open the stream row (H3b).
- The owner choosing `wire/module.h` (H1) first: re-spell the structs, same shape.
- A portable-tier check (`tools/module/check.py`) that flags the new pointer field: then the field moves into a
  fixed-size array inside `ws2_process`.
## 9. Rulings (A166)
1. **Always tap; filter at JSON time.** Every declared readout of every instance is a tap from build on.
   `subscribeReadouts` is control-thread state only and filters the `telemetry` push. It never changes the
   tap list, so it never rebuilds a layout or touches render. The cost is at most 8 relaxed float stores
   per declaring instance per block, and modules without readouts pay nothing. W2's instruction-count row
   guards this.
2. **ABI:** `abi_version` stays 2. The host reads the new descriptor fields and fills the new `ws2_process`
   fields only when `struct_size` covers them, as with data slots. An older module sees the same bytes as
   before.
3. **Non-finite values:** the host copies the raw float. The JSON push omits a non-finite value for that
   readout; it is not replaced with 0. This supersedes the "replaces with 0" sentence in §3.
4. **State across edits (M4):** a kept instance keeps its last readout values across a graph edit with no
   restart. J2 proves it with a test. Whether the array lives in `Instance` or is copied per `Layout`
   like taps (`render.cpp:855`) is J2's choice, recorded in its PR.
5. **Witness:** acceptance uses `sdk/examples/step_sequencer` (current step and gate) as the witness (J4).
   GUTTR (J5) closes LR-2 #797 and keeps golden unchanged.
6. **Split:** J1–J5 as in §7. They run one at a time in `engine/` (M8 "Writers"), merge `architect`, and
   get a contract review. S-5 (the Studio readouts UI, `review: design`) is filed after J4.

Overturned by the conditions in §8. Under the 1% condition, the "any readouts" flag comes first.

**9.7 Schema typing of `telemetry.readouts` (A173, 2026-11-30, lead run on #992).** The restricted schema
subset (`tools/protocol/validate.py` `SUPPORTED`, mirrored by `generate.py` and its templates) has no
`additionalProperties`. Adding a keyword changes the validation oracle and the generated TS and C++
validators, which is new behaviour and its own task, not J3's. In J3 the schema adds `readouts` under
`Telemetry` as `type: object` with a description naming the number values; the non-number negative
sample of §7 item 3 moves to the sidecar test, which asserts that every pushed readout value is a finite
JSON number. The follow-up task Q-5 adds `additionalProperties` (schema form only) to the subset in the
three languages, then tightens the row and adds the schema negative sample. The generated files
(`apps/studio/src/engine/generated/protocol_v0.ts`, `tools/protocol/generated/**`) are SR17 outputs and
part of J3's paths; regenerating them is not a Studio change.

Signed: claude-architect, 2026-11-30
