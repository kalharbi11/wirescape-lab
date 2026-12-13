<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Browser version (WEB1)

The real engine compiled to WebAssembly, running in an AudioWorklet behind the Studio UI.
Built and tested by `.github/workflows/web-demo.yml`; deployed to GitHub Pages from `main`
once Settings → Pages → Source is set to GitHub Actions. Internals: [DESIGN.md](DESIGN.md).

## Works
- Every module discovered by the generated built-in registry except `osc.*`. The list is
  not kept by hand: `web_module()` in `web_engine.cpp` filters the engine catalogue, and
  `web_engine_tests` checks that the web catalogue equals the engine catalogue minus that
  prefix. A newly registered module appears in the browser with no extra change.
- MIDI input through Web MIDI (Chrome, Edge and other Chromium browsers). Settings › MIDI ›
  Connect MIDI asks the browser for access (only on that click; a visitor who already allowed it
  is reconnected at start). Connected inputs start enabled and hot-plug; each has the usual
  Enabled switch. `midi.in` modules take raw MIDI from their chosen input or every enabled one,
  and the Keyboard module plays from every enabled input, as in the desktop app
  (`wsw_midi`, see DESIGN.md). Browsers without Web MIDI (Safari, Firefox without the add-on)
  say so in Settings and keep working without it.
- Starter and curated patches whose modules are all in that catalogue; others are hidden.
- Computer and on-screen keyboard, live telemetry (cable values, scope), SAVE and SHARE links.
- Macro Oscillator: the AudioContext is opened at 48000 Hz. Where the browser refuses that rate
  it falls back to the browser's rate and the existing Macro sample-rate error is shown.

## Does not work (yet)
- No MIDI output, SysEx, MIDI Learn, MIDI activity lights or the controller monitor stream.
- No OSC: `osc.*` modules are refused; there is no WebSocket relay.
- No live edits: every edit is a `loadGraph` that rebuilds the graph and crossfades from the old
  one over 480 frames (10 ms at 48 kHz). There is no `applyGraph`, so edits restart module state.
- No audio device selection: the browser's default output only.

## Local build (devices off)
```
cmake -S targets/web -B build/web-native -G Ninja && cmake --build build/web-native && ctest --test-dir build/web-native
# with Emscripten 3.1.74 active:
emcmake cmake -S targets/web -B build/web-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/web-wasm
cp build/web-wasm/wirescape.wasm apps/studio/public/web/
cd apps/studio && npm ci && npx playwright test -c playwright.web.config.ts
```
