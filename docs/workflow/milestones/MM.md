<!-- SPDX-License-Identifier: GPL-3.0-only -->
# MM — macros and mapping in Studio

**r1 (Architect, 2026-11-26, run 49; transcribes Planner run 2a, [`proposals/0024`](../../../proposals/0024-test-repo-macros-modules.md) §3, §5.3 and §8.1, final).**
**r2 (Architect, 2026-11-28; transcribes [0026](../../../proposals/0026-post-ob1-replan.md) D1, §4.1, D3, D4; final as planner rulings).** MM4 folds into MM3, split as **MM3a** (controller-stream client, no UI) and **MM3b** (map mode). No hidden-Monitor OSC learn path is written. MM acceptance takes hosted MM-f rows plus explicit "unmeasured (owner)" Pi rows (R1.3). MM2 is filed as [#785](https://github.com/kalharbi11/wirescape-lab/issues/785) (bundle S1). Lanes are history: the `Lane` column now names the track bundle ([TASKS](../TASKS.md)).

The design is 0024 §3. This contract adds only tasks, paths, writers, evidence and merge rules. A question
0024 §3 does not answer goes to the [inbox](../../archive/workflow/ARCHITECT_INBOX.md); it is not settled in a PR.

**Scope.** Studio's macro and mapping layer: one model for macro, CC and OSC mappings, the Mappings
panel and map mode. **No engine, host, SDK or schema change is in scope.** The Macro module itself is
`wirescape-test` MOD-5 and reaches the lab through a B4 promotion (M3 stage MB, PROMO-n). The node-cap
measurement is MM-f (facts only; the cap stays 64).

## Invariants (every MM PR)
- **I1 Live edits only.** A range edit is `setParam` (base) and `setModAmount` (amount). No range edit
  sends `loadGraph` or `applyGraph`. A new mapping or a removal commits as one `applyGraph`, and a
  refusal leaves the document unchanged (0024 §3.2, §3.7).
  - **A101 (Architect, 2026-11-26, inbox B1-MM1-ack, within 0024 §9.5): partial ACK.** An
    `applyGraph` ACK that carries any `unapplied` parameter event counts as a refusal of that mapping
    commit.
  - Studio sends one compensating `applyGraph` of the prior document state, then restores that state
    in the model and shows the refusal text.
  - There is no correlated per-event live compensation: one code path. If the compensating
    `applyGraph` is also refused, Studio reloads the engine's last acknowledged document.
  - Tests: a fake ACK with one `unapplied` event leaves the document byte-identical, with exactly one
    extra `applyGraph` and no `setParam` or `setModAmount`.
- **I2 One owner per parameter** (§3.3); ordinary modulation cables still add under D7.
- **I3 Patches stay self-contained.** Mapping helpers are Studio-only `ui` keys (`ui.mappingNodes`);
  a patch without them loads, renders and saves byte-identically to today (§3.5). Macro names live in the
  Macro module's `labels` data, never under `ui`.
  Writers always send all 8 `labels.rows` (the record is fixed-length; the pinned renderer refuses fewer);
  an empty name shows the default (Architect, 2026-11-26, from wirescape-test #12).
- **I4 setParam-only targets are not mappable** and are dimmed with the §3.4 reason.
- **I5 Node budget.** Mapping nodes and Macro pages count against the sidecar's 64 nodes; map mode
  refuses a mapping that needs a 65th node, with the reason (§3.5).
- **I6 Existing CC Learn mappings keep their base and amount** (§3.3). Only new learns take the full range.
- **I7 One undo step per edit**, including page delete with its mappings.

## Tasks
| # | Title | Paths | Acceptance | Lane | Depends | Merge |
|---|---|---|---|---|---|---|
| **MM1** | Mappings model: derive mappings from the document; ownership; range edits as transactions | `apps/studio/src/**`, Studio tests | Node and Playwright tests for §3.2–§3.3: `min` sends `setParam` then re-sends the amount, `max` sends `setModAmount`, neither sends `loadGraph`/`applyGraph` (I1); a second owner is refused with the §3.3 text; a new mapping is full range, and a Macro knob with no other mapping is first set to the target's value; removal sets the base per §3.3 in one undo step; negative amount shows an inverted range | B1 | none (`FakeEngine` declares `essentials.macro` per §3.1 until PROMO) | lead |
| **MM2** [#785](https://github.com/kalharbi11/wirescape-lab/issues/785) | Mappings panel; hidden mapping nodes and cables; greyed targets; node budget | `apps/studio/src/**`, styles, Studio tests | §3.5–§3.6; `nodes n/64` and the 65th-node refusal (I5); "Show mappings" draws dashed cables; a patch without `ui.mappingNodes` is byte-identical on load and save (I3) | S1 | MM1 (merged). Merges on the `FakeEngine` path; the `RealEngine` check is a short follow-up after PROMO Macro | lead |
| **MM3a** | Controller-stream client (no UI) | `apps/studio/src/engine/` client files (`EngineClient.ts`, `RealEngine.ts`, `FakeEngine.ts`), `apps/studio/tests/mock-bridge/bridge.ts`, Studio tests | parse the controller-stream capability and its push (today `RealEngine.ts:417-425` parses none and `:451` handles only `status`, `telemetry`, `devices`; `FakeEngine.ts:99` advertises only `osc.out` and `applyGraph`); `FakeEngine` simulation; mock-bridge capability and push; 0025 §3.1 tests: re-subscribe after every `hello`, `oscUnmatched: true` only while armed, `kinds: []` on Esc | S1 | MM1; may run as a draft beside MM2 | lead |
| **MM3b** | Map mode; CC Learn's full-range default; OSC learn on the controller stream | `apps/studio/src/**`, Studio tests | §3.7 and §3.4 dimming (I4); a newly learned CC sweeps the full range while earlier mappings keep theirs (I6); **CC learn stays on `midiLearn`** (30 s timeout, `midi-learn.spec.ts`); **OSC learn uses the controller stream from the start**, no hidden Monitor; without the capability (web build) OSC learn is disabled with a reason, no fallback; OSC learn needs a bound OSC In on the port, and map mode says so when there is none | S1 | MM2, MM3a | **Claude contract review** (changes CC Learn behaviour; the CC Learn diff stays the I6 range default) |
| ~~**MM4**~~ | **folded into MM3a/MM3b (r2, 0026 D1)** | — | — | — | — | — |
| **MM-f** | Facts: 64 vs 128 nodes with idle mapping nodes; memory and worst block; Pi and hosted | `facts/`, `bench/` | numbers with commit, machine and date (hosted timings are diagnostics); **r2:** hosted rows with the real Macro (after PROMO Macro) plus explicit "unmeasured (owner)" Pi rows, filled from owner-run zips when they arrive; **no cap change** | Q3 | PROMO Macro for the real rows | lead |

**Writers.** MM1 → MM2 → MM3a → MM3b is one Studio writer chain (bundle S1); MM3a may run as a draft beside MM2. It shares `apps/studio/src/app/`
files (`App.ts`, `ccLearn.ts`) with B5 #545 and the OB-h2 Studio Host field; the PR that merges second
rebases (SR21: split, don't wait).

## Evidence on every MM PR
Studio unit and Playwright suites green on the exact head; `npm run build` green; the CC Learn and
E3c data tests unchanged unless the row names the change (MM3b only). No golden, catalogue or protocol
fixture changes.

## Acceptance
MM is accepted when MM1, MM2, MM3a, MM3b and MM-f are merged with their evidence on the merged head. MM-f's
Pi rows may stay "unmeasured (owner)" (r2, R1.3); they stay listed in the facts index until measured.

## What would overturn this
0024 §3.8, unchanged. r2 (D1): a shipped configuration where Studio talks to an engine without the
controller-stream capability; then MM3b needs the fallback after all. A second-owner request, an unmusical end step, a costly Macro page or a too-small
node cap goes to the inbox with its evidence; the fix named there is applied under its own task.

Signed: claude-architect, 2026-11-28
