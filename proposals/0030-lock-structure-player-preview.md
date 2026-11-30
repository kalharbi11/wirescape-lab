<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0030: Lock structure and Player preview (design row S-4)

**Status:** design row, ruled by the Architect (A168, 2026-11-30) except the open points in section 7, which are the owner's (GC-4). The Claude reviewer reads it under `needs/design-review`. Sections 2–4 and 6 stand. **Builds parked (owner, 2026-11-30: "lock is not a priority, push it later").** S-6a and S-6b are not filed until the owner raises it again; the §7 points stay open until then. The card-drag and config-editor guards are located by task 1 (tests first).
**Builds on:** [0028](0028-owner-directive-plan.md) rows S-4, S-6, GC-4; [0025](0025-player-osc-scripts-tools.md) section 2.9.

## 1. Problem
Studio edits and plays in one view, so a stray drag or Delete during a performance changes the patch.
The owner asked for a "Lock structure" toggle (S3) and a Player preview. The Player (0025 section 2.9) shows
pages of controls, not a canvas; the two asks are one feature seen from two sides.

## 2. Decision proposed
A **locked Studio is the first Player preview**: with structure locked, Studio shows what a Player user can do and nothing else.
No new engine, API or patch behaviour. Lock is a Studio view state.

## 3. What lock blocks and what stays live
| Action | Locked | Basis |
|---|---|---|
| Add module (library, QuickAdd, paste, duplicate) | blocked | proposed |
| Remove module or cable (Delete, cut, cable menu) | blocked | proposed |
| Move module on canvas | blocked | open point 3 |
| Draw, reconnect or detach cable (incl. modulation and mapping cables) | blocked | proposed |
| Module config (Groove steps, OSC editors, rename) | blocked | proposed |
| Undo / redo | blocked (it is a structure edit) | proposed |
| Knobs and parameter values (`setParameter`) | live | proposed; Player `set` does the same (0025 section 2.5, `set` row, line 205) |
| Macro page controls (the `knobN` parameters) | live | proposed |
| Transport, on-screen keyboard, save/open | live (open replaces the doc and resets lock to off) | proposed |
| Mapping learn (MIDI, OSC) | blocked, it adds cables and rows | open point 1 |
| Add / edit mappings in the Mappings panel | blocked | proposed |
| Pan and zoom | live | proposed |

## 4. Mechanism
- **One guard exists already.** `canEdit()` is in the canvas host interface (`apps/studio/src/canvas/PatchCanvas.ts:27`)
  and is checked before cable removal (`:106`), stereo pair commit (`:860`) and connection commit (`:902`). It is wired to
  `() => !this.documentBusy` at `apps/studio/src/app/App.ts:212` and again at `:2777`. Proposed: `() => !this.documentBusy && !this.locked`.
- **App-level paths need the same check** because they bypass the canvas: `deleteSelection` (`App.ts:2171`; it already
  returns on `documentBusy`), add module (`App.ts:2025-2047`), `addMacroPage` (`:1905`), paste (`:1161`), undo (`:1055`), mapping
  adds and learn (`App.ts:243-246`, `connectMapping`). Each gets `if (this.locked) return` next to its `documentBusy` check.
- **Dragging cards** and the module config editors are not covered by `canEdit` today; the build task finds each handler and adds the guard (tests first, section 8).
- **Saved?** Recommend **not saved in the patch**. A patch key would make the file depend on Studio (the lab rule: patches
  stay self-contained; 0025 (headless AGENTS rule 1) says no behaviour depends on `ui` keys). Lock is session state in Studio, off on every load.
  Open point 2 asks whether to remember it in app preferences (not the patch).
- **Shortcut:** toolbar toggle beside undo/redo (`App.ts:421-426`, pressed state with `aria-pressed`, as `MapMode` does at `MapMode.ts:62`) and key
  `Ctrl/Cmd+L` in the keydown handler (`App.ts:2243-2267`; `Ctrl+L` is free there). Locked state shows a banner and `body.locked`
  class for styling. Typing in fields and open dialogs keep their current early return (`App.ts:2245`).

## 5. Preview: options
- **A. Rack view, locked.** The canvas, as is, with the section 3 guard. Smallest build; matches what a Studio user sees; does
  not match the Player, which shows no cables.
- **B. Macro pages only.** A Player-shaped view: one page per `essentials.macro` module in patch order with its knobs and labels (the
  same page rule as 0025 section 2.7, `macro` target, line 274). Matches the Player; hides modules with no Macro.
- **C. A then B.** Lock first (S-6 task 1); a "Player view" switch inside lock shows pages (task 2).
- **Recommend C.** Lock is useful alone; the pages view reuses `macro-panel` (tests `apps/studio/tests/macro-panel.spec.ts`) and
  reads the patch only (Macro `labels`, never a Player-only file), so it matches the Player's labels (0025 section 2.7, "Labels", line 294).

## 6. Not decided here
No `player.json` editing in Studio, no new API, no Pi measurement (H-f2 stays unmeasured), no M12 panel work.

## 7. Open points for the owner (one line each)
1. Should MIDI/OSC learn work while locked? Recommend **no**: it adds cables.
2. Does lock survive a reload (app preference, never in the patch)? Recommend **no**: start unlocked, to avoid a locked patch the user cannot explain.
3. Can modules still be moved when locked? Recommend **no**: position is structure to a performer.
4. Shortcut `Ctrl/Cmd+L` plus a toolbar button: acceptable? Recommend **yes**.
5. Preview scope: rack only, Macro pages only, or both (C)? Recommend **both, in two steps**.
6. If a patch has no Macro module, should the pages view be empty with a hint, or show every knob? Recommend **a hint**, not auto-generation.

## 8. Build split (S-6; each at most 300 lines, tests first, `review: design`)
1. **Lock toggle.** Paths: `apps/studio/src/app/App.ts`, `apps/studio/src/canvas/PatchCanvas.ts`, `apps/studio/src/styles/**`, new
   `apps/studio/tests/lock-structure.spec.ts`. Tests first: every row of section 3 blocked while locked and live while unlocked; `Ctrl+L` toggles; load resets lock; patch JSON contains no lock key.
2. **Preview build** (depends on 1 and owner point 5). Paths: `apps/studio/src/app/**` (new `PlayerPreview.ts`), `apps/studio/src/styles/**`, new `apps/studio/tests/player-preview.spec.ts`. Tests first: page count equals Macro module count; labels match; a knob edit sets the same parameter as the canvas.

Signed: claude-architect, 2026-11-30
