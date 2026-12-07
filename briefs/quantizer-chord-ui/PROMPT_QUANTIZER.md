<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Prompt: Quantizer UI builder

> Paste everything below the line into a fresh local Claude Code session opened in the `wirescape-lab`
> checkout. Attach (or tell it to read) `briefs/quantizer-chord-ui/CONTEXT.md`.

---

You are building a new UI for the Wirescape **Quantizer** module (`essentials.quantizer`) in the owner's
local build. This is not a lab role job. The lab ticket and PR workflow does not apply (CONTEXT §8).

**Read first, and nothing else unless a step below names it:** `briefs/quantizer-chord-ui/CONTEXT.md`,
`modules/quantizer/README.md`, `modules/quantizer/dsp.h`, `apps/studio/ui/tokens.css`,
`apps/studio/ui/groove-r3-chords.html` (for mockup style only).

**Why:** today's card is the generic auto-layout of 16 params (scale, root, shift, octave, and twelve
note toggles). It is too wide and does not show the scale. Goal: small, quick, clear. **Less is more.**
Follow the spec below exactly. Do not invent extra variants, controls or features, and do not explore
alternatives. If something in the spec is impossible, stop and say why.

You work in **two phases**. Stop after phase 1 and wait for the owner to pick a variant.

## Phase 1: three mockups in one HTML file (UI only, no app code)

Write **one** self-contained file: `apps/studio/ui/quantizer-v1-options.html`. It needs no build: inline
CSS and JS, Plex fonts from Google Fonts as in `groove-r3-chords.html`, and token values copied from
`tokens.css`. Show the three variants side by side at **1:1 pixel size**, each inside a fake Studio card
(white, 14 px radius, 0.5 px border, header with the `QNT` code badge in the blue accent `#2e5f80`, name
"Quantizer", left rail with jacks `Pitch` and `Trig`, right rail with `Pitch` and `Changed`). Under each
card print its letter, its name and its exact width in px.

Each card must be **interactive with fake state**: clicking changes scale, root, notes, shift and octave
the way the real one will. A single **"▶ Simulate"** button at the top of the page drives a fake input
pitch (a slow random walk over 2 octaves, updated at 30 Hz). That gives each card the same live values
the real readouts will give (§ Telemetry below): `note`, `mask`, `in`. Clicking it again stops it. Every
card shows the idle state when stopped.

Shared content in every variant (same words, same order of importance):
1. **Scale title** in Plex Sans 500, 15 px: root plus scale name, e.g. `D Dorian`, `A♭ Minor pent.`,
   `Custom`. For Custom, root is ignored, so show only `Custom`.
2. **The 12 pitch classes**. In-scale notes are filled ink (`#2e2e2d`). Out-of-scale notes are hairline
   outlines. The root has a small notch or dot. The **sounding note** (from `note`, or every bit of `mask`)
   is filled rust `#c2501f` and flashes for `--t-event` 240 ms when it changes.
3. **Live readout**: the sounding note in Mono 11 px, e.g. `→ F♯3` in rust. When idle, show `—` in mute.
4. **Shift** shown as scale degrees (`+2°`, `0°`, `−1°`) and **Octave** as `+1 oct`. Both are small
   steppers (‹ value ›). Click the arrows, or drag the value vertically.
5. **Editing notes**: clicking a pitch class toggles it. If the scale is not Custom, the first click
   **converts to Custom**: copy the current absolute mask (`absMask(scale, root)` from CONTEXT §7) into the
   12 note toggles, then toggle the clicked note and set `scale = 13`. The title then says `Custom`.
6. **Picking the scale**: a compact select showing `SCALE_NAMES` (CONTEXT §7), with ‹ › arrows beside it
   to step through scales. **Picking the root** is described per variant.

### Variant A: "Ring" (width 232 px)
- A **12-note circle**, 148 px across, C at the top, clockwise. Each pitch class is a 24 px round dot
  with its name inside (Mono 9 px). Inside the ring, in the centre: the scale title on two lines (`D` big
  at 22 px, `Dorian` at 11 px) and the live readout below it.
- **Root**: drag the ring to rotate it, or press the root name in the centre to open a 12-note popover.
  A small triangle notch outside the ring marks the root.
- Below the ring: one row with the scale select and its ‹ ›, then one row with Shift and Octave steppers.
- Polyphonic input: light every bit of `mask` in rust. Show the `note` (voice 1) dot slightly larger.

### Variant B: "Keys" (width 264 px)
- A **one-octave piano strip**, 248 × 64 px: 7 white keys and 5 black keys. In-scale keys are filled
  (white keys get a graph-ink bar at the bottom; black keys get ink). Out-of-scale keys are plain. The
  sounding key fills rust.
- **Root row** under the keys: 12 tiny chips (`C C♯ D … B`, Mono 8.5 px), with exactly one selected in
  ink. Click a chip to set the root.
- Top: the scale title at left and the live readout at right, on one line.
- Bottom: scale select ‹ › on the left, Shift and Octave steppers on the right, all on one line.
- A small "input needle": a 2 px rust line above the keys at the fractional position of `in`, showing how
  far the incoming pitch is from the note it snapped to.

### Variant C: "Column" (width 176 px, the narrowest)
- A **vertical 12-row ladder**, B at the top and C at the bottom, like a piano roll turned on its side.
  Each row is 18 px high: note name (Mono 9 px) on the left, then a bar. In-scale rows have a filled ink
  bar, out-of-scale rows a hairline. The root row's name is bold with a dot. The sounding row's bar is
  rust, and its row glows with `--rust2`.
- **Root**: click a note name (the left part of a row). Toggle a note: click its bar (the right part).
- Top: the scale title (2 lines) and the readout. Bottom: scale select ‹ › on one line, and Shift and
  Octave on the next.

When done, print the path of the HTML and **stop**. Do not start phase 2 until the owner names A, B or C
and any changes.

## Phase 2: build the chosen variant in Studio and the DSP

Only after the owner picks. Touch **only** these files:

1. `modules/quantizer/dsp.h`: add readouts (they do not change audio; output must stay bit-identical):
   ```cpp
   static constexpr std::array readouts{
       ws::readout("note", "Note", -1, 127, "", 0, 0),   // voice 1 output MIDI note, -1 = none yet
       ws::readout("mask", "Notes", 0, 4095, "", 0, 0),  // OR of output pitch classes of all held voices
       ws::readout("in", "Input", -1, 127, "", 0, 2)};   // voice 1 input in MIDI semitones (float)
   ```
   At the **end** of `process()`, in both the constant and the per-sample paths, write them from the
   voice state: `note = voices[0].has ? out_note + 60 : -1`, clamped to 0..127. `mask` = OR of
   `1 << ((out_note % 12 + 12) % 12)` over voices `c < n` with `has`. `in` = the last input sample of
   channel 0 × 12 + 60. Write -1 for `note` and `in` when `n == 0`. Use no allocation and no branches
   that depend on the UI. Add one test in `tests.cpp` that checks `note` and `mask` after a block with a
   known input, and keep every existing test passing.
2. `apps/studio/src/theory/scales.ts`: create it exactly as CONTEXT §7 says, unless it exists.
3. `apps/studio/src/panels/widgets/QuantizerPane.ts` (+ `quantizer.css` next to it): the chosen variant,
   ported from your mockup. Root element class `qnt-pane`. Read params with `getValue`. Write with
   `setValue(id, v, commit)`, committing only on the last write of a gesture: the convert-to-Custom
   action writes 13 values, and only the last one commits. Bind `ticker.bind(moduleId, t => …)` and read
   `t.readouts?.[moduleId]`. Ignore `effective`, `outputs` and anything else. Implement `refresh()` to
   repaint from `getValue`. Hide the generic readout rows with
   `.panel-core:has(.qnt-pane) .readouts-pane { display: none; }`.
4. `apps/studio/src/panels/layouts.ts`: add `'quantizer'` to `PaneKind` and `PANE_MIN_W` (the chosen width
   minus 16).
5. `apps/studio/src/panels/panes.ts`: `case 'quantizer': return new QuantizerPane(c);`.
6. `apps/studio/public/panels/essentials.quantizer.json`:
   ```json
   { "code": "QNT", "accent": "blue", "layout": "tall", "width": <chosen width>,
     "panes": ["quantizer"],
     "hidden": ["scale","root","shift","octave","n0","n1","n2","n3","n4","n5","n6","n7","n8","n9","n10","n11"],
     "modPorts": ["scale","root","shift","octave"] }
   ```

**Check before you stop:**
- `cd apps/studio && npm run typecheck`.
- The quantizer tests: `python tools/dev.py test`, or the quantizer test target only.
- One screenshot of the card. Use `npm run dev` with the fake engine, or `python tools/wstest.py shot
  quantizer` from the test repo if that is set up. The fake engine will not send readouts. That is
  expected; the live note only appears in the owner's real build.

Then hand the owner a short list: the files changed, the chosen width, and how to see the live note
(patch a keyboard or LFO into Pitch, cable Pitch out, and keep the card on screen). Commit on a local
branch `ui/quantizer-v1`. Do not push unless the owner asks.
