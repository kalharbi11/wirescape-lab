<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Web demo engine (`targets/web`)

A standalone CMake project that compiles only Qt-free, device-free sources:
`engine/engine2.cpp`, `engine/control/app_engine.cpp` (builtin catalogue),
`host/document/runtime_patch.cpp`, the voice allocator and the
pinned Plaits sources used by the Macro Oscillator. No PortAudio, libremidi,
threads, files or sockets.

- **Native build** produces `web_engine_tests` (CI, device-free).
- **Emscripten build** (`emcmake`, pinned `EMSDK_VERSION` in the workflow) produces
  a standalone `wirescape.wasm` (`-sSTANDALONE_WASM --no-entry`, native wasm
  exceptions). There is no Emscripten JS glue: `apps/studio/public/web/ws-processor.js`
  instantiates it inside the AudioWorklet with a few WASI stubs (clock, random,
  discarded stdout).

**Threading.** Commands (`wsw_command`) and renders (`wsw_render`) run on the
worklet thread, between render quanta. There is no cross-thread state.

**Graph commits.** A commit parses JSON and builds the candidate with
`load_runtime_patch` on the worklet thread. Incremental edits and `applyGraph` then
replan the live engine as the sidecar does (`app_engine_replan`, deadline
`3e9 * max_block / sample_rate` ns): retained instances keep their state, removed
ones fade over the 5 ms edge ramp, and held notes, telemetry and MIDI routes carry
over. The engine is built with `Config::inline_adoption`, so the replan adopts the
new layout inside the command: the worklet is single-threaded and commands run
between renders, so the render can never be mid-block. Any refused replan, and
every `loadGraph`, falls back to building the graph afresh and crossfading from the
old one over 10 ms (old graph panicked, held notes dropped). That includes
`WS2_CAPACITY` (A75: two quick config edits to one module, the second while the
first replacement still fades): the sidecar answers it `busy` or defers it
(`configDeferred`), but this engine advertises neither, and Studio would roll a busy
edit back.
Retired layouts are freed by `refresh_latency()`, called from `wsw_telemetry`, which
`ws-processor.js` runs about 30 times a second whether or not Studio polls, and
never inside a render.

`applyGraph` mirrors `Session::reconcile_graph`: an instance is kept when its type
and construction bytes (`module_construction_bytes`) are unchanged; kept instances
get their parameter differences as `WS2_PARAM` events on producer 0, and from the
first refused event on, those parameters are listed in `unapplied` and reverted in
the document. The reply carries `result: {path: "live"|"restart", replaced, unapplied}`,
which `WebBridge.ts` forwards. The engine announces `applyGraph` in its catalogue's
`capabilities`, and the bridge adds that to `hello`, so a stale wasm never claims it.
`telemetry.readouts` is announced the same way: `subscribeReadouts` fills the set that
`telemetry.sample` filters by, as `Session` does, and the catalogue lists each module's readouts.
Unlike the sidecar, the web engine does not refuse a reused module ID; Studio never
reuses one through `addModule`, and an `applyGraph` that brings an ID back builds a
fresh instance while the old one's tail fades.

This code lives outside `host/sidecar`, and the sidecar stays the reference.
`web_engine.cpp::execution` and `reconcile` mirror `Session::execution` and
`Session::reconcile_graph`. Keep them in step when the protocol changes; the shared
Studio conformance work (#250) is the long-term fix for drift.

**Data, transport, output level.** Mirrors `Session`: `execution()` runs `migrate_io_module` and
`materialize_groove_legacy_data`; `setData` packs with `ws::data_layout::pack_data_slot` and validates
with `app_engine_data_validator`; the catalogue lists each module's `data_slots`. `setTransport`
keeps the transport across edits (`carry_transport`); only `loadGraph` takes it from the document.
`setOutputGain` ramps a gain after the meters and runs the desktop soft limiter (`ws_output_sample`,
`host/include/wirescape/output_policy.h`). Meters are per `essentials.output` (Session's
`app_engine_channel_peak`); the scope stays the first output. Capabilities: `transport`,
`outputGain`. `wsw_status()` gives the `status` push body (transport, `outputGainDb`).

**Commit cost.** `applyGraph` whose candidate differs from the live patch only in `ui`, module
`parameters` and modulation `amount` skips the build: `retune()` sends the parameter events and
`set_mod_amount`. Otherwise the candidate is built with `Config::prepare_like` = the live engine, so
instances the replan will keep are borrowed without running module `prepare()`, and
`Config::prepare_once` stops `add_node` from preparing a module that `prepare()` then prepares
again (both default off: desktop unchanged; replan refuses a borrowed instance it would not keep).
Proven bit-identical in `web_live_edits` (`live_reuse`, `live_retune`). Measured on a 40-module
patch (Node, wasm): one parameter 25 → 2.5 ms, add/remove/connect 24-29 → 7-10 ms, `loadGraph`
~17 ms after the first. What remains in a structural edit is engine per-node buffer setup (event
budgets, channel buffers, ~0.15 ms a node), the JSON dump and reparse inside `load_runtime_patch`
and candidate copies. Memory: wasm memory never shrinks, but retired engines are freed and reused:
163 MB after the first load, 176 MB after the second, still 176 MB after 13. `-flto`
(`-DWS_WEB_LTO=ON`): 4 % smaller, no measurable speed change, so off. Timing script:
`local/web-cpu/commit-cost.mjs`; native: `web_engine_tests --bench <patch>`.

**Sound Field recordings** are not in `wirescape.wasm`: the Emscripten build generates them as
`wirescape-recordings.bin` (`recordings.py --asset`; the desktop `recordings_data.cpp` is
byte-identical), the wasm has a zeroed buffer (`wsw_recordings`), and `WebBridge.ts` fetches the
file once per engine before the first command that names `essentials.sound_field`.

**Telemetry off the audio thread.** Replies, telemetry and status leave the worklet as transferred
`Uint8Array` bytes and are decoded on the main thread; commands arrive as bytes. While the page is
hidden the worklet calls `wsw_settle()` (frees retired layouts) instead of building telemetry.
`app.restartEngine` makes a new worklet node from the compiled module (new session and `hello`).

**Load meter.** `ws-processor.js` times each `process()` call (render, copy to the output, the
30 Hz telemetry) and sums it with the frames rendered; every ~0.5 s it posts
`{kind:'load', cpu}` = busy ms / (frames / rate × 1000) × 100, and `WebBridge.ts` turns that
into a protocol `status` push with `audio.cpuPercent` (the sidecar's callback meter, averaged).
Chrome and Firefox have no `performance` in `AudioWorkletGlobalScope`, so the clock is
`Date.now()` (whole ms) unless a browser adds `performance.now()`; summed over the window the
whole-ms readings average out. Checked against a fine clock (a cross-origin-isolated probe with
a SharedArrayBuffer timer): Firefox/Zen within ~1 point, Chrome within ~2 points (it can read 0
below ~1 %, where its audio thread wakes in step with the millisecond). Per block the meter only
adds two clock reads and number fields; no objects. `audio.dropouts` is Chrome's
`AudioContext.playbackStats.underrunEvents` where it exists, else 0.

**Scope.** `osc.*` modules are hidden from the catalogue and refused as
`unknown-module`. Audio-device and OSC commands are answered by the TS bridge
(empty audio device list, ignored selections).

**Web MIDI.** `WebBridge.ts` owns `navigator.requestMIDIAccess` (asked only from a click),
answers `listMidiDevices` / `setMidiEnabled` with the browser's inputs (`Device.id` is
`name|port id`, `system_name` the port id) and pushes `devices` on changes. It posts each
1-3 byte MIDI 1.0 message to the worklet, which calls `wsw_midi(source, bytes, size)`, and
the list of enabled inputs, which becomes the internal `web.midiSources` command. The engine
side mirrors the desktop path: MIDI 1.0 bytes become UMP as in `host/midi` `Service::midi1`
(SysEx and malformed bytes dropped), and routes are rebuilt on every commit as in
`engine/control/midi_host.cpp` `subscriptions()`: `midi.in` gets raw UMP from its configured
`endpoint`/`system_name` or every enabled input, `host.keyboard` gets Note On/Off from every
enabled input. Events are enqueued `Immediate` on producer 0 (the worklet thread is the only
thread); a refused release panics the graph. An input that is switched off or unplugged is
released with a source choke first.

**Third-party.** The same pins as the native build: nlohmann/json `9cca280`
(MIT) and pichenettes eurorack `f4cfa76` / stmlib `e3bd7c9` (MIT), with the
macro_oscillator patches applied. The build tool is Emscripten (MIT/UIUC), and
nothing from it is vendored.
