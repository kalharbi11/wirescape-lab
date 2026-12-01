<!-- SPDX-License-Identifier: GPL-3.0-only -->
# SC — scripts and OSC features

**r1 (Architect, 2026-11-26, run 50; transcribes Planner run 2b, [`proposals/0025`](../../../proposals/0025-player-osc-scripts-tools.md) §4, §6.3, §8 and §9, final).**
The design is 0025 §4. This contract adds only tasks, paths, writers, evidence and merge rules. A question
0025 does not answer goes to the [inbox](../../archive/workflow/ARCHITECT_INBOX.md); it is not settled in a PR.

**Scope.** OSC In row labels, kind toggle, generic defaults (In and Out), the per-row indicator, the
script runner in desktop, bundle export, the tool host (design first), auto-sync and script controls. **OSC
In features are unfrozen by 0025.** The runner and helper are developed in `wirescape-headless` (H-10); the
lab vendors them (SC3). The Player is not in this contract (`wirescape-headless`, 0025 §6.2).

## Invariants (every SC PR)
- **S1 Old patches byte-identical.** `label` is written only when set; no new key is required; the engine's
  config-less OSC In fallback keeps its bytes until OB-h6 shows that no patch relies on it (0025 §4.2).
- **S2 Patches never need a script.** `ui.scriptLinks` is Studio-only; the engine and the Player ignore it;
  a patch with or without a link runs identically (§4.4).
- **S3 Realtime.** Indicator counters are counted on the OSC worker at match time; no payloads, no
  allocation, locks or I/O on render or in the MIDI callback.
- **S4 Linked rows are read-only; unlink, never merge** (§4.4). Rows are never shifted or deleted by sync.
- **S5 Scripts run with the owner's rights,** only from the workspace or a bundle's `scripts/`, never from a
  network path (§4.5).
- **S6 Vendored runner.** `apps/desktop/scripting/` changes only by a deliberate bump PR carrying a
  `VENDORED_FROM` line with the headless commit; no local edits.

## Tasks
| # | Title | Paths | Done when | Lane, after | Merge |
|---|---|---|---|---|---|
| **SC1** | OSC In `label`, kind toggle, generic defaults (In and Out) | OSC In config parsing (`label` known), `apps/studio/src/app/OscEditor.ts`, `OscOutEditor.ts`, presets, Studio tests, `modules/osc_in/README.md` | §4.2 except the indicator: `/ws/knob/1…8` default rows written explicitly; `/ws/out/<n>` defaults for new OSC Out only; Pico and TouchOSC built-in presets; old patches byte-identical (S1) | B1, after OB-h5 #603 | lead |
| **SC2** | Per-row indicator | `host/osc/`, `host/sidecar/` (status), schema, spec, Studio row list, tests | §4.2 indicator: `status.osc.routes[i].rows` (≤8 `{received, ageMs}`), four colours; counters on the worker (S3) | B2, after P1-e [#672](https://github.com/kalharbi11/wirescape-lab/issues/672) | Claude contract review |
| **SC3** | Runner in desktop | `apps/desktop/scripting/` (vendored), `apps/desktop/main.ts`, `preload.ts`, tests | `wsrun.py serve` supervised by main over NDJSON stdio; Python discovery with a clear missing-interpreter message (S6) | B1, after headless H-10 merges | lead |
| **SC4** | Bundle export | Studio export, `apps/desktop/main.ts` (folder write), tests | writes `patches/`, `player.json` (one entry per patch, macro pages, scripts from links) and `scripts/`; passes headless `python -m player check` | B1, Stage 2 | lead |
| **SC5a** | Workspace script files | `apps/desktop/main.ts` (list, read, atomic save of `*.py` in the workspace only), `preload.ts`, tests | confined to the workspace folder (S5); the path is built in main, never taken from the renderer; no run, no exec, no network | B1, after SC3 | lead |
| **SC5b** | Script save runs sync | Studio script-link code, tests | **r2:** one test that a script save triggers SC6's sync (§4.4 rules unchanged); the editor calls it later | B1, after SC6 and SC5a | lead |
| **SC5c** | Tool host | design note first (`proposals/`), then per the note | §8 boundaries: 0015's panel sandbox with another permission profile; Studio only; owner-approved local pages; Tool API, grants and approval storage decided in the note (§9) | Stage 3; note after M12 P3's contract review | Claude contract review |
| **SC5d** | Python editor, the first tool page | per the SC5c note | runs in the SC5c host; saves through SC5a; fires SC5b | after SC5c | Claude contract review |
| **SC6** | Auto-sync | Studio OSC In editor, `ui.scriptLinks`, tests | §4.4 rules, each with a test: rename, add, remove, 9th row, unlink. Triggers: link and "Sync now" (the "on each script save in the editor" trigger moves to SC5's row as one test) | after SC3 (**r2**, 0026 D2: no longer after SC5) | lead |
| **SC7** | Script controls in the generic panel | Studio panel, tests | §4.3 control types drawn by the 0015 generic panel | after SC6 | lead |

**A117 (2026-11-27):** SC2 also writes `host/net/osc_service.{h,cpp}` and `engine/control/osc_host.{h,cpp}` with their tests, for worker telemetry only. It starts after SC1 #685 and MB2 #725 merge. Counts are taken at match time, before refusal, address-only.

**Writers.** SC1, SC3, SC4, SC6 and SC7 are Studio and desktop work in B1 after its MM chain; SC1 shares
`OscEditor.ts` with OB-h5 and goes after it. SC2 is B2 after P1-e (same files).

## Evidence on every SC PR
Exact-head Lab CI green; Studio unit and Playwright suites green when Studio changes; for SC2, the schema,
spec, generated files and fixtures are updated, and the default status bytes are unchanged when no OSC In
is present. No golden change.

**r2 (Architect, 2026-11-28; transcribes [0026](../../../proposals/0026-post-ob1-replan.md) D2, final as a planner ruling):** SC6 depends on SC3 only. Link and "Sync now" need only the runner's `--print-config` and `ui.scriptLinks` (0025 §4.3, §4.4); sync-on-save arrives with SC5. Owner acknowledgement of the reordered 0025 §4.5 phase list is asked in 0026 §8 item 0; the default is to proceed. Overturned if an auto-sync rule needs a tool-host grant: then SC6 returns behind SC5's design. SC3, SC6 and SC7 are track C bundle C1 (opens when headless H-10 merges).

**r3 (Architect, 2026-11-30, A167; 0028 C-4):** SC5 is split by whether it needs the M12 sandbox (M12 P3). SC5a (workspace file API in desktop main) and SC5b (save runs sync) need none and join bundle C1 after SC3 and SC6. SC5c and SC5d wait for M12 P3 (0025 §8: one sandbox technology), and SC5c's note is written after P3's contract review. Script run state (`heartbeat`, `stalled`, 0025 §4.5) is drawn by SC7 with the generic panel, not by SC5. No built-in Studio text editor outside the tool host (0025 §8); only the owner can ask for that shortcut. Overturned if SC5a's file API needs the tool host's grant model: then it merges into SC5c.

## Acceptance
SC is accepted when SC1–SC4 and SC6–SC7 are merged with their evidence. SC5a and SC5b are accepted with SC. SC5c and SC5d are
accepted against SC5c's design note.

## What would overturn this
0025 §4.6, unchanged: fragile label matching → a stable `key` per output; read-only rows block real work →
per-row detach; audible loopback jitter (a facts row) → timestamped bundles before graphics.

Signed: claude-architect, 2026-11-28
