<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Quantizer + Chord UI briefs (owner's local build, 2026-12-07)

| File | Give it to |
|---|---|
| `CONTEXT.md` | both agents (verified facts: what a card can draw, which telemetry really arrives, tokens, reusable code) |
| `PROMPT_QUANTIZER.md` | agent 1 |
| `PROMPT_CHORD.md` | agent 2 |

## How to run
1. Open two local Claude Code sessions in your `wirescape-lab` checkout. Use separate worktrees if they
   run at the same time.
2. Paste each prompt (the text below its `---` line) and point it at `CONTEXT.md`.
3. Phase 1: each agent writes one HTML file with 3 variants side by side, then stops:
   - `apps/studio/ui/quantizer-v1-options.html`
   - `apps/studio/ui/chord-v1-options.html`

   Open them straight in a browser. Press **▶ Simulate** to see the live note or chord. In the chord
   page, the A–K keys play notes.
4. Reply to each agent with `A`, `B` or `C` and any tweaks. Phase 2 builds that variant into Studio and
   the DSP.

## The decisions behind the prompts
- **Panes, not panel JSON alone.** Studio has no per-module HTML panels. The only way to draw a ring or
  keys is a TypeScript pane, the same mechanism Groove uses.
- **Telemetry = module readouts + event activity only.** Both are tapped by the real engine. `outputs`,
  `heldNotes` and `effective_pitch` are skipped: the fake engine fakes them, but the real engine does not
  send them for these modules.
- **Chord gets a DSP upgrade.** Named chords per input note, inversion, voicing and octave are appended
  params behind `mode`. `mode` = 0 keeps old patches identical. Inversions were impossible before,
  because the input note always sounded unshifted. Theory is reused from Groove's `chords.ts` (15
  qualities, names).
- **Quantizer DSP only gains readouts.** The sound is unchanged.
- **Shared `theory/scales.ts`** mirrors the quantizer's 13 scales, so both cards and the Chord "Fill
  from key" use one table.
