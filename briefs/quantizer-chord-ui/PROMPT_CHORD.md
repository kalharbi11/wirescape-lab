<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Prompt: Chord UI + DSP builder

> Paste everything below the line into a fresh local Claude Code session opened in the `wirescape-lab`
> checkout. Attach (or tell it to read) `briefs/quantizer-chord-ui/CONTEXT.md`.

---

You are rebuilding the Wirescape **Chord** module (`essentials.chord`) so it plays **named chords**, with
a new UI, in the owner's local build. This is not a lab role job. The lab ticket and PR workflow does not
apply (CONTEXT §8).

**Read first, and nothing else unless a step below names it:** `briefs/quantizer-chord-ui/CONTEXT.md`,
`modules/chord/README.md`, `modules/chord/dsp.h` (focus on `note_on`, ~lines 130-170),
`apps/studio/src/groove/chords.ts`, `apps/studio/ui/tokens.css`, `apps/studio/ui/groove-r3-chords.html`
(mockup style and the chord-picker popover).

**Why:** today Chord is four raw "+N st" shifts with on/off switches. It shows no chord names, and it
cannot do inversions because the incoming key always sounds unshifted. Goal: each incoming note can play
its own named chord, with inversion and voicing, and the card shows the chord that is playing. Small,
quick, clear. **Less is more.** Follow the spec exactly. Do not invent extra variants, params or features,
and do not explore alternatives. If something in the spec is impossible, stop and say why.

You work in **two phases**. Stop after phase 1 and wait for the owner to pick a variant.

## The new behaviour (fixed; the same for all three variants)

New params are **appended** after `shift4` (slot 7). All are `kStepped` (stepped, automatable,
modulatable). Defaults keep today's output **bit-identical**, because `mode` defaults to 0.

| slot | id | name | range | default | meaning |
|---|---|---|---|---|---|
| 8 | `mode` | Mode | 0..1 | 0 | 0 = Shifts (today's behaviour, unchanged), 1 = Chords |
| 9..20 | `c0`..`c11` | C, C♯, D … B | 0..15 | C major diatonic: `1,0,2,0,2,1,0,1,0,2,0,3` | chord played when the incoming key's pitch class is k. 0 = single note; 1..15 = QUALITIES order (CONTEXT §6: maj, min, dim, aug, sus2, sus4, 5, maj7, m7, 7, m7b5, 6, m6, add9, m9) |
| 21 | `inversion` | Inversion | 0..3 | 0 | number of times the lowest note moves up an octave, capped at (notes − 1) |
| 22 | `voicing` | Voicing | 0..3 | 0 | 0 Close, 1 Drop 2, 2 Spread, 3 Open |
| 23 | `octave` | Octave | -2..+2 | 0 | added to every chord note |

**Mode 1 note-on**: replace only the `keys[]` / `count` building in `note_on`. The rest of the function,
including note IDs, release, pending and choke handling, stays as it is. Steps:
1. `q = c[key % 12]`. If `q == 0`, `offs = {0}`. Otherwise `offs` = the QUALITIES intervals (≤ 5 notes),
   from a `static constexpr` C++ table in the same order as `chords.ts`.
2. Inversion: repeat `min(inversion, n-1)` times: take the lowest offset, add 12, re-sort ascending.
3. Voicing, on the sorted list: Close = unchanged. Drop 2 (only if n ≥ 3) = the second-highest −12,
   then re-sort. Spread = the lowest −12. Open = +12 on the notes at sorted index 1 and 3 (when present),
   then re-sort.
4. `keys[i] = e.key + offs[i] + 12 * octave`. Drop keys outside 0..127, as today.

All this runs in fixed arrays inside `note_on`. No allocation. Read the params at `e.offset` the way
`note_on` reads them today.

**Readouts** (CONTEXT §4):
```cpp
static constexpr std::array readouts{
    ws::readout("root", "Root", -1, 127, "", 0, 0),     // incoming key of the latest accepted chord, -1 none
    ws::readout("quality", "Chord", 0, 15, "", 0, 0),   // q used for it (0 in Shifts mode)
    ws::readout("held", "Held", 0, 16, "", 2, 0)};      // active input activations
```
Write all three at the end of every `process()` from member state set in `note_on` and by releases.
The UI derives the name, inversion and bass from these plus the params, using the same steps 1-4 in TS.
It also flashes on `t.eventActivity["<id>:notes"]`.

## Phase 1: three mockups in one HTML file (UI only, no app code)

Write **one** self-contained file: `apps/studio/ui/chord-v1-options.html`. It needs no build: inline CSS
and JS, Plex fonts from Google Fonts as in `groove-r3-chords.html`, and tokens copied from `tokens.css`.
Copy the QUALITIES table and the steps 1-4 above into the page's JS, so the mockup computes real chords.
Show the three variants side by side at **1:1 pixel size**, each in a fake Studio card: white, 14 px
radius, 0.5 px border, header with code badge `CHD` in the blue accent `#2e5f80`, name "Chord", left
rail jack `Notes`, right rail jack `Notes`, both in the plum event colour `#7b4a8c`. Under each card
print its letter, its name and its exact width in px.

Each card is **interactive with fake state**. A **"▶ Simulate"** button at the top of the page plays a
fake progression (C4, A3, F3, G3, one chord per second, held 0.8 s). It sets the fake readouts `root`,
`quality` and `held` and pulses a fake `eventActivity`. Clicking it again stops it. Also make the
**computer keys A S D F G H J K** (C4..C5 white keys) play notes into all three cards. That lets the owner
try mappings by hand.

Shared content in every variant:
1. **Now-playing display**: the chord name, big (Plex Sans 500, 22 px), e.g. `Dm7`, `G7/B`, `F`, `C°`.
   Use `PC_NAMES` and the QUALITIES `symbol`. Add `/bass` when the lowest note is not the root. Below it,
   in Mono 9.5 px, the actual notes low to high: `D3 F3 A3 C4`. Draw it in rust while `held > 0`. After
   release it stays in ink at 40% opacity until the next chord. When idle from the start, show `—`.
2. **Mode switch** in the header area: a 2-way segmented control, `CHORDS | SHIFTS`.
   - SHIFTS shows today's four voices as 4 compact rows: on/off dot, then a stepper whose label names
     the **interval**, not the number: `+4 M3`, `+7 P5`, `+12 8va`, `−12 8vb`, `+3 m3`, `+10 m7`,
     `+14 M9`. Use standard interval abbreviations up to ±24.
   - CHORDS shows the variant's map, as described below.
3. **Chord picker**: a popover with three groups (`PICKER_GROUPS`: Triads, Sevenths, Extended) and a
   `—` "single note" option. Each option is a button showing the name it would make on that note (e.g.
   on D: `D`, `Dm`, `D°` …). The current one is selected in ink. Reuse the look of the Groove chord
   popover in `groove-r3-chords.html`.
4. **Fill from key**: a small row with a Key select (12 roots), a Scale select (`SCALE_NAMES` without
   Chromatic, Custom, Blues or Whole tone), and a `Fill` button. It writes `c0..c11`: each in-scale
   pitch class gets the stacked-thirds triad of that scale degree (maj/min/dim/aug from its 3rd and
   5th). Out-of-scale pitch classes get 0. Holding Shift while clicking Fill writes sevenths instead
   (maj7/m7/7/m7b5; anything else falls back to the triad).
5. **Inversion** as a 4-way segmented control `R 1 2 3`. **Voicing** as a 4-way segmented control
   `Close Drop2 Spread Open`. **Octave** as a ‹ value › stepper. The live notes line under the chord name
   updates at once.

### Variant A: "Wheel" (width 300 px)
- A **12-segment ring**, 176 px across, C at the top, clockwise. Each segment shows the chord symbol
  for that input note (`Dm`, `G7`, `—`). Segments with 0 are hairline. The playing segment fills rust.
- The now-playing name and notes sit in the centre of the ring.
- Click a segment to open the picker. The Fill row goes under the ring, then one row with Inversion and
  Voicing, then Octave.

### Variant B: "Keys" (width 320 px)
- A **one-octave piano strip**, 300 × 56 px, for the incoming note. Under each key is a chip (Mono
  9 px) with that key's chord symbol. Click a chip (or the key) to open the picker. The key being played
  fills rust.
- Above the strip, a **two-octave mini keyboard**, 300 × 28 px, showing the notes actually sounding as
  rust dots. That is "what you hear", so inversion and voicing changes are visible.
- The now-playing name sits at top left, with the Mode switch at top right. Then the Fill row, then one
  row with Inversion, Voicing and Octave.

### Variant C: "List" (width 248 px, the narrowest)
- A **vertical list**, one 20 px row per input note, B at the top. Each row shows the note name, the
  Roman numeral of its scale degree from the last Fill (`I ii iii IV V vi vii°`; blank if out of scale),
  and the chord symbol. Click the symbol to open the picker. Rows set to 0 are dimmed. The playing row
  glows `--rust2` with a rust symbol.
- The now-playing name sits above the list, and the Fill row, Inversion, Voicing and Octave below it.

When done, print the path of the HTML and **stop**. Do not start phase 2 until the owner names A, B or C
and any changes.

## Phase 2: build the chosen variant

Only after the owner picks. Touch **only** these files:
1. `modules/chord/dsp.h`: the params, mode-1 note-on and readouts above. In `tests.cpp`, add tests for:
   mode 0 bit-identical to today (the existing tests must still pass unchanged); mode 1 with `c2 = min`
   on D4 gives D F A; `m9` gives 5 notes; inversion 1 of C maj gives E G C′; inversion capped at n−1;
   Drop 2 of Cmaj7 gives G C E B, low to high; Spread; Open; octave ±; keys out of 0..127 dropped; `c = 0`
   gives a single note; readouts after a note-on and after its release. Update `presentation.json`,
   `README.md` and `DESIGN.md` for the new params. Also update `module.json` in the test repo copy if the
   owner builds from there.
2. `apps/studio/src/theory/scales.ts`: create it exactly as CONTEXT §7 says, unless it exists.
3. `apps/studio/src/theory/chordVoicing.ts`: the steps 1-4 in TS, a `chordLabel(root, q, inv, voicing,
   octave)` that returns `{ name, keys }` using `chords.ts`, and the Fill logic. Pure functions only.
   Mirror the C++ order exactly.
4. `apps/studio/src/panels/widgets/ChordPane.ts` (+ `chord.css`): the chosen variant, ported from your
   mockup. Root class `chd-pane`. Use the `getValue` / `setValue(id, v, commit)` / `refresh()` rules from
   CONTEXT §3. Fill writes 12 values and commits only on the last one. Read `t.readouts?.[moduleId]` and
   `t.eventActivity[\`${moduleId}:notes\`]` in `ticker.bind`. Hide the generic rows with
   `.panel-core:has(.chd-pane) .readouts-pane { display: none; }`.
5. `apps/studio/src/panels/layouts.ts`: add `'chord'` to `PaneKind` and `PANE_MIN_W` (chosen width − 16).
6. `apps/studio/src/panels/panes.ts`: `case 'chord': return new ChordPane(c);`.
7. `apps/studio/public/panels/essentials.chord.json`, and add `"essentials.chord"` to
   `apps/studio/public/panels/index.json`:
   ```json
   { "code": "CHD", "accent": "blue", "layout": "tall", "width": <chosen width>,
     "panes": ["chord"],
     "hidden": ["enable1","shift1","enable2","shift2","enable3","shift3","enable4","shift4","mode",
                "c0","c1","c2","c3","c4","c5","c6","c7","c8","c9","c10","c11","inversion","voicing","octave"],
     "modPorts": ["inversion","voicing","octave"] }
   ```
8. If the Studio catalogue is generated (`apps/studio/public/wirescape_modules.json`,
   `catalogue-presentation.json`), regenerate it with the repo's own script, e.g.
   `tools/gen_ui_catalogue.py`. Do not hand-edit it.

**Check before you stop:**
- `cd apps/studio && npm run typecheck`.
- The chord tests: `python tools/dev.py test`, or the chord test target only.
- One screenshot of the card through `npm run dev` with the fake engine. The fake engine will not send
  these readouts. That is expected.

Hand the owner a short list: the files changed, the chosen width, the patch to try
(`host.keyboard` → Chord → `notes_to_cv` → VCO/ADSR/VCA → Output, as in `modules/chord/demos/default-triad.json`),
and a reminder that Mode must be set to CHORDS to hear named chords. Commit on a local branch
`ui/chord-v1`. Do not push unless the owner asks.
