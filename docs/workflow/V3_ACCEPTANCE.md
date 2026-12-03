<!-- SPDX-License-Identifier: GPL-3.0-only -->
# v3 acceptance suite (0034 §8.1)

Suite: `tools/lab/tests/test_v3_acceptance.py`. Every row runs with the stage's flags **on**, in the fixture
config `v3_cfg()` built inside that module (`surfaces`, `owner_answers`, `lead`, `merge_check`,
`approval_role_marker`, `reviewer_needs_lead`). A green suite with the flags off is not activation evidence.
Where an existing test already proves a row with the flag on, the acceptance test runs it by name (`existing()`)
instead of copying it, so a rename or failure there fails the row here.

Run: `python -m unittest discover -s tools/lab/tests -b` (OK with W2k-b).
All rows below: **pass** at this head. Test names are `test_v3_acceptance.<Class>.<test>`.

## W2k-a #1262: merged rows

| Row | Acceptance test | Existing test it runs or cites | Result |
|---|---|---|---|
| fixture | `Fixture.test_fixture_flags_are_on_and_shipped_config_untouched` | none | pass |
| 1a malformed entry listed | `Row1a.test_1a_malformed_entry_listed` | `test_tick_surfaces.FoldTest.test_malformed_entry_listed_as_unparsed` | pass |
| 1a resolved without a link stays open | `Row1a.test_1a_resolved_without_link_stays_open` | `FoldTest.test_resolved_without_link_stays_open` | pass |
| 1a API error shows "scan failed", never an empty queue | `Row1a.test_1a_api_error_shows_scan_failed_not_empty` | `FoldTest.test_api_error_shows_scan_failed_not_empty`, `test_truncated_read_is_a_failed_scan` | pass |
| 1a only newer comments read | `Row1a.test_1a_only_newer_comments_read` | `FoldTest.test_only_newer_comments_read` | pass |
| 2a app-posted, agent-signed and "Recorded on behalf" comments are not answers | `Row2a.test_2a_app_agent_and_on_behalf_comments_are_not_answers` | `test_tick_owner.OwnerAnswers.test_app_posted_comment_is_not_answer`, `test_signed_agent_comment_is_not_answer`, `test_recorded_on_behalf_is_not_answer` | pass |
| 2a close with an agent comment is not an answer | `Row2a.test_2a_close_with_agent_comment_is_not_an_answer` | `OwnerAnswers.test_close_with_agent_comment_in_window_is_not_answer` | pass |
| 2a `null` never becomes `0` | `Row2a.test_2a_null_never_becomes_zero` | `test_ledger.*.test_unknown_values_are_null_not_zero`, `test_ledger_identity.*.test_null_and_zero_preserved`, `test_missing_key_and_invalid_values_become_null` | pass. Note: these ledger tests run with the default config, so they are not flags-on evidence (A222) |
| 3 each Lead op accepted | `Row3Apply.test_3_each_lead_op_accepted` | `test_architect_apply.LeadTest.test_lead_accepts_each_lead_op`, `test_lead_ops_and_signer` | pass |
| 3 each Architect-only op refused | `Row3Apply.test_3_each_architect_only_op_refused` | `LeadTest.test_lead_cannot_remove_needs_architect_or_add_needs_lead`, `test_lead_approve_refused_on_needs_architect`, `test_lead_approve_refused_on_protected_file` | pass |
| 3 design reviewer may add `needs/lead` (F11), `reviewer_needs_lead` on | `Row3Apply.test_3_design_reviewer_may_add_needs_lead_with_flag_on` | `LeadTest.test_reviewer_needs_lead_only_with_flag` (flag off refused) | pass |
| 3 a review role cannot approve | `Row3Apply.test_3_review_role_cannot_approve` | `LeadTest.test_review_and_reviewer_cannot_approve` | pass |
| 3 a push after approval is not merged | `Row3Merge.test_3_push_after_approval_is_not_merged` | related: `test_tick_merge_check.MergeCheckOn.test_approved_head_is_merged_head` (not run; this row uses the full fixture) | pass |
| 3 a PR that changes a protected file is not merged, any class (P9) | `Row3Merge.test_3_protected_file_pr_is_not_merged_in_any_class` (architect, lead, run-docs; four protected paths) | related: `MergeCheckEveryClass` | pass |
| 3 Opus chosen on each §6.4 trigger (#1231, #1239) | `Row3Model.test_3_opus_chosen_on_each_trigger` | `test_tick_lead_model.LeadModelTest.test_each_trigger_picks_opus`, `test_default_is_sonnet`, `test_below_threshold_stays_sonnet`, `test_pending_verdict_dated_from_status_like_the_pack` | pass |
| 3 design reviewer still dispatched on `needs/design-review` | `Row3Merge.test_3_design_reviewer_still_dispatched_on_needs_design_review` | related: `test_tick.DesignReviewTest.test_reviewer_wakes` (flags off) | pass |
| 3 a `role: lead` ledger line leaves Architect lock, seen and sightings unchanged, any order, on replay (W2h #1233) | `Row3LedgerFold.test_3_lead_ledger_line_leaves_architect_state_unchanged` | `test_tick_lead_wake.LeadLedgerFoldTest` (five tests) | pass |
| 3 stale wake: PR with `lab/verdict` pending past `verdict_stuck_minutes`, no other item, wakes the live Lead once; second tick starts no run (W2f2 #1239) | `Row3StaleWake.test_3_stale_pr_verdict_wakes_live_lead_once` (young PR: no wake; stale: one Lead run, no Architect run; locked and post-run ticks: none) | none for the PR case; claim case is `test_tick_lead_wake.LeadStaleWakeTest` | pass |
| P7 an `architect_apply` approval is accepted by Tick end to end (apply, comment body, `merge_check`) | `RowP7.test_p7_architect_apply_approval_is_merged_by_tick` (architect and lead roles) | none | pass |
| P7 an unmarked App approval is refused | `RowP7.test_p7_unmarked_app_approval_is_refused` | related: `MergeCheckOn.test_no_role_marker_blocks` | pass |

## Checkpoint rows: W2k-b #1236 (owner #1243, A212, A214; W2l #1244, W2m #1250)

Each test runs `tick.decide` with `ck_cfg()` (the `v3_cfg()` flags plus the `post-879`, `plan-1` and `v3` checkpoints,
the `v3` entry carrying a merge sha) and also runs the named existing tests by name. Class `RowCheckpoint`.

| Row | Acceptance test | Existing tests it runs | Result |
|---|---|---|---|
| `v3` entry starts the meter at its time; the archive record carries the sha | `test_checkpoint_v3_entry_starts_meter_and_archive_carries_sha` | `test_tick_checkpoint_archive.ArchiveTest.test_one_post_at_the_boundary`, `test_totals_equal_archive_record`; `test_tick_checkpoint.CheckpointFoldTest.test_line_at_boundary_counts_v3` | pass |
| fresh `v3` meter: only later runs count; earlier totals stop moving | `test_checkpoint_fresh_v3_meter_counts_only_runs_started_after_boundary` | `CheckpointFoldTest.test_line_at_boundary_counts_v3` | pass |
| boundary replay: a crossing run counts where it started, each event once, week/day unchanged | `test_checkpoint_v3_boundary_replay_crossing_run_counts_where_it_started` | `CheckpointFoldTest.test_crossing_run_counts_in_earlier_period`, `test_late_completion_reconciled_once`, `test_replay_deterministic`, `test_week_and_day_unchanged` | pass |
| duplicate and replayed ledger lines counted once | `test_checkpoint_duplicate_and_replayed_lines_counted_once` | `CheckpointFoldTest.test_duplicate_event_id_counts_once` | pass |
| unknown usage stays `null` (never `0`); usage split by pool (`claude`, `codex`, `chatgpt-subscription`) | `test_checkpoint_unknown_usage_stays_null_and_is_split_by_pool` | `CheckpointFoldTest.test_by_pool_and_unknown` | pass |
| archive posted once on #856 (rerun, lost state, late completion); board #855 links it | `test_checkpoint_archive_posted_once_and_board_links_it` | `ArchiveTest.test_no_second_post_on_rerun`, `test_no_second_post_on_lost_state`, `test_late_completion_never_reposts_and_is_counted`, `test_board_link_and_live_lines`, `test_failed_post_is_undone` | pass |
| archive: lost state with the cursor kept: the next pass reads the whole ledger through `load_snapshot` and does not post again (A225) | `ArchiveFullPassTest.test_checkpoint_archive_lost_state_keeps_cursor_reads_whole_ledger_and_does_not_repost` (full pass over a stateful fake GitHub) | `ArchiveTest.test_no_second_post_on_lost_state` (hand-built snapshot) | pass |
| archive: the comment op fails: persisted state cleared, retry line rendered, the next pass posts exactly once (A225) | `ArchiveFullPassTest.test_checkpoint_archive_failed_post_clears_state_shows_retry_and_posts_once_next_pass` | `ArchiveTest.test_failed_post_is_undone` | pass |

## W2n rows: W2k-b #1236 (A216; W2n #1255)

Class `RowW2n`: the pack, apply and Tick run together with `surfaces` and `lead` on, over the fake GitHub of
`test_w2n_delivery`.

| Row | Acceptance test | Existing tests it runs | Result |
|---|---|---|---|
| two failed Lead launches: the Architect pack carries `needs/lead` items and `role:lead` entries; apply accepts them | `test_w2n_two_failed_lead_launches_fallback_pack_and_apply_agree` | `test_w2n_delivery.FallbackItemsTest` (three tests; the pack decision rules over a live board at apply time) | pass |
| tampered manifest | none | `FallbackItemsTest.test_fallback_pack_item_survives_apply_even_if_board_reads_live`, `test_live_pack_drops_the_lead_item_in_apply_too` (fallback and apply agree) | not applicable (A226): pack row is runner-written, trusted (A222) |
| entry-only dispatch, pack, apply, next Tick: delivered keys stay in `seen`; no second wake | `test_w2n_entry_only_dispatch_pack_apply_next_tick_no_second_wake` | `EntryDeliveryTest.test_pack_records_delivered_entry_keys_in_ticks_form`, `test_entry_only_dispatch_then_completion_no_second_wake` | pass |
| failed surface scan: entries not marked delivered; next Tick after a good scan wakes (A222: one run, inbox fails and the assessment delivers a different entry; after completion the delivered key stays seen and wakes nothing, the recovered inbox entry wakes the Lead) | `test_w2n_failed_scan_not_delivered_then_wakes_after_a_good_scan` | `EntryDeliveryTest.test_failed_scan_acknowledges_nothing_and_wakes_again`, `test_update_board_drops_dispatch_mark_only_when_a_scan_failed`, `test_failed_scan_entry_wakes_architect_after_completion` | pass |

## Activation evidence

Filled by the activation run of 2026-12-03 (A233).

| Item | Value |
|---|---|
| #1163 merge sha | `805f6ab2503afb32c1336ca380d3f18aa3de8c17` (owner `Owner: activate v3 c46dffe`, 2026-12-03 04:27Z; merged at the approved head `c46dffe`) |
| #1163 merge time | 2026-12-03T04:52:26Z (the `v3` boundary) |
| Archive comment link | [#856 comment 7368527100](https://github.com/kalharbi11/wirescape-lab/issues/856#issuecomment-7368527100) (tick 05:13:58Z, first Tick after PR-B): one `kind: archive` line on the whole ledger; boundary `2026-12-03T04:52:26Z`, sha `805f6ab`; post-879 340 jobs / 247,502,039 tokens, plan-0028 292 / 204,967,155, plan-0032 122 / 71,919,564, equal to the frozen board lines |
| First `v3` meter reading | board #855 after that Tick: `Since v3 (2026-12-03T04:52:26Z UTC): 0 jobs, 0 tokens`; meter at start "not seen" (0036 G1: `_seven_day` misses `unifiedWindows`; data kept in the ledger, fix US-3 #1312) |
| Stage 0 canary (G6; recorded 2026-12-03, A227) | `agent-canary.yml` [run 47008547171](https://github.com/kalharbi11/wirescape-lab/actions/runs/47008547171), push to `main` `ae026b3`, success, 2026-12-03 01:05Z |
| W2p #1281 merged | `4ed75bd` (PR #1291, 2026-12-03 03:36Z), approved at `3e52752` after an independent review at that head |
| PR-A (activation flags) number, reviewed head, merge sha | #1299, `Reviewed 91349a8: ok` (778 lab tests OK); merged `a403db0` at 05:02:37Z, approved `91349a8` with `Lab role: architect`; CI green at that head after it was marked ready |
| PR-B (`v3` checkpoint) number, merge sha | #1314, `Reviewed dd4e70d: ok` (independent Sonnet subagent, 778 tests OK), approved `dd4e70d` (`Lab role: architect`), merged `ebe1507` at 05:13:08Z |

## Before the owner's approval (A227; planner #1270 §8)
1. W2k-b #1236 merged (`1e87380`, PR #1277). **Done.**
2. W2p #1281 merged after an independent review and the Architect's approval. **Done** (`4ed75bd`, PR #1291; A230).
3. #1163 carries the F3 additions (one Status vocabulary `done`/`partial`/`blocked` in both handoff templates; the optional `**Summary:**` line; STANDING rows for config and gate-code approval (Q4), the venue rule (Q6) and the `must_pass` filing rule), and an independent review at that head dated after step 2. **Done** (`Reviewed c46dffe: ok`, after W2p; the f8c4333 findings fixed).
4. PR-A is a draft on `main` after steps 1–2: `surfaces.enabled`, `owner_answers.enabled`, `merge_check.enabled`, `lead.enabled`, `approval_role_marker`, `reviewer_needs_lead` true; `architect_max_runs_per_day` 24; `review_max_runs_per_day` 20; `snapshot_shadow.enabled` false. Pinned asserts are inverted or replaced, never deleted; a new assert `merge_check.enabled == approval_role_marker`; tests check the type, not the value, of `lead.enabled`, `surfaces.enabled`, `owner_answers.enabled`. Lab CI green and an independent review ok at its head. Freeze: no other `tools/lab/**` merge after that review, or update and repeat. **Done:** draft #1299, `Reviewed 91349a8: ok`, 778 tests OK. Freeze in force from that review.
5. The Architect's docs PR: this file, TASKS, CURRENT, RULINGS; no open PR carries `architect-approved`. **Done** with the cloud run of 2026-12-03 (A230, A231).
6. Owner Board work wrapped up on the owner's explicit instruction (A228), and no job in flight.
7. The owner types `Owner: activate v3 <head sha7>` on #1163 (Q2). Then A221 as amended: merge #1163, mark PR-A ready and approve it, PR-B, Tick's archive, this table.

## First release (owner Q7, revised trial; A227)
Purpose: run the whole workflow under real concurrent load and measure it.
- **Slots:** 8 active task slots across eligible work. Runner, dependency, SR16 path, review and resource gates still apply. Refill as tasks merge, close, block or park; a task blocked on a far dependency is parked and replaced. Extra slots only to close a trial task or its replacement, with the reason recorded below.
- **Legs kept:** L1 #976 (approval carries `Lab role: lead`, or `architect` with the reason; Tick merges exactly that head; #856 shows builder, review and Lead runs under `v3`; no `merge check:` text left on the board); L2 #1124 (`merge: lead`) merges only with a `done` handoff, otherwise held with `needs/lead`; L3 W2o #1258 (reopen PR #1280, merge `main`): no merge without an independent review ok and a role-marked approval at its head. Independent work is not serialized behind them.
- **Stop admitting new trial work after 12 merged tasks** (blocked, parked or closed-unmerged tasks do not count), then report: merged throughput and elapsed time; overlaps; blocked, parked and replaced tasks; review and merge outcomes; Lead and Architect run counts; usage by pool; cap use and limit hits (Architect 24/day, review 20/day); stalls and failed dispatches. The owner gets a short assessment before the next release is scaled.
- **Stop rules:** a wrong merge, a wrong-venue dispatch, or a stall with no label for more than two Ticks: pause the affected lanes (`lead.enabled: false` by Q5 when the Lead is at fault), fix, validate through the normal gates, resume without asking the owner. Unaffected lanes may continue. A self-reported `done` is not proof that `must_pass` passed (planner D3 stays open).

Gate: [#1309](https://github.com/kalharbi11/wirescape-lab/issues/1309), closed by the Architect at the 12th merge; it releases the usage-study tasks US-2 #1313 and US-3 #1312 ([0036](../../proposals/0036-usage-study.md)). The report adds the 0036 usage facts to the metrics above. Slot use at release: four ready plus L3 in review; the PROMO chain waits behind #976. The pool has no more designed work (A233); that is a finding, not an exception.

| # | Task | Started | Merged / disposition | Notes |
|---|---|---|---|---|
| 1 | #976 PROMO Rhythm Lanes (L1) | released 2026-12-03 | | |
| 2 | #1124 M7-A3 (L2) | released 2026-12-03 | | |
| 3 | #1311 RB-10a `modules` section | released 2026-12-03 | | |
| 4 | #1310 US-1 usage_study.py | released 2026-12-03 | | |
| 5 | #1258 W2o (L3) | PR #1280 reopened 2026-12-03 with `main` merged (`576c318`, 794 tests OK); no new builder (A227); fixer merged `main` again, head `95e4a25`, Lab CI green | | review and Architect approval at the exact head. Architect run 2026-12-03: held at `95e4a25`, no independent review there yet; Architect read of the risky hunks found nothing High or Medium. `Reviewed 95e4a25: ok` (05:33Z) and `Approved for merge 95e4a25` (06:53Z) then landed, but **L3 finding (A236):** `main`'s `review_state` needs the marker at the comment's start, so Tick cannot merge the PR that fixes it; merge by a cloud Architect at `95e4a25` under A212(2) |
| 6–8 | #1040 → #1041 → #1042 PROMO chain | behind #976, one at a time | | #1040 PR #1325: M1 paired (+4.7 to +14.1 % on its own rows) and stock cards cannot pass for an override; held for the declared-change gate task M1-D/CARD-2 (A237), then `main` merged and re-run |
