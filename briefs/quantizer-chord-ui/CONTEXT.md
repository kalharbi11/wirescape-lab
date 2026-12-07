<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Quantizer and Chord UI: shared context (read this before your prompt)

Checked against the lab tree at `2e4460c` (2026-12-05). Paths are relative to the
`wirescape-lab` checkout. Both builder agents read this file. Do not re-research what it states.

## 1. Where things are
| What | Path |
|---|---|
| Quantizer DSP | `modules/quantizer/dsp.h` (239 lines), `README.md`, `presentation.json` |
| Chord DSP | `modules/chord/dsp.h` (224 lines), `README.md`, `presentation.json` |
| Studio panel overrides | `apps/studio/public/panels/<module id>.json`. A file loads only if its id is listed in `apps/studio/public/panels/index.json` |
| Panel override type | `apps/studio/src/panels/layouts.ts` (`PanelOverride`, `PaneKind` line 16, `PANE_MIN_W` line 116) |
| Pane registry | `apps/studio/src/panels/panes.ts` (`buildPane`, `PaneContext`, `Pane`) |
| Card builder | `apps/studio/src/panels/PanelBuilder.ts` (readouts at ~line 180) |
| Readout rows widget | `apps/studio/src/panels/widgets/Readouts.ts` |
| Example custom pane | `apps/studio/src/panels/widgets/GroovePane.ts` (1141 lines: read only `selects()` ~370-396 and `openChord()` ~923-957) |
| Chord theory (TypeScript) | `apps/studio/src/groove/chords.ts` (179 lines, pure, no DOM) |
| Telemetry types | `apps/studio/src/engine/EngineClient.ts` (`interface Telemetry` ~line 158) |
| Ticker (per-frame binding) | `apps/studio/src/runtime/Ticker.ts` (`bind(moduleId, fn)`; several binds per id are fine) |
| Design tokens | `apps/studio/ui/tokens.css`, spec `apps/studio/docs/DESIGN.md` |
| Mockup precedent | `apps/studio/ui/groove-r3-chords.html` (self-contained HTML, tokens inline, Plex fonts) |
| SDK readouts | `sdk/wirescape_sdk.h` lines 180-213 (`ws::readout(...)`, `b.readouts()`), example `sdk/examples/step_sequencer/dsp.h` lines 34-35 and 191-193 |

## 2. Today's state (why it is bad)
- **Quantizer** (`essentials.quantizer`): 16 stepped params. `scale` 0..13 (Chromatic, Major, Natural minor,
  Harmonic minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian, Major pentatonic, Minor pentatonic, Blues,
  Whole tone, Custom), `root` 0..11, `shift` -7..+7 scale steps, `octave` -3..+3, and `n0..n11` (0/1,
  Custom notes **relative to C**; root is ignored for Custom; `visibleWhen scale==13`). Panel file is only
  `{"code":"QNT"}`, so Studio auto-lays out the 16 params as generic controls: wide, no picture of the scale.
- **Chord** (`essentials.chord`): event in, event out. 8 params: `enable1..4` (0/1) and `shift1..4`
  (-24..+24 st). Output = the incoming key plus each enabled shift (max 5 notes). No chord names, no
  inversion, no voicing. The incoming key is always emitted unshifted, so inversions cannot be made with
  today's params. No panel file at all.
- Neither module publishes telemetry today.

## 3. What a module card can render
- There are **no per-module HTML panels**. Module-specific UI is a **pane**: a TypeScript class in
  `apps/studio/src/panels/widgets/`, registered as a `PaneKind` in `layouts.ts`, built in `panes.ts`
  `buildPane()`, and turned on by `"panes": ["<kind>"]` in the module's panel JSON. Groove does exactly this.
- A pane gets `PaneContext`: `moduleId`, `ticker`, `descriptor`, `param(id)`, `getValue(id)`,
  `setValue(id, v, commit?)`, `options` (from `paneOptions[kind]`). It returns `{ root, destroy(), refresh?() }`.
  `refresh()` is called when a value changes outside the pane (automation, undo, preset): repaint from `getValue`.
- Panel JSON keys you will use: `code`, `width` (**CSS pixels**, not HP), `layout` (`tall` = pane above
  controls), `panes`, `hidden` (param ids the pane draws itself), `modPorts` (param ids that keep a
  modulation jack on the left rail), `accent` (one of `blue olive plum ochre slate teal`; header strip,
  code badge and hero only).
- Ports are drawn by the card on the left and right rails. A pane never draws jacks.

## 4. Telemetry that works (use only these)
1. **Module readouts** (proposal 0029, ruling A166). The module declares up to 8 float readouts
   (`static constexpr std::array readouts{ws::readout(id, name, min, max, unit, hint, decimals), ...}`)
   and writes them at the end of `process()` with `auto r = b.readouts(); r.set(i, value);`. The real engine
   taps every declared readout (`host/document/telemetry_taps.h` ~149). The sidecar advertises
   `telemetry.readouts` (`host/sidecar/session.cpp` ~2054). Studio receives them at up to 30 Hz in
   `t.readouts[moduleId][readoutId]`, but **only for subscribed, on-screen cards (max 8 instances)**.
   Values are floats only (integers up to 2^24 are exact, so a 12-bit mask is fine). There are no strings.
   - The subscription is created by `ReadoutsPane`, which `PanelBuilder` builds automatically when the
     descriptor declares readouts. Leave it in place. Your pane reads the values with its own
     `ticker.bind(moduleId, t => ...)` and hides the generic rows with CSS scoped to your pane's card, e.g.
     `.panel-core:has(.qnt-pane) .readouts-pane { display: none; }` (`panel-core` is the root class
     `PanelBuilder` gives the card body, line 68, and `ReadoutsPane` appends its rows inside it).
   - A row or value appears only after the first value arrives. Before that, draw the idle state.
2. **Event activity**: `t.eventActivity["<moduleId>:<portId>"]` is a 0..1 pulse that decays, for event
   **output** ports. The real engine taps it (`telemetry_taps.h` ~144). Use it for Chord `notes` only.

Do **not** use `outputs`, `effective_pitch`, `heldNotes` or `scope` for these modules. Either the real
engine does not send them, or they belong to other modules. The FakeEngine (`wstest ui`) does fake some of
them, so they look like they work and then fail in the real build.

## 5. Look and feel (Studio DESIGN.md)
- White card `#ffffff`, `--card2 #f4f4f2` inset, ink `#161616`, graph `#2e2e2d`, mute labels `#8c8c88`,
  hairlines `#c6c6c2` / `#e2e2df`. **Rust `#c2501f` (and `rgba(194,80,31,.14)`) is for LIVE things only**:
  the note that is sounding, the chord that is playing, modulation. Never use it for static selection.
  Static selection is ink or graph.
- Pitch hint colour `#2e5f80` (blue). Events `#7b4a8c` (plum). Accent for both modules: `blue`.
- IBM Plex Sans for names (500), IBM Plex Mono for values (11 px), labels 8.5 px caps with 0.09em
  tracking in mute. Card radius 14 px, 0.5 px graph border.
- Hit targets at least 30 px for the mouse. Motion `--t-fast 100ms`, `--t-event 240ms` for live flashes.
- Note names: use `PC_NAMES` from `groove/chords.ts` (`C C♯ D E♭ E F F♯ G A♭ A B♭ B`) with real ♯ ♭ glyphs,
  octave as a smaller subscript-style suffix (`F♯3`). Middle C = C4 = MIDI 60.

## 6. Reusable code (import it, don't copy it)
From `apps/studio/src/groove/chords.ts`: `PC_NAMES`, `QUALITIES` (id, symbol, intervals), `PICKER_GROUPS`
(Triads / Sevenths / Extended), `chordName(keys, root)`, `invert(keys, root, d)`, `qualityKeys(root, q)`.
QUALITIES order (this order is the DSP enum in the Chord prompt):
`maj '' [0,4,7]`, `min 'm' [0,3,7]`, `dim '°' [0,3,6]`, `aug '+' [0,4,8]`, `sus2`, `sus4`, `5 '(5)' [0,7]`,
`maj7`, `m7`, `7`, `m7b5 'm7♭5'`, `6`, `m6`, `add9 [0,4,7,14]`, `m9 [0,3,7,10,14]`.

## 7. Shared scale table: `apps/studio/src/theory/scales.ts`
Whichever agent gets to phase 2 first creates this file **with exactly this content**. If it already
exists, import it and do not edit it. The masks are copied from `modules/quantizer/dsp.h` `tables`
(bit k = k semitones above the root).
```ts
// SPDX-License-Identifier: GPL-3.0-only
// Mirrors modules/quantizer/dsp.h `tables` and the Quantizer `scale` enum. Keep in step with it.
export const SCALE_NAMES = ['Chromatic', 'Major', 'Natural minor', 'Harmonic minor', 'Dorian', 'Phrygian',
  'Lydian', 'Mixolydian', 'Locrian', 'Major pent.', 'Minor pent.', 'Blues', 'Whole tone', 'Custom'] as const;
const bits = (...s: number[]) => s.reduce((m, k) => m | (1 << k), 0);
export const SCALE_MASKS: readonly number[] = [
  0xFFF, bits(0,2,4,5,7,9,11), bits(0,2,3,5,7,8,10), bits(0,2,3,5,7,8,11), bits(0,2,3,5,7,9,10),
  bits(0,1,3,5,7,8,10), bits(0,2,4,6,7,9,11), bits(0,2,4,5,7,9,10), bits(0,1,3,5,6,8,10),
  bits(0,2,4,7,9), bits(0,3,5,7,10), bits(0,3,5,6,7,10), bits(0,2,4,6,8,10)];
export const CUSTOM = 13;
/** Absolute pitch-class mask (bit p = pitch class p, C = 0) for a scale rotated to `root`. */
export function absMask(scale: number, root: number, custom = 0): number {
  if (scale === CUSTOM) return custom || 0xFFF;
  let m = 0;
  for (let p = 0; p < 12; p++) if ((SCALE_MASKS[scale] >> ((p - root + 12) % 12)) & 1) m |= 1 << p;
  return m;
}
```

## 8. Ground rules for these jobs (owner, local build)
- This is the owner's local build. The lab ticket, PR, label and review workflow in AGENTS.md does **not**
  apply. Do not open PRs or issues and do not touch GitHub. Work on a local branch and commit there.
- These engineering rules still apply because the module must work: no allocation, locks, I/O, exceptions
  or logging in `process`, event or reset code; fixed arrays only; new params **appended** after the
  existing ones, with defaults that keep today's output identical; never rename or reorder param ids.
- Devices stay off. Do not open audio or MIDI devices. The owner runs the app with sound.
- Do not change engine, host, SDK or other modules. Touch only the files your prompt lists.
