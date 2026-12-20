<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Browser version (WEB1)

The real engine compiled to WebAssembly, running in an AudioWorklet behind the Studio UI.
Built and tested by `.github/workflows/web-demo.yml` (the `tests-web/` specs run on Chromium and
Firefox); deployed to GitHub Pages from `main` once Settings → Pages → Source is set to GitHub
Actions. Internals: [DESIGN.md](DESIGN.md).

## Works
- Every module discovered by the generated built-in registry except `osc.*`. The list is
  not kept by hand: `web_module()` in `web_engine.cpp` filters the engine catalogue, and
  `web_engine_tests` checks that the web catalogue equals the engine catalogue minus that
  prefix. A newly registered module appears in the browser with no extra change.
- Browsers: Chrome, Edge and other Chromium browsers; Firefox and Firefox-based browsers (Zen).
  Safari is not tested. The build uses wasm SIMD and native wasm exceptions, so it needs Chrome 91+,
  Firefox 100+ or Safari 16.4+ (iOS 16.4+).
- Audio the browser stops by itself (iPhone: app switch, screen lock, a call, the silent switch)
  comes back when the page is visible again or on the next tap; a "Sound paused" notice shows
  meanwhile (`WebBridge.keepRunning`). Simulated in `audio-resume.spec.ts`, not run on an iPhone.
- MIDI input through Web MIDI (Chrome, Edge, other Chromium browsers, Firefox and Firefox-based
  browsers; Firefox first asks to install a small site-permission add-on). Settings › MIDI ›
  Connect MIDI asks the browser for access (only on that click; a visitor who already allowed it
  is reconnected at start). Connected inputs start enabled and hot-plug; each has the usual
  Enabled switch. `midi.in` modules take raw MIDI from their chosen input or every enabled one,
  and the Keyboard module plays from every enabled input, as in the desktop app
  (`wsw_midi`, see DESIGN.md). Browsers without Web MIDI (Safari) say so in Settings and keep
  working without it.
- Starter and curated patches whose modules are all in that catalogue; others are hidden.
- Computer and on-screen keyboard, live telemetry (cable values, scope, a meter per Output), SHARE links.
- Save and Open: a patch library in the browser (IndexedDB, `src/web/library.ts`); Save asks for a
  name and can still download the file. Autosave is unchanged.
- Sequencer / Drum Machine / Groove data edits (`setData`), transport play/stop/BPM, output level
  with the desktop limiter (Settings), Restart engine. Sound Field recordings download separately
  (`wirescape-recordings.bin`, 4.5 MB) only when a patch uses Sound Field.
- Live edits, as on desktop: add/remove module, connect/disconnect, `applyGraph` (undo, redo,
  preset loads) keep every other module's state (tails, LFO phase, sequencer position, held notes).
  A removed module's output fades over 5 ms. Only `loadGraph` (opening a patch) and an edit the
  engine cannot replan rebuild the graph and crossfade from the old one over 10 ms. The engine
  declares `applyGraph`; an older `wirescape.wasm` without it keeps Studio on `loadGraph`.
- Status bar CPU: the worklet's measured render load (time in `process()` over the blocks'
  real-time budget, per ~0.5 s). Dropouts: Chrome's `AudioContext.playbackStats` underrun count;
  other browsers report none (they do not expose one).
- Macro Oscillator: the AudioContext is opened at 48000 Hz. Where the browser refuses that rate
  it falls back to the browser's rate and the existing Macro sample-rate error is shown.

## Does not work (yet)
- No MIDI output, SysEx, MIDI Learn, MIDI activity lights or the controller monitor stream.
- No OSC: `osc.*` modules are refused; there is no WebSocket relay.
- No audio device selection: the browser's default output only.

## Local build (devices off)
```
cmake -S targets/web -B build/web-native -G Ninja && cmake --build build/web-native && ctest --test-dir build/web-native   # web_live_edits covers live edits
# with Emscripten 3.1.74 active:
emcmake cmake -S targets/web -B build/web-wasm -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/web-wasm
cp build/web-wasm/wirescape.wasm build/web-wasm/wirescape-recordings.bin apps/studio/public/web/
cd apps/studio && npm ci && npx playwright install firefox
npx playwright test -c playwright.web.config.ts                      # both browsers
npx playwright test -c playwright.web.config.ts --project=firefox    # or one
```
`WIRESCAPE_CHROMIUM` points at the Chromium to use. The config's web server line is POSIX shell; on
Windows build with `VITE_WIRESCAPE_WEB=1`, run `npx vite preview --port <free port>` and set
`WIRESCAPE_LIVE_URL=http://localhost:<port>/`. Playwright's Firefox build (checked: 132, build
v1466) has no optimizing WebAssembly tier, so the engine runs several times slower there than in a
released Firefox or Zen: CPU readings under Playwright Firefox are pessimistic, and no test asserts
an upper bound.
