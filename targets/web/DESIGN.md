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

**Not the product's realtime path.** A graph commit parses JSON, builds the
candidate with `load_runtime_patch` and crossfades over 10 ms from the old graph,
all on the worklet thread. That is acceptable for a demo and is why this code
lives outside `host/sidecar`. The sidecar's D5 and live-replan paths stay the
reference. `web_engine.cpp::execution` mirrors `Session::execution`. Keep them in
step when the protocol changes; the shared Studio conformance work (#250) is the
long-term fix for drift.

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
