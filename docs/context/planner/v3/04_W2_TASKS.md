<!-- SPDX-License-Identifier: GPL-3.0-only -->
# W2 chain: task texts to file (Architect run 2026-12-02)

W2a (Tick knows lead runs and `lead/run-*` docs PRs; `lead` block off) and W2e (the Architect pack lists the Lead's approvals) were filed in this run.
The next three each depend on the issue before them, so they are filed one run later, once those numbers exist.
**Filed:** W2b #1213 (2026-12-02); W2c #1220 (2026-12-02, behind #1213); W2d (2026-12-02, behind #1220). The chain is filed.
File them in order, replacing `#W2A`, `#W2B` and `#W2C` in each task block with the real issue numbers (A201: issues only).
Labels: `status/queued`. Titles:

- W2b: Tick wakes the hosted Lead (pace, lock, one run per item state) and falls back to the Architect (lead.enabled off)
- W2c: Routing: with the Lead live, green merge:architect PRs go to the Lead (P14)
- W2d: Merge-time check: role-marked approval, no protected file, lab-tooling gate (merge_check off)

**2026-12-02 (A212):** the checkpoint wiring is now in the chain: W2l filed behind #1239; W2m below is filed by the next run with `depends:` W2l's number, and #1236 then gains both in `depends:` plus the rows "v3 boundary replay" and "archive posted once".

Not in the chain yet (older note; the checkpoint item is now W2l/W2m): passing `model_select.lead_model` as the dispatch `model` input (P15) waits for the workflow input (the cloud-run issue filed 2026-12-02); V3-16's checkpoint helpers in Tick's ledger fold (0034 §8.2, after the table); turning `lead.enabled` and `merge_check.enabled` on (one config PR each, after the chain merges).

## W2B

**Tick wakes the hosted Lead for its items (pace, lock, one run per item state) and falls back to the Architect. Behind `lead.enabled` (off).**

## What
All of this runs only when `cfg["lead"]["enabled"]` is true. When it is false, Tick behaves exactly as today (lead items reach the Architect through `lead_counts`).
1. A new `_Decider.lead_wake()` called from `run()` beside `architect_wake`. Lead items are the open `needs/lead` items without `needs/architect` (the same set `architect_pack.select_items(..., "lead")` picks). When at least one has a key (`item_key`) not in `state["lead"]["seen"]`, no lead run is in flight (`runs("lead")`, from W2a), no lock is held, and `min_gap_minutes` have passed since `state["lead"]["dispatched_at"]`, Tick dispatches `ARCH_WF` with `{"role": "lead", "reason": <reason>}` using `self.dispatch(..., undo=...)` exactly as `architect_wake` does (the undo restores `lead.dispatched_at` and `lead.seen`). It records the dispatched item keys in `state["lead"]["seen"]` so the same item state never starts a second run (§6.4 Pace). Keys of items no longer open are dropped from `seen`. No daily count.
2. Lock: the state key `lead.dispatched_at` acts as the lock until a lead run is seen in flight or `lock_minutes` pass. Do not add a board label.
3. Fallback (P16): a dispatch that fails (the undo path) adds 1 to `state["lead"]["failed_launches"]`; a lead run seen in flight resets it to 0. While `failed_launches >= max_failed_launches`, or while `enabled` is false, lead items stay in the Architect's `L` list as today. While the Lead is live (enabled and under the limit), `architect_wake` does not count `needs/lead` items in `L` (packs are disjoint, P13).
4. Board: one line `**Lead:** on|off|fallback (n failed launches); last run <ET>` under the Architect line.
5. `docs/workflow/AUTOMATION.md`: a short "Hosted Lead (Stage 3)" section with these rules.

The model choice (P15) is not in this task: the workflow has no `model` input yet (see the cloud-run issue filed with this one).

0034 is the approved v3 build (owner, #929, 2026-12-02). This is a wiring task (§8.2). Everything new is behind a flag that stays off.

## Why
0034 §6.3 (the Lead is woken for its actionable and stale items), §6.4 (Pace, Fallback), §8.3 P13, P16.

## Tests first
New file `tools/lab/tests/test_tick_lead_wake.py`:
- `test_disabled_changes_nothing` (byte-identical actions, board and state)
- `test_lead_item_dispatches_lead_run` and `test_same_item_state_not_redispatched`
- `test_min_gap_and_in_flight_hold`
- `test_failed_dispatch_counts_and_falls_back_to_architect` (two failures: the Architect's `L` counts the item again; a lead run in flight resets)
- `test_architect_ignores_lead_items_while_lead_live`
- `test_needs_architect_item_is_not_a_lead_item`

## Not allowed
No edit to `.github/**`, `architect_apply.py`, `snapshot.py`, `entries.py`, `model_select.py`, `architect_pack.py` or the existing test files (except where named). No skipped test, no loosened gate. With the new flag off, Tick's actions, board text and board state are byte-identical to today: prove it with a test.

## Done when
The tests pass; `test_tick.py`, `test_tick_surfaces.py` and `test_tick_lead.py` stay green unedited; `lead.enabled` stays false.

## Task block
```
paths: tools/lab/tick.py, tools/lab/tests/test_tick_lead_wake.py, docs/workflow/AUTOMATION.md
read_first: proposals/0034-workflow-v3.md, tools/lab/tick.py, tools/lab/tests/helpers.py, tools/lab/tests/test_tick_surfaces.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: With lead.enabled on, Tick dispatches one lead run per lead item state with gap and lock, and falls back to the Architect after two failed launches; off changes nothing.
effort: heavy
merge: architect
depends: #W2A
release: auto
runner: any
order: 264
review: none
```

Signed: claude-architect, 2026-12-02

## W2C

**Routing (P14): with the Lead live, a green `merge: architect` task PR goes to the Lead; only the design record and Architect-only items go to the Architect.**

## What
Only while the Lead is live (W2b's rule: `lead.enabled` and under `max_failed_launches`). Otherwise exactly as today.
1. `prs_rule` (about line 733, `if cls == "architect" and not valid`): today Tick adds `needs/architect` to every green `merge: architect` PR without a valid approval. While the Lead is live, add `needs/architect` only when the PR's `changed_paths` touch the design record (`cfg.get("design_record_paths", snapshot.DESIGN_RECORD)`, matched as `snapshot` matches them) or `changed_paths` is `None` (unknown: the safe side). Otherwise add nothing; `pr_next` reads `Lead approval`.
2. Such a PR (green, `merge: architect`, no valid approval, no `needs/*` label) is a lead item for W2b's `lead_wake`, keyed with its head sha so a new head is a new item state. This matches what `architect_pack.load_items(..., "lead")` already selects (`_green_architect_pr`).
3. A PR that already carries `needs/architect` keeps it; Tick never removes `needs/architect`.

0034 is the approved v3 build (owner, #929, 2026-12-02). This is a wiring task (§8.2). Everything new is behind a flag that stays off.

## Why
0034 §6.3 (Which role), §3.1, §8.3 P14. Today every green architect-class PR waits for the Architect; with the Lead live that is the Lead's work.

## Tests first
New file `tools/lab/tests/test_tick_routing.py`:
- `test_lead_off_adds_needs_architect_as_today`
- `test_lead_live_green_pr_goes_to_lead` (no label; counts as a lead item; dispatches a lead run)
- `test_design_record_pr_goes_to_architect`
- `test_unknown_changed_paths_go_to_architect`
- `test_new_head_is_new_lead_item_state`
- `test_existing_needs_architect_kept`

## Not allowed
No edit to `.github/**`, `architect_apply.py`, `snapshot.py`, `entries.py`, `model_select.py`, `architect_pack.py` or the existing test files (except where named). No skipped test, no loosened gate. With the new flag off, Tick's actions, board text and board state are byte-identical to today: prove it with a test.

## Done when
The tests pass; the earlier Tick test files stay green unedited.

## Task block
```
paths: tools/lab/tick.py, tools/lab/tests/test_tick_routing.py
read_first: proposals/0034-workflow-v3.md, tools/lab/tick.py, tools/lab/tests/helpers.py, tools/lab/tests/test_tick_surfaces.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: With the Lead live, green merge:architect PRs go to the Lead and design-record or unknown-path PRs get needs/architect; off is unchanged.
effort: heavy
merge: architect
depends: #W2B
release: auto
runner: any
order: 265
review: none
```

Signed: claude-architect, 2026-12-02

## W2D

**The merge-time check (§3.2): role-marked approval, no protected file, the lab-tooling gate. Behind `merge_check.enabled` (off).**

## What
Add `"merge_check": {"enabled": false}` to `config.json`. When it is true, before Tick emits `merge` for a `merge: architect` PR (`prs_rule`, about line 751) all of these must hold; otherwise no merge, and `pr_next` names the missing condition:
1. P7: the latest valid approval comment is by the App login with `architect_apply.approval_role(body)` in (`architect`, `lead`), or by the owner's login. A `lead` approval does not count on a PR that carries `needs/architect` or whose `changed_paths` touch the design record. Import `approval_role` from `architect_apply` (pure).
2. P9: no path in `changed_paths` matches `cfg["owner_merge_paths"]` (new key: `.github/**`, `.claude/**`, `docs/roles/**`, `AGENTS.md`, `CLAUDE.md`, `CODEX.md`, from 0034 §3.1). Unknown `changed_paths` (`None`) blocks the merge. Such a PR gets `needs/owner` once with the comment `Protected path: the owner merges.`
3. P10: when `changed_paths` touch `tools/lab/**`, the PR also has an independent `Reviewed <sha7>: ok` at its head (`review_state` gives `reviewed ok…`).
4. P8 stays: the approved head is the merged head; a verified merge of `main` keeps the approval (`approval_carries`). Keep its tests green.
`docs/workflow/AUTOMATION.md`: a short section listing the four conditions.

0034 is the approved v3 build (owner, #929, 2026-12-02). This is a wiring task (§8.2). Everything new is behind a flag that stays off.

## Why
0034 §3.2 (merge-time check), §3.1, §8.3 P7–P10. Today any trusted comment of the right shape counts as an approval (F15) and paths are checked only at block parse (F19).

## Tests first
New file `tools/lab/tests/test_tick_merge_check.py`:
- `test_disabled_merges_as_today`
- one test per missing condition: `test_no_role_marker_blocks`, `test_lead_approval_on_architect_item_blocks`, `test_protected_path_blocks_and_asks_owner`, `test_unknown_paths_block`, `test_lab_tooling_without_review_blocks`
- `test_mixed_path_pr_takes_strictest_class` (product + `tools/lab/**`)
- `test_all_conditions_met_merges` (architect role and lead role)

## Not allowed
No edit to `.github/**`, `architect_apply.py`, `snapshot.py`, `entries.py`, `model_select.py`, `architect_pack.py` or the existing test files (except where named). No skipped test, no loosened gate. With the new flag off, Tick's actions, board text and board state are byte-identical to today: prove it with a test.

## Done when
The tests pass; the earlier Tick test files stay green unedited; `merge_check.enabled` stays false.

## Task block
```
paths: tools/lab/tick.py, tools/lab/config.json, tools/lab/tests/test_tick_merge_check.py, docs/workflow/AUTOMATION.md
read_first: proposals/0034-workflow-v3.md, tools/lab/tick.py, tools/lab/tests/helpers.py, tools/lab/tests/test_tick_surfaces.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: With merge_check on, Tick merges a merge:architect PR only with a role-marked approval, no protected path and, for tools/lab, an independent review; off is unchanged.
effort: heavy
merge: architect
depends: #W2C
release: auto
runner: any
order: 266
review: none
```

Signed: claude-architect, 2026-12-02

## W2M (filed 2026-12-02 by the batch run, A214, `depends: #1244`)

Title: **W2m: Tick posts one archive record of the pre-v3 checkpoints on ledger #856 and links it from the board (0034 §6.7)**

## What
1. When `usage_checkpoints` holds the `v3` entry and its start has passed, Tick posts once to ledger #856 a fenced JSON line `{"kind":"archive", ...ledger.archive_record(periods, totals, boundary)}` with `boundary` = the `v3` start and `sha` = the entry's `sha`. `totals` are the frozen totals of every earlier checkpoint as W2l's fold holds them.
2. Idempotent: the state key `checkpoint_archive` records `{boundary, comment_id}`; a second Tick, a rerun, a lost state (found by scanning the ledger for an `archive` line with the same boundary) or a later late completion never posts again. A late completion that belongs to a frozen period after the archive is posted changes the fold's totals only, and the board says `archived totals exclude N late lines`.
3. Board #855: under the usage lines, `**Archive (before v3):** <link to the comment>`; the frozen checkpoints leave the live usage lines. Raw ledger lines are never edited or deleted.
4. `docs/workflow/AUTOMATION.md`: a short "v3 meter and archive" section.

## Tests first
New `tools/lab/tests/test_tick_checkpoint_archive.py`: no `v3` entry changes nothing (byte-identical actions, board, state); one post at the boundary; no second post on rerun, lost state or late completion; the board link; the frozen totals equal `archive_record` on a fixture.

## Task block
```
paths: tools/lab/tick.py, tools/lab/tests/test_tick_checkpoint_archive.py, docs/workflow/AUTOMATION.md
read_first: proposals/0034-workflow-v3.md, tools/lab/ledger.py, tools/lab/tick.py
must_pass: python -m unittest discover -s tools/lab/tests -b
done_when: With a v3 checkpoint, Tick posts the pre-v3 archive once and the board links it; without one nothing changes.
effort: standard
merge: architect
depends: #1244
release: auto
runner: any
order: 271
review: none
```
