<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Live sandboxed frames: memory and frame time (P0)

**Status: not measured.** The job that wrote this had no Playwright, no `apps/studio/node_modules`, no
built Studio and no Chromium at `/opt/pw-browsers/chromium`, and no network. The collector and its
tests are committed; `linux-x64.json` holds `unmeasured` in every row (commit 9a970f9, 2026-11-30 ET).

Method (what the collector does): Studio preview with FakeEngine and the 200-module patch from
`bench/offline/ui_frames.cjs`; N = 0, 1, 8, 32 `<iframe sandbox="allow-scripts" srcdoc>` over the canvas,
each a canvas redrawn every rAF; JS heap by CDP `Performance.getMetrics` after GC (main frame only, so
out-of-process iframe cost is not in it); rAF intervals p50, p95, max over 10 s.

Caveats: the iframes are a stand-in, not the P3 panel runtime. Hosted-runner timings are diagnostics.
Windows x64 and Linux arm64: `unmeasured` (no run).

Run: `node bench/panel_frames/panel_frames.cjs` after `cd apps/studio && npm run build`.
