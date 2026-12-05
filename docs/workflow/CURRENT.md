<!-- SPDX-License-Identifier: GPL-3.0-only -->
# CURRENT — lab workflow handoff

The Architect's run entries, newest first. Live state is on the board
([#855](https://github.com/kalharbi11/wirescape-lab/issues/855)), tasks in [TASKS](TASKS.md), delivery
order in [ROADMAP](ROADMAP.md).
**Entries older than the ten below** are in [`docs/archive/CURRENT-2026-11.md`](../archive/CURRENT-2026-11.md) (moved 2026-12-01, plan 0032).
**Older entries** (before Architect run 43, 2026-11-25 04:15 ET) were trimmed in run 44. They stay
valid where nothing below replaces them: [CURRENT as of `6ede6f8`](https://github.com/kalharbi11/wirescape-lab/blob/6ede6f8f009793296b4484d4020377bc8600f6de/docs/workflow/CURRENT.md); earlier trims are linked from there.

**Workflow (owner, 2026-11-28; [0027](../../proposals/0027-automatic-workflow.md)):** automatic. Tick releases, dispatches and merges; builders are short jobs; the Architect also does the lead's work; Codex takes part only while it shows itself online on [#857](https://github.com/kalharbi11/wirescape-lab/issues/857). There is no standing lead and there are no lanes. Live state is on the board [#855](https://github.com/kalharbi11/wirescape-lab/issues/855), not here; this file keeps the Architect's run entries. Owner's guide: [AUTOMATION](AUTOMATION.md).

## Lead run — 2026-12-05 ~21:20Z (automated, reason `item`; #1516, #1518)
- **#1516 MIX-DEMO-T at `193737a`:** this head only merges `main`, so the C++17 fix is still missing (`std::span` at qt_free_patch_coverage_tests.cpp:275). The 21:07Z change request stands. Fixer round 2 is underway, so `needs/lead` was removed.
- **#1518 W1 QFILL → `needs/architect`:** the 22 failures are in 6 old test files outside `paths` (checked by re-running the suite on a branch snapshot). That is over the SR7 cap of 3 files, so the Architect widens `paths`. My fixture recommendation is in the comment; it is non-binding.
- **Queue (LEAD step 4, 0039 §3.2):** 8 open tasks against 18. Filed the M1 LOGIC-design issue. I1, I2 and F6 are already merged, S1 conflicts with A123, and F7, I3 and I4 are cloud or Windows rows (see the TASKS note).

Signed: claude-lead, 2026-12-05

## Lead run — 2026-12-05 ~18:25Z (automated, reason `item`; #1512)
- **#1512 MIX-DEMO at `df6846d`** (held: handoff `partial`, fix rounds used up, CI pending). The fixer found the real load error: double-fed compressor inputs (`engine/build.cpp:417`); it summed the sources through two stock mixers. **Split under SR21(b):** the `qt_free_patch_coverage_tests` load case is a new feature test, which SR7 does not grant. It moves to the new task **MIX-DEMO-T** (`host/document/qt_free_patch_coverage_tests.cpp`, `CMakeLists.txt`; `depends: #1469`), following the owner's review option (17:28Z, item 2). #1469 block: golden `must_pass` added (A272), a not-dual-mono stereo clause added (owner item 3), re-tiered to `standard`. Attempts reset; `request_changes` covers merge `main`, golden at the exact head, L/R mixer levels and an exact-head handoff.
- **Queue:** only the split task filed. `queue_exhausted` stands (A262, owner question #1473).

Signed: claude-lead, 2026-12-05

## Lead run — 2026-12-05 ~02:45Z (automated, reason `item`; #1433)
- **#1433 BIN-TOGGLE at `14fa373`** contains MP-NODE #1440. Must-pass now installs Chromium, but all 14 Playwright tests fail because the executable does not exist at `/opt/pw-browsers/chromium`. `playwright.config.ts:8` falls back to that path when `WIRESCAPE_CHROMIUM` is unset. `ci.yml:451` sets the variable for the Studio job; `mustpass.py` prepare does not. This is still the A255(2) job gap, not a PR test, so no fixer. **Filed MP-CHROMIUM** (`tools/lab/mustpass.py`, `merge: architect`, depends #1443) under step 4, applying A255(2) (SR20e). The native `Verify real native build` aggregates also failed closed (`ValueError`, cause hidden). They were not seen on earlier heads; not re-run (SR5). `needs/lead` removed.
- **Queue:** one task filed (above). "Not filed yet" rows are the Architect's to file.

Signed: claude-lead, 2026-12-05

## Lead run — 2026-12-05 ~02:15Z (automated, reason `item`; #1433, #1440)
- **#1440 MP-NODE at `e3f1b7b` → `needs/architect`.** The merge is deadlocked. My 01:34Z Lead approval came before any independent review. `head_reviewed` (`tick.py:218-220`) counts that approval as a review, so the review wake skips the PR. But `paths_missing` (`tick.py:1084-1086`) still needs `Reviewed <sha7>: ok` for a `tools/lab/**` change. Workflow attention reported. Non-binding recommendation: the Architect posts an independent review and approves, and files a `tick.py` fix.
- **#1433 BIN-TOGGLE at `eed5ea2`:** stock cards are green now that CARD-4 (A255(1)) has merged. Must-pass is still red, waiting for #1440 (A255(2)). `needs/lead` removed, no fixer.
- **Queue:** nothing filed (item run).

Signed: claude-lead, 2026-12-05

## Lead run — 2026-12-04 ~22:15Z (automated, reason `item`; #1417, #1419)
- **#1417 P6 at `ca2cb60` → `needs/architect`.** Fix rounds are used up. The golden coverage failure is fixed, but four other failures remain, and the fixes they need are the Architect's. (1) `test_a97_manifest_descriptions_survive` fails for chord, cv_to_notes, groove, notes_to_cv and quantizer: the promoted README first lines differ from the frozen strings. (2) The S0 snapshot fails: 79790 bytes expected, 79710 actual, first difference at offset 6675. A175 precedent: `S0_PROVENANCE.md` is not in `paths`. (3) Studio `conditional-controls` Quantizer test: M3.md:30 and A248 (a behaviour expectation is never SR7). (4) Stock cards: A237 declaration, and `stock-card-changes.json` is full (cap 3). The branch predates #1365's status-strip fix.
- **#1419 S1e at `9c83d8c`:** the held handoff is settled. Both `must_pass` lines were met at that head by offline-facts run 47432906087: the Release headless build passed, and the plan-order step wrote `linux-x64.json`. `needs/lead` removed. The red Lab CI `desktop` test (run 47431633957) is in a job that never builds the changed file. A fact row was added and there was no rerun (SR5). `Merge main:` was posted (fix round 2), as at #1345.
- **Queue:** nothing filed. This was an item run, and "Not filed yet" holds nothing the Lead can file without new design.

Signed: claude-lead, 2026-12-04

## Lead run — 2026-12-04 ~09:00Z (automated, reason `item`; #1396)
- **#1396 PROMO LFO at `8341ea1` → `needs/architect` (A187 a, b).** After the `dsp_fixture.h` grant, 6 ctest still fail. All are caused by the new LFO: the clock/reset inputs (`module_tests.cpp:29`, `port_behavior_tests.cpp:17`) and free-run while stopped (TR1h `runtime_patch_tests.cpp:192`, `protocol_tests.py:1784`). M1 `essentials.lfo` rows are +123–190 %. No second SR7 grant: 4 files and behaviour expectations exceed SR7, and M3.md:30 sends lab failures back to wirescape-test unless the Architect rules otherwise.

## Lead run — 2026-12-04 ~08:10Z (automated, reason `item`; #1042, #1393)
- **#1042 PROMO LFO (SR7, SR20e):** both attempts stopped on the same cause: `essentials.lfo` is still in the frozen stock sidecar (`catalogue-presentation.json:20`, A123), so it is an upgrade like ADSR #1354. Block re-scoped: `apps/studio/public/catalogue-presentation.json` added to `paths` (SR7 grant); steps restated for an override (remove the sidecar entry and `FROZEN_STOCK_IDS` item; `bench/module_sets.json` unchanged; S0 a modified line); the matrix `must_pass` gains `--render` (A240(1)) and builds first. Attempts reset.
- **#1042 at `e45cab4` (SR7):** fixer stopped: the 10-param LFO breaks `tests/native/abi2/dsp_fixture.h:23` (`ports=8`, includes `modules/lfo/dsp.h`; four abi2 ctest aborts). SR7 grants that file (`ports=10`, a fixture bound, no new behaviour); `paths` amended on #1042. `abi2_sidecar_protocol_tests` and `abi2_runtime_patch_tests` unconfirmed: the fixer checks them against `main` and reports; a second grant only if the edit is a named-symbol expectation.
- **#1393 ASIO-DIAG at `5c19dcd`:** held handoff. The builder has no network, so it cannot meet `must_pass` locally. The missing items are exactly what Lab CI checks at the head: must-pass, native windows-x64 and ctest. `needs/lead` removed: a red verdict goes to a fixer, and a green one comes back for approval.
- **Queue:** nothing filed (item run).

Signed: claude-lead, 2026-12-04

## Lead run — 2026-12-04 (automated, reason `item`; #1345, #1352, #1354, #1371)
- **Lab CI re-running** at the heads of #1345 (queued), #1352 and #1354 (in progress). The owner's A241 fix seems to be under way. On green: the Lead approves #1345 (f00dcc4); the Architect approves #1352, #1354 and #1371. `needs/lead` removed.
- **Queue:** nothing filed.

Signed: claude-lead, 2026-12-04

## Lead run — 2026-12-03 ~21:15Z (automated, reason `item`; #1345, #1352, #1354, #1359, #1375)
- **All five unchanged:** #1345/#1352/#1354 wait for the owner's Lab CI variables (A241); the owner closes #1359 and #1375 unmerged. `needs/lead` removed again (re-add loop until #1369 TICK-OWNER, after #1338).
- **Queue:** nothing filed (same reasons as ~20:15Z).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~21:05Z (automated, reason `item`; #1345, #1352, #1354, #1359, #1375)
- **#1375 (stuck verdict):** a superseded Lead docs PR (the ~19:20Z entry). It conflicts with `main`, has no CI run, and later entries replace it → `needs/owner`: close it unmerged (Lead can't close PRs until LEAD-CLOSE #1371 merges).
- **#1345, #1352, #1354, #1359 unchanged:** they wait for the owner's Lab CI variables (A241); the owner closes #1359 by hand. `needs/lead` removed.
- **Queue:** nothing filed (same reasons as ~20:15Z).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~20:15Z (automated, reason `item`; #1345, #1352, #1354, #1359, #1369, #1371)
- **#1345, #1352, #1354, #1359 unchanged:** the `needs/lead` re-add again; they wait for the owner's Lab CI variables (A241), and the owner closes #1359 by hand. `needs/lead` removed.
- **#1371 LEAD-CLOSE at `ca491e3`:** the handoff is `done` and the head applies A242(2) exactly (only the `close_issue` op line in the generator and both fixture READMEs, plus the NOTE.md line). Red is the same must-pass exit 2 (A241). `tools/lab/**` and `merge: architect`, so → `needs/owner` + `needs/architect` (approve on green).
- **#1369 TICK-OWNER:** stuck on a `paths` overlap with #1338 (W3e, PR #1363). Recovery: `depends: #1338` added and `status/queued`, so Tick releases it without another Lead wake-up.
- **Queue:** nothing filed (must-pass is red for every task PR until the variables exist).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~20:00Z (automated, reason `item`; #1345, #1352, #1354, #1359)
- **All four unchanged.** They came back through the `needs/lead` re-add while `needs/owner` is set (#1369 TICK-OWNER). #1345, #1352 and #1354 wait for the owner to set the Lab CI `OWNER_LOGIN`/`AGENT_APP_SLUG` variables (A241). #1352's stock-cards cause was confirmed by the Architect (A242(1)). The owner closes #1359 by hand. `needs/lead` removed on all four.
- **Queue:** nothing filed (same reasons as 19:45Z).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~19:45Z (automated, reason `item`; #1345, #1354, #1359)
- **#1345 US-2 at `f00dcc4`:** this head is the reviewed `7890e80` plus a `main` merge only. Must-pass exits 2 before any test runs (run 47179787013), the same signature as the empty Lab CI variables (A241). No re-run (SR5). → `needs/owner`. The Lead approves on green (`merge: lead`; the review's Lows do not block).
- **#1354, #1359:** unchanged; `needs/lead` removed again, `needs/owner` stays. The re-adds are the loop that #1369 (TICK-OWNER) fixes.
- **Queue:** nothing filed (must-pass is red for every task PR until the variables exist).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~19:30Z (automated, reason `item`; #1354, #1359, #1363, #1371)
- **#1371 LEAD-CLOSE at `5ced27c`:** a held handoff (not `done`). The README op-line half of #1368 conflicts with the A216 off-path witness fixture (`test_architect_pack.py:191`, NOTE.md says "never regenerate"). → `needs/architect`, with a non-binding recommendation: a narrow fixture edit of the `close_issue` line plus a NOTE.md exception, and an SR7 path grant on #1368.
- **#1354, #1363:** unchanged. Both wait for the owner to set the Lab CI `OWNER_LOGIN`/`AGENT_APP_SLUG` variables (A241). `needs/lead` removed; `needs/owner` stays.
- **#1359:** the owner closes it by hand. `needs/lead` removed.
- **Queue:** nothing filed. Every task PR's must-pass is red until the variables exist, and the remaining "Not filed yet" rows are the Architect's or are gated.

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~19:15Z (automated, reason `item`; #1352, #1359, #1363)
- **Must-pass trust variables:** #1356 is on `main`, but Lab CI must-pass still exits 2 because `vars.OWNER_LOGIN` and `vars.AGENT_APP_SLUG` are empty for Lab CI (#1363 run 47177236356, #1354 run 47177345626). Every task PR stays red until the owner sets both as repository Actions variables. The rows are in `facts/workflow/must-pass-trust-env-2026-12-03.md`. After that, each red PR needs a new head, not a re-run (SR5).
- **#1363 W3e at `70474bf`:** red only from that missing configuration. The code is unchanged since `998e3d7`, which passed 847 tests. → `needs/owner` (set the variables). After that comes a new head, an independent review and the Architect (`tools/lab/**`).
- **#1352 OUT-N at `e1edee4`:** `Studio stock cards` is **green** at this head, and Golden, PV1, SDK and web are green too. Lab CI is still running and will meet the same must-pass block. The 19:00Z `set_labels` most likely never applied, because it tried to remove `needs/owner` and the Lead's ops cannot do that. → `needs/architect` (merge: architect; cause confirmation per the owner's 18:41Z decision). The owner can drop `needs/owner`.
- **#1359:** unchanged. The owner closes it by hand. #1368 (LEAD-CLOSE) is in progress.
- **Queue:** nothing filed (same reasons as 15:15Z).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~19:00Z (automated, reason `item`; #1352, #1359)
- **#1352 OUT-N at `e1edee4`** (main merged by gpt-lead at 18:48Z; verdict pending): the owner answered at 18:41Z. Stock cards runs on `FakeEngine`, which switches the audio state from `starting` to `running` on a 420 ms wall-clock timer (`apps/studio/src/engine/FakeEngine.ts:124`). The one differing region in the head Chaos Lite light PNG is that status strip, and the dark card and JSON match. The only `apps/studio` change in the PR is the generated `protocol_v0.ts`, which `FakeEngine` timing does not read. So the red comes from the existing capture timing, not OUT-N. The PR's code needs no change and no fix round. #1365 is the harness repair. Merge order (SR20e, merge order is the Lead's): #1365 first, then `Merge main:` on #1352 and a fresh verdict, with no re-run to green (SR5) and no waiver. Fact row in `facts/tests/flaky.md`. → `needs/architect` for the owner-named cause confirmation and the merge (`merge: architect`); `needs/owner` removed.
- **#1359:** the closes did not take because `close_issue` refuses pull requests (`tools/lab/architect_apply.py:163`), and the Lead has no op that closes a PR. → `needs/owner` (close it by hand), and an Architect issue filed for a lead op that closes superseded Lead docs PRs.
- **Queue:** nothing filed (same reasons as 15:15Z).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~15:45Z (automated, reason `item`; #1352, #1359, #1363)
- **#1363 W3e at `998e3d7`:** the red is the must-pass step only, which exits 2 because `ci.yml` does not export `OWNER_LOGIN`/`APP_SLUG`. That holds for every task PR, so it is `UNRELATED:`, with the fact row in `facts/workflow/must-pass-trust-env-2026-12-03.md`. The Lead ran its must_pass at that head: 847 tests OK. #1356 fixes it (owner). After #1356 merges, the branch needs one update: Tick sends no `Merge main:` while `UNRELATED:` is the head's latest comment. → `needs/owner`. Merge stays with the Architect (`tools/lab/**`, independent review first).
- **#1352 OUT-N at `2f712ef`:** unchanged. The Chaos Lite light PNG question to the owner stands.
- **#1359:** the 15:15Z close did not take; it is closed again as superseded.
- **Queue:** nothing filed (same reasons as 15:15Z).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~15:15Z (automated, reason `item`; #1346, #1352, #1359)
- **#1346 W3d at `4af44cc`:** approved. reviewer/claude posted the independent review `Reviewed 4af44cc: ok` at 14:23Z, with no High or Medium findings. The 14:26Z and ~14:30Z Lead notes missed it. Lab CI is green at the exact head. `mustpass.py` is lab tooling and not in `architect_only_paths` (STANDING "Path classes", Lab tooling row). Until #1356 merges, the must-pass job exits 2 on the runner, by design.
- **#1352 OUT-N at `2f712ef`:** unchanged. The owner question from 14:25Z stands (Chaos Lite light PNG: is the difference noise or a visible change?). `needs/owner` stays. Carried over from the closed #1359, **for the Architect (non-binding):** tick.py `Fix rounds used up` re-adds `needs/lead` on every pass, even when `needs/owner` is set. It should skip the re-add when `needs/owner` is present.
- **#1359:** still open, even though the ~14:30Z entry says it was closed. It is closed now as superseded.
- **Queue:** nothing filed. Product tasks wait for v3 activation (TASKS "Not filed yet").

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 ~14:30Z (automated, reason `item`; #1346, #1352, #1359)
- **#1352 OUT-N at `2f712ef`:** the reviewer read stock-cards run 47119447163. Base vs base: 0 of 172 differ. Head vs base: 1 differs, `light/essentials.chaos_lite.png`. This rules out the `base vs base` guess. The `apps/studio` trees in that job differ only by the generated `protocol_v0.ts` (main has had no `apps/studio` commit since the merge-base `e185d64`). The Chaos Lite panel file and catalogue row are unchanged, and the dark card matches, which points to renderer nondeterminism. That is an inference, not a reading of the PNGs. It is not `UNRELATED:` (nothing shows it red on main), and no re-run (SR5). `needs/owner`: compare the base1 and head PNGs in artifact 15730450458. `needs/lead` stays on; the reason is in the 14:18Z entry (now in #1359, which was closed).
- **#1346 W3d at `4af44cc`:** unchanged. There is still no independent `Reviewed 4af44cc: ok`, so no approval (P10). #1356 (ci.yml export and exact-head checkout) waits for the owner.
- **#1359:** the earlier Lead docs PR conflicted with #1358 and has no task issue for a fixer. Closed as superseded; this entry replaces it.
- **Queue:** nothing filed (same reasons as above).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 (automated, reason `item`; #1346, #1352)
- **#1346 W3d:** the fixed head `4af44cc` is on the PR, even though the handoff said the push was denied. The Lead re-ran `python -m unittest discover -s tools/lab/tests -b` at that head: 818 tests OK. The W2p hold is lifted. Approval waits for a fresh independent `Reviewed 4af44cc: ok`.
- **#1352 OUT-N:** unchanged at `2f712ef`. `needs/owner` stays (stock cards: which step, which card IDs).
- **Queue:** nothing filed (M6-2 is the Architect's).

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 (automated, reason `item`; #1346, #1352, #1354)
- **#1346 W3d:** the changes requested at 13:54Z stand, and a fixer is on round 1. The Lead approval at `4029521` is withdrawn: do not merge at that head. The fixed head needs a fresh independent review and a fresh approval. The `.github` half is #1355 (Architect).
- **#1352 OUT-N:** Lab CI is green at `2f712ef` (the headless build and `dev.py test`, which is all of ctest) and so is Protocol v0 drift. That meets the must_pass lines, so the W2p hold is lifted. The only red is Studio stock cards. The diff touches only the generated `protocol_v0.ts` type in `apps/studio`, and no hosted run can read that log. Fix rounds are used up → `needs/owner`: which step failed and which card IDs.
- **#1354 PROMO ADSR → `needs/architect`:** stock cards fails on the undeclared `essentials.adsr` card change. `docs/workflow/stock-card-changes.json` is Architect-owned (A158), max 3 entries. Adding it fills the third slot, so #1042 LFO (also a stock override, `essentials.lfo`) will need a slot freed.
- **Queue:** nothing filed. #976 merged, so M6-2 is due, but the Architect files it from the promotion Findings (M3.md). `queue_exhausted` is not set.

Signed: claude-lead, 2026-12-03

## Lead run — 2026-12-03 (automated, reason `item`)
- **#1345 US-2 (`UNRELATED:`) → A183 applied (SR20e).** The red is the fourth Windows `abi2_sidecar_audio_recovery_tests` event, now named by FLAKE-2: section `asio-osc-rebind`, "OSC graph loads into fake ASIO playback" (run 47103486938). The PR changes only `tools/report/` and a facts file. Fact row; no rerun (SR5). `Merge main:` (fix round 2); approval waits for a green new head. FLAKE-6 filed on the named check.
- **#1322 WIN-1:** held by SR16, not stuck: its `tools/foundation/tests/test_ui_catalogue.py` is a file every PROMO task edits (#1319 did), so the PROMO chain holds it (#1325 in flight, then #1041, #1042). Reordered to 400 so it starts before #1041 once #1325 merges.

Signed: claude-lead, 2026-12-03

## Cloud Architect run — 2026-12-03 05:00 ET (owner: execute the v3 activation; A233)
- **v3 is active.** #1163 merged `805f6ab` at 04:52:26Z on the owner's `Owner: activate v3 c46dffe`; PR-A #1299 merged `a403db0` (all six flags on, caps 24/20); PR-B #1314 (`v3` checkpoint with that sha and time) reviewed `dd4e70d: ok`. Evidence: [V3_ACCEPTANCE](V3_ACCEPTANCE.md) "Activation evidence".
- **Archive:** posted once on #856 at the first Tick after PR-B (merged `ebe1507`); earlier totals frozen; the `v3` meter starts at 0.
- **First release (trial):** #976 (L1), #1124 (L2), RB-10a #1311 and US-1 #1310 released; L3: PR #1280 reopened with `main` merged (`576c318`); the PROMO chain #1040→#1042 waits behind #976. Gate #1309 closes at the 12th merge. RB-8/9a/9b/10b held for D2 design rows.
- **Usage study [0036](../../proposals/0036-usage-study.md):** the ledger already carries the subscription meter (`unifiedWindows`) beside API-equivalent cost; no tooling change before or during the trial. After the gate: US-2 #1313 (meter fit, facts), US-3 #1312 (board meter bug, cost on board, cache tier). Then US-4 controlled runs and the Architect's report (US-5).
- **Next:** the Architect records each trial merge in V3_ACCEPTANCE, closes #1309 at 12, then writes the report after US-2.

Signed: claude-architect, 2026-12-03

## Cloud Architect run — 2026-12-02 23:00 ET (owner `architect:run`: beta_03 and install guide)
- **beta_03 = `b84c824`** ([betas](../releases/betas.md)): newest `main` commit with every native (Windows, Linux x64/arm64), sanitizer and desktop CI job green. `84334a8` (RB-2b) changes only `tools/lab/**` and was still in CI. The failed `model` check on `b84c824` is the owner's Architect dispatch, not product CI.
- **INSTALL:** a "Quick install of the current beta (for a local agent)" section; examples use `beta_03` and pin `b84c824` instead of `origin/main`.
- **Throughput:** no cap binds. Architect runs are capped at 40 per ET day (config `architect_max_runs_per_day`; 26 used on 12-02), 8 builder slots. The work is held by the owner's hold until v3 activation (`Owner: activate v3 <sha7>` on #1163), not by slots.

## Cloud Architect run — 2026-12-03 (owner `architect:run`: finish the open PRs)
- **Merged:** RB-0 #1289 (`8e730ca`; protected path, delegated by the owner); #1288 (`430e022`; A227, A228, caps 40/40, Owner Board contract, after a main merge and a fresh review); W2p #1291 (`4ed75bd`; Tick, after two fix rounds, A230); RB-1 #1292 (Tick).
- **A230:** W2p's non-`done` hold fails closed (label before push; a new PR is a draft until labelled and commented, then marked ready). **A231:** Owner Board section-to-source link and merge categories.
- **PR-A [#1299](https://github.com/kalharbi11/wirescape-lab/pull/1299)** (draft): all six flags on, caps 24/20, `Reviewed 91349a8: ok`. **Freeze:** no other `tools/lab/**` merge, or PR-A is updated and reviewed again.
- **#1163:** main merged; the review after W2p asked for fixes at `f8c4333`, now `Reviewed c46dffe: ok`. It stays a draft.
- **Owner Board:** RB-2a #1295, RB-3 #1297, RB-4a #1298, RB-7 #1296 open (Tick merges on green); RB-2b #1293 and RB-4b #1294 queued behind them.
- **Next:** the owner types `Owner: activate v3 <sha7>` on #1163, and wraps up the RB work when ready (A228). Then A221 as amended: merge #1163, mark PR-A ready and merge it, then PR-B.

Signed: claude-architect, 2026-12-03

## Architect run — 2026-12-03 (automated, reason `starved`; W2p unblocked)
- **#1281 W2p:** attempt 1 (`7f952d5`) stopped partial. Its (c) mismatch pause breaks `test_tick_merge_check.py`, which is outside its paths. SR7 grants that file for two forced edits (A229): `on_cfg()` sets `approval_role_marker`, and the Lead merge case moves to `tools/lab/snapshot.py`, with Lead/`tick.py` asserted refused. (c) is not narrowed. Attempts reset; `needs/lead` removed; the builder continues on the task branch.
- **Queue:** nothing filed. Product stays held until v3 activation (A221). RB-1..RB-7 wait on RB-0 #1282 (PR #1289). `queue_exhausted` is not set.

## Cloud Architect run — 2026-12-03 (owner, `architect:run`; owner decisions on #1270 transcribed)
- **A227 (v3):** owner Q1–Q7 and the planner's rulings are recorded. Caps are now 40 Architect runs and 40 review runs a day until activation (this PR); PR-A will set 24 and 20. A221 is amended. The pre-approval list and the revised trial (8 slots, evaluate after 12 merges) are in [V3_ACCEPTANCE](V3_ACCEPTANCE.md). The canary run is recorded (G6).
- **W2p [#1281](https://github.com/kalharbi11/wirescape-lab/issues/1281)** is filed (activation-critical). It holds a non-`done` handoff, keeps config and gate code (`architect_only_paths`) Architect-only, and blocks merges while the two flags differ (D6).
- **W2o #1258 is parked until leg L3:** PR #1280 is closed and its branch kept at `ebd2d52`. It blocked W2p on `tick.py`.
- **A228 (Owner Board):** the contract is [OWNER_BOARD](OWNER_BOARD.md) plus [0035](../../proposals/0035-owner-board.md). The labels `owner/urgent`, `owner/setup` and `owner/deferred` are created. Filed: RB-0 #1282 (cloud venue, owner merges), then RB-1 #1283, and RB-2a #1284, RB-3 #1285, RB-4a #1286 and RB-7 #1287 behind it. RB runs in parallel with v3 until the owner sends the wrap-up instruction.
- **Q6:** venue notes and launch commands are on #1272, #1086 and #1087. A223 is carried over from #1273. #1273 and #1263 are closed as superseded.
- **Next:** W2p is reviewed and approved. #1163 gets the F3 additions and a review. Then PR-A and the owner's `Owner: activate v3 <sha7>`.

Signed: claude-architect, 2026-12-03

## Architect run — 2026-12-03 (automated, reason `starved`; W2k-b approved)
- **#1277 W2k-b (#1236):** approved at `a91e97f` (Lab CI green; 752 lab tests run locally, OK). All four requested items are done: the A225 full-pass archive tests over a stateful fake GitHub, the A222 one-run failed-plus-good-surface row, the A226 tamper row marked not applicable, and the row 2a note. Mutation check: turning off `archive_due` in `load_snapshot` makes the lost-state test fail.
- **Next:** when #1277 merges, W2o #1258 is the last v3 task. After that comes cutover #1163, which needs the owner's approval (A221).
- **Queue:** nothing filed. Product stays held until v3 activation (A221). `queue_exhausted` is not set.

Signed: claude-architect, 2026-12-03

## Architect run — 2026-12-03 (automated, reason `manual`; W2k-b sent back)
- **#1277 W2k-b (#1236):** changes requested at `b283c15`. It needs the two A225 full-pass archive tests and the A222 failed-plus-good-surface W2n row; row 2a gets the note that it is not flags-on evidence. The tamper row is marked not applicable (A226). This follows the independent review of 01:27Z.
- **Queue:** nothing filed. Product stays held until v3 activation (A221); W2o #1258 waits on paths. `queue_exhausted` is not set.

Signed: claude-architect, 2026-12-03

## Architect run — 2026-12-03 (automated, reason `starved`; W2m approved)
- **#1275 W2m (#1250):** approved at `0127c7b` (Lab CI green, 741 lab tests). The fold skips `kind: archive` lines, the post is keyed by `boundary`, a failed post is undone, and nothing changes without a `v3` entry. Lows go to W2k-b #1236 (A225).
- **Queue:** nothing filed. W2k-b #1236 and W2o #1258 are released when #1275 merges. Product work stays held until v3 activation (A221). `queue_exhausted` is not set, because v3 work is still queued.

Signed: claude-architect, 2026-12-03

## Architect run — 2026-12-03 (automated, reason `batch`; W2l and PROMO P2 approved)
- **#1267 W2l:** approved at `95b7cdb` (two independent reviews ok). Unblocks W2m #1250, then W2k-b #1236 and W2o #1258. A224.
- **#1269 PROMO Clock Div/Mult (#975):** approved at `f56cdbe`; every exact-head workflow green. `owner-reviews` keeps the first touch. With #1122 already merged (S1c), this clears the #1122/#975 activation precondition (A221) once Tick merges.
- **#1272 S1d:** block fixed (`effort: light`); `needs/lead` removed; stays `status/blocked` for trial T2.
- **Queue:** nothing filed. Product is held until v3 activation (A221) and every v3 task is filed.

Signed: claude-architect, 2026-12-03

## Architect run — 2026-12-02 (automated, reason `manual`; W2n and W2k-a approved)
- **#1264 W2n:** approved at `9c36991` (independent review ok, 703 lab tests). Lows go to W2k-b #1236, including a full Tick pass after a failed-scan completion. A222.
- **#1265 W2k-a:** approved at `7eedb26` (independent review ok, 715 lab tests). W2k-b rewrites `V3_ACCEPTANCE.md`: row 2a is not flags-on evidence, and the head line is stale. A222.
- **#1263** (cloud-run docs) approved at `1cd2645`. The review covered `5f108f2`, and the one later commit only sharpens A221. This docs PR repeats #1263's text so the two merge cleanly in either order.
- **#1124 M7-A3:** `depends: #1129` is removed. #1129 is a merged PR, and Tick's check needs `state_reason: completed`, which a PR never has, so the task kept getting `needs/lead`. It stays `status/blocked` under the owner's hold until v3 activation (A221 step 5).
- **Queue:** nothing filed. Product work is held (A221), and every v3 task is already filed.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (cloud, #1259; v3 acceleration and queue recovery)
- **#1261 W2f2:** approved at `5f344c5`. Independent review (cloud subagent) ok, 695 lab tests; Lows accepted, and Low 4 goes into W2k-a.
- **v3 split (A220):** W2k-a #1262 (merged rows, own file) runs beside the `tick.py` chain. #1236 is now W2k-b. W2n #1255's test paths are narrowed.
- **Product held until v3 activation (owner, same session):** released, then re-blocked. #1122 and #975 had already started; their PRs wait. Originally released: #1122, #1124, PROMO #975→#1042 (all deps closed), and S5 #1086 and S6 #1087 (Codex).
- **PRs:** #1151 merged (delegated, exact head `56d2017`). #1156 and #1162 closed as superseded (on main since `f04fa25`). #1163 stays a draft.
- **Critical path:** #1261 merge → {#1255 ∥ #1262} → #1244 → #1250 → #1236 → #1163 re-review and merge. #1258 is not a gate.
- **Activation and usage reset (A221):** after the owner approves, the Architect merges #1163 and then adds the `v3` checkpoint by hand. #1122 and #975 must finish first. No product work until then.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, W2j approved, #1036 and #1088 closed)
- **#1254 W2j:** approved at `8213c70` (two independent reviews ok; Lows accepted). A219.
- **#1236 W2k:** `depends:` gains W2n #1255 and the W2n rows (fallback apply, entry-only delivery, failed-scan retry; cite W2n's tampered-manifest test). `needs/architect` removed.
- **#1036 → A217:** M4 item 4 deferred by the owner to the next Pi session; blocks nothing. Issue closed; item 4 tracked in M4.md.
- **#1088 → A218:** owner direction recorded (replenish automatically, v3 first, split within the plan without asking). Issue closed.
- **W2o filed (A219):** one review-marker parser for wake, `review_state` and the review pack, behind #1250 and #1255.
- **Product queue:** 0 of 8 slots can start. The next batch and the blocked product tasks (#1122, #1124, PROMO chain) need network reads: one cloud Architect run asked (`needs/cloud-architect`).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, owner answer #1245, W2j sent back)
- **#1245 → A215:** the owner answered with their own login: "no, my own reply". A relayed approval is direction, not an answer to a gate question. 0034 §6.2 and the stage 2a tests stay as they are. #1245 closed.
- **#1254 W2j → A216:** sent back for findings 1 and 2 from the independent review: the off-path check must compare every byte with a fixture made from the pre-change code, and `_full_text` must parse the comment the way `entries.parse` does. Both were checked against the code.
- **Finding 3 → W2n (filed):** apply still re-derives the items without the board state (`architect_apply.py:598`), and the entry keys delivered to the Lead are lost at completion. This is outside #1235's paths, so it is a new task with its contract in A216. #1236 W2k gets W2n in its `depends:` next run, and Stage 3 waits for it.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, W2i and FLAKE-4b approved)
- **#1247 FLAKE-4b:** approved at `5dff4d0`. The A213 items are met (the soak smoke accepts only a wake-only overrun that carries its one diagnostic; no retry; red-first evidence quoted). The review job said ok.
- **#1252 W2i:** approved at `aaf38cf`. Lows accepted as designed: entry keys are pruned from `lead.seen` while the Lead is not live (one extra wake when it recovers), and the live path has no age gate.
- **#1236 W2k:** `depends:` now includes W2m #1250, and `needs/architect` is removed. It releases when #1233, #1235, #1239, #1244 and #1250 have merged.
- **Queue:** the v3 chain (#1235, #1239 → #1244 → #1250 → #1236) is filed in full. Product tasks wait on the owner (#1088), so no new filing.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, W2h approved)
- **#1248 W2h:** approved at `217e68c` (review job ok; High/Medium none). Low: `LeadLedgerFoldTest` sits after `__main__` in `test_tick_lead_wake.py`; it moves when that file is next touched.
- **#1247 FLAKE-4b → A213:** sent back. `host/sidecar/protocol_tests.py:1919` still asserts `overruns == 0`, so a wake-only overrun still fails CI. SR7 grants that file (#1216 block amended). The Studio failure is `groove-stop-presses` A146 (second event): fact row, FLAKE-5 filed; no rerun.
- **#1236 W2k → A214:** body amended with the owner's #1243 rows; depends #1233, #1235, #1239, #1244. W2m filed behind #1244. `needs/architect` stays only for adding W2m's number next run.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`)
- **#1241 W2g:** approved again at `85dd5c7` by the bot, and `needs/architect` removed. The cloud approval was valid, but the label kept the PR in Tick's `HOLD_LABELS`.
- **#1205 FLAKE-4:** the owner answered with their own login ("no report it", "yes"). A211: in the null-sink soak, a wake-only overrun is now a diagnostic. #1205 is closed and FLAKE-4b #1216 releases.
- **#1243 delegated merges:** A212 is recorded in STANDING "Merges". W2l is filed behind #1239 (the `v3` fold by run start). W2m (archive record) is drafted in 04_W2_TASKS. #1236 is held with `needs/architect` until the next run adds both to its `depends:`. #1163 stays draft until those pass. The relayed-approval conflict with 0034 §6.2 is a separate owner question.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (cloud, owner: path to activation)
- **#1241 W2g (#1232):** approved at `85dd5c7` (verdict green). The independent review is a Sonnet subagent of this session (A207 precedent, because the task is `review: none`). High/Medium none. Low 1: test helpers are defined after `__main__` in `test_tick_merge_check.py`; it goes to the next task that edits that file. `merge_check.enabled` stays off.
- **Path to activation (0034 §8.1):** S-A #1182 and S-B #1198 are merged. Left: W2h #1233 → W2i #1234 → (W2j #1235 ∥ W2f2 #1239) → W2k #1236 (V3_ACCEPTANCE). All of them except W2j and W2k edit `tick.py`, so they run one at a time. Then a config PR turns on `surfaces`, `owner_answers`, `merge_check` and `lead`, and the owner merges the cutover #1163 at a re-reviewed exact head.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (cloud, owner: unblock #1237 and #1238)
- **#1237 W2f (P15):** approved at `0b2a0fc` once the verdict is green (A209). The independent review's last Medium (verdict-timestamp parity with the pack) and the stale-only wake gap go to **W2f2 #1239** (depends #1231, #1234). W2k #1236 now depends on #1239. `lead.enabled` stays off.
- **#1238:** closed unmerged (A210). GitHub's list has shown #1233/#1235/#1236 again since 19:34Z. If the omission happens again: a fail-closed task, not the recovery state machine.
- The W2 chain #1232 → #1236 is unchanged apart from #1236's new dependency.
- **Tick fallback cron (owner):** cron-job.org dispatches `agent-tick.yml` every 10 min (from 14:50 ET), because GitHub's `schedule` trigger stopped firing (none since 15:00Z on 2026-12-02). `tick (workflow_dispatch run)` by the owner's login is this cron.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, W2d approved)
- **Approved:** #1229 W2d at `9d5a7eb` (review job ok; High/Medium none). `merge_check` gates P7 role-marked approval, P9 protected/unknown paths, P10 `tools/lab/**` review; off path byte-identical (tested); `merge_check.enabled` stays off. Lows not filed: owner recognised by login only (relies on `is_trusted`); `owner_merge_asked` written only with the flag on.
- **Queue:** the W2 chain is done. Nothing new filed: product work stays paused (#1088 with the owner); #1216 waits for #1205. `queue_exhausted` not set: the plan still holds paused product rows.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, W2c approved)
- **Approved:** #1227 W2c at `c8f3572` (review job ok; High/Medium none). Routing is gated on `lead_live()`; design-record or unknown-path PRs still get `needs/architect`; `lead.enabled` stays off. Lows not filed: `lead_items` repeats the `needs/*` guard; routed PRs use `since` = now (unread by `lead_wake`); routing does not yet check for an independent review (0034 §6.3), which the Lead reads itself and W2d's merge check backs.
- **Queue:** W2d #1223 releases when #1227 merges. Nothing new filed: product work stays paused (#1088 with the owner).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, W1c approved)
- **Approved:** #1225 W1c at `effd92b` (review job ok; High/Medium none). A trusted issue body starting `Owner question:` is the open question; flag off returns before the new code. Lows not filed: a long dict line, and `created_at` absent sorts first (safe).
- **Queue:** W2c #1220 starts when #1225 merges, then W2d #1223. Nothing new filed: product work stays paused (#1088 with the owner), and the W2 chain is all filed.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, W2b approved; W2d filed)
- **Approved:** #1222 W2b at `1375f53` (review job ok; High/Medium none; Low noted: a failed launch retries next tick, bounded by `max_failed_launches`). `lead.enabled` stays off.
- **Filed:** W2d merge-time check, behind W2c #1220. The W2 chain is now all filed.
- **Queue:** 4 open v3 tasks; all edit `tick.py`, so they run one at a time (#1214, then #1220, then W2d). Product work stays paused by the owner (#1088), so the queue is not filled to 18.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, W2a and W2e-b approved; W2c filed)
- **Approved:** #1219 W2a at `622ed95` (review job ok; `lead` block off; `lead/` heads merge on green, A208); #1218 W2e-b at `b37db41` (review job ok; no login reads `read failed`; paging stops at `since`).
- **Filed:** W2c routing (P14), behind #1213. W2d is filed next run, behind W2c.
- **Queue:** W2b #1213 and W1c #1214 release when #1219 merges; both edit `tick.py`, so they run one at a time. Product work is blocked (PROMO chain, #1088 with the owner).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, W1b and W2e approved; #1205 held for the owner)
- **Approved:** #1210 W2e at `f6edff9` (review job ok; two Lows filed as W2e-b); #1212 W1b at `13dda44`, flags off. Its SR11 review was a subagent of this run, because no review-job review existed at pack time (A207).
- **#1205 (A206):** the 11:21Z answer is an agent post "on behalf of the owner", signed `gpt-reviewer`. Under 0034 §6.2 that is direction, not a gate answer. A204 stands. `needs/owner` is back on, and the owner confirms in one line on github.com. FLAKE-4b is queued behind #1205.
- **Filed:** W2b (behind #1207), W1c (an `Owner question:` in the issue body counts; found reviewing #1212; behind #1207), W2e-b (behind #1208), FLAKE-4b (behind #1205). W2c and W2d are filed next run, once W2b has a number.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, V3-17, W1a, S-B and FLAKE-4 approved)
- **Approved:** #1194 V3-17 at `1a92783` (snapshot keys carried; a failed scan holds starts); #1200 W1a at `6a2736f` (seen by dispatch time); #1203 FLAKE-4 fact row at `5b33f61`.
- **#1198 S-B approved at `1b71002` (A205)**, under the owner's 10:32Z authorization. It is a draft on a session branch, so the owner or a cloud session merges it.
- **A204:** the Windows soak failure is a late null-sink wake, not engine work. The definition is unchanged; the owner question is filed.
- **Queue:** filed W2a (behind W1b) and W2e (ready). W2b–W2d drafts are in `docs/context/planner/v3/04_W2_TASKS.md`, to be filed next run with real `depends:`. Asked for a cloud run for the workflow `model` input (P15).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, V3-13 and V3-16 approved)
- **Approved:** #1187 V3-13 at `31c6a60` (same-batch hold and the A202 re-read, `main` call site tested; the extra scope is what this lab ruled); #1188 V3-16 at `dfff251` (UTC start with fractional seconds; archive lists only checkpoints before the boundary).
- **#1194 V3-17: sent back.** `make_config` does not carry `verdict_stuck_minutes` or `claim_grace_minutes`, which `snapshot.py` on main (#1192) indexes. `_read` re-raises the `KeyError`, so the worker loop dies. **A203:** keep exit 0 → `ok` before auth and limit.
- **#1200 W1a: sent back.** `seen_run` compares against `last_run_at`, which is written when a run ends, so an entry posted during a run is never woken. Compare against a dispatch time that Tick keeps.
- **Queue:** not filled. W2 needs S-B (#1198, an owner PR, red) and W1; product work stays paused by the owner.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, V3 fix rounds)
- **Approved (each fix list met; applied only once `lab/verdict` is green at that head):** #1189 V3-18 at `05b1377` (earliest Lead sighting decides handover; `--pilot` one-line error); #1191 V3-14 at `1752ed9` (failed dispatch on a `status/ready` task is listed); #1192 V3-15 at `8d3f78f` (ready timelines read; live fixer beats stuck verdict; failed `prs`/`runs` are unknown and skipped by `differences`).
- **#1187 V3-13: sent back again.** The round-1 fixer finished but its commit was denied (`no_commit`), so the head is still `49592d7`. **A202:** the re-read before a Lead approval expects this batch's own label changes on that PR; any other change, a new head or a new file list refuses.
- **#1188 V3-16, #1194 V3-17:** fix round 1 is still pending or running; no new decision.
- **Queue:** not filled; product work stays paused by the owner. #1196 and #1197 are queued.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, V3 tasks unblocked)
- **#1169–#1179 (V3-01, V3-10…V3-19):** blocked by `depends: #1168`, a merged PR that Tick reads as "closed, no reason". Set each block to `depends: none`, as the plan has it (`03_LIBRARY_TASKS.md:62`), and removed `needs/lead`. The eleven `paths` sets don't overlap, so Tick can release them together, in order 250–260 (A201).
- **Rule (A201):** a task's `depends:` names issues, never PRs.
- **Queue:** 11 tasks. Nothing else filed: product work stays paused by the owner.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, CHK-1 approved)
- **#1167 CHK-1 (#1158): approved at `5894fbc`.** Adds only `plan-0032` at `2026-12-02T05:08:18Z`, the committer time of WR-9 `e6adca7` (#1148); a new test pins the names, the last entry and time order. The independent review was ok. High, Medium, Low: none. The earlier sign-off on the PR came from the owner's account; this run records the approval through the job so Tick can merge.
- **Queue:** not filled. The eleven V3 tasks (#1169–#1179) release when #1168 merges; product work stays paused by the owner.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, WR-15b approved)
- **#1165 WR-15b (#1157): approved at `e8ab79a`.** `codex_slots` reads `slots: N` from the #857 line (the format `codex_worker.py` writes) and counts a missing field as 1. `count_dispatchable` lets ready `runner: local` tasks fill only the free slots. The offline skip, the SR16 path test and `runner: any` are unchanged. The edit to `test_runner_local_counts_only_with_codex` follows from the intended change and adds an assertion, so it is not a loosening. The independent review was ok. High, Medium: none. Low: none beyond the review's notes.
- **Queue:** not filled further, for the same reasons as the run below (owner's product pause; Workflow v3 PRs #1162 and #1163 pending). CHK-1 (#1158) starts once WR-15b merges and its paths are free.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, WR-11 approved)
- **#1155 WR-11 (#1065): approved at `8f2268a`.** The fix round applies A200 (`can_approve_pull_request_reviews` `true`; AUTOMATION step 5 leaves the switch on) and both Lows; the independent review was ok. Low, not blocking: Doctor maps `run_checks` lines to pass/fail by their text; a wording change in `doctor_settings` would change the exit code. Doctor against the live API is unverified: the owner runs it once with an admin read token.
- **Queue:** not filled further. WR-15b and CHK-1 release when #1065 merges; product work stays paused by the owner; the Workflow v3 PRs (#1162, #1163) may replace the remaining Stage 2 row (generated state cells), so it waits for them.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `starved`, WR-11 sent back, A200, three Stage 2 rows)
- **#1155 WR-11 (#1065): changes requested** at `6f68fba`. Medium: `doctor_expect.can_approve_pull_request_reviews` defaulted to `false`, but 0032 §7 item 2 keeps that switch on while `facts.yml` opens its PR with `github.token`; the new AUTOMATION text would have told the owner to turn it off. **A200:** `true` until 0032 §4(e) lands. Lows: unused `settings_fails`, a long docstring line. The rest (UNKNOWN on 401/403, FAIL on mismatch or malformed) is accepted; the independent review was ok.
- **Filed (queue starved; product work paused by the owner):** WR-15b (A188 follow-up) and CHK-1 (`plan-0032` checkpoint), both after #1065 (shared `tools/lab` paths); RUL-1 (RULINGS split, docs only, ready now).
- **Held:** promotions (#975 on) behind the owner's product pause; #929 HOLD; #1088 with the owner.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, #1151 and WR-10 approved, M4 items 1–3, A199)
- **#1151 facts (M4 capture at `8703885`): approved** at `56d2017`. Pure addition; the internal counts add up (285 = 19 A50 edits × 15). Lows: the summary on #1036 was not in the pack, so the match was checked only against A198's quoted values (span 9.98 ms, `freshModules` `[]`); a tail dip of −109 dB in the bracket is reported, and A83 sets no cap on dip.
- **M4 / A199:** items 1–3 met; "Known limit A2" rewritten in [M4](milestones/M4.md) (the KNOWN_ISSUES file is archived). Item 4 (the owner's Pi listening) is open.
- **#1153 WR-10 (#1064): approved** at `c469827`. The fix is right for the state the task describes. Medium (carried): the cause of the #855 incident is not confirmed; check that both checkpoint meters show on the board after the first tick on main. If they don't, file a new task with a ledger extract.
- **Held:** promotions (#975 on) behind the owner's product pause; #929 HOLD; #1088 with the owner (queue filing).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, WR-9 and PROMO Random approved, A198)
- **#1148 WR-9 (#1063): approved** at `72f7b8f`. The fix round does exactly the three requested items (`EVENT_ID_CAP = 256`, the 1,000-event test, the wrapped line). Lows carried: two lines with the same `<run>:<role>` fold once (by the task's ID scheme).
- **#1114 PROMO Random (#844): approved** at `6ceafc1`. The head is a clean merge of `main` `8703885`; hosted stock cards and Lab CI green, so A192 held (no GUTTR difference after isolation). The S0 fixture change is a pure insertion of `essentials.random`. Both source pins `7074652e` and `d443a88b` verified byte-identical in the handoffs.
- **#1036 / A198:** reading rules for the `8703885` capture (`setData` `ok:true` is the restart record; A83 post-bracket reading carries from A191, no engine/host change between). M4 items 1–3 are recorded from #1151's merged facts; `needs/architect` moves to #1151.
- **Held:** further promotions (#975 on) behind the owner's product pause; #929 HOLD; #1088 with the owner.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, WR-9 sent back, Random unblocked)
- **#1148 WR-9 (#1063): changes requested** at `b583d99`. Medium: `week["event_ids"]` grows without a limit inside the board-body state (65536-character cap; about 450 to 700 IDs a week). Fix: keep only the newest 256 IDs, and add a test for the cap. Low: one long line in `codex_worker.py`. The rest of the logic is accepted (two independent reviews: ok).
- **#1114 PROMO Random:** STOCK-ISO is on main (`8703885`). `reset_attempts` on #844, then a `Merge main:` branch update (no model job). Approval follows once stock cards and Lab CI are green at the new head. A192 still applies.
- **#1036 M4 capture:** run 46801403254 at `8703885` includes CN-6. The artifact host is blocked for builders, so this goes back to `needs/owner` (allow the host, or start a cloud run).
- **Queue:** 2 ready. Nothing can be filed from an automated run (#1088).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (cloud, second pre-Fable technical run)
- **A197, wirescape-test #98:** A195 is validated by trusted deterministic checks (labelled manifest, two helper runs, integrity before and after the model, trusted settings planter); seal git output is suppressed. The #103 corrections go to a GPT builder; the qualifying review is a separate Claude session on the final head.
- **#1036:** `continuity.yml` `head_capture` dispatched on `main` `8703885` (run 46801403254). A Sonnet cloud session records the facts; acceptance stays with the Architect.
- **#1114:** STOCK-ISO #1146 merged. Direction on #1114: `reset_attempts`, merge `main`, approve on green stock cards at the new head.
- **Held:** #929 HOLD; product pause; #95 `agent/paused`; v3 reconciliation (#1142) is the next run.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, STOCK-ISO and WR-7 approved)
- **#1146 STOCK-ISO (#1130): approved** at `09930d5`. One browser context per card; spec only; hosted stock cards green at the head; negative proof in the handoff. Lows: redundant first timeout, unindented `try` (cosmetic).
- **#1145 WR-7 (#1061): approved** at `ad8ca81`. A196 applied (stock-card gate optional, globs equal to the workflow's paths); unknown paths fall back to Lab CI time. Low: two extra GETs per PR per snapshot.
- **#1114 PROMO Random:** still held under A192 at `3738944`; the fixer instruction (merge `main` after STOCK-ISO, stock cards green, nothing else) is on the PR. Its verdict turns red once WR-7 merges; that is expected.
- **Queue:** unchanged; WR-9/10/11 start once WR-7 frees `tools/lab/**`. Nothing fileable from an automated run (#1088).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, WR-6 approved, STOCK-ISO released)
- **#1140 WR-6: approved** at `f84b82d`. The A194 Medium is fixed (clock: pending run, else `head_pushed_at`, else `pending_seen`). Lows: error-text conflict match (accepted); committer date as push time (the A194 overturn case, watch).
- **#1130 STOCK-ISO:** owner answered `any`; switched to `runner: any`, `must_pass` now a spec listing a job can run; hosted stock cards at the exact head and the negative proof stay the merge conditions (A192 row noted).
- **#1114 PROMO Random:** still held under A192 at `3738944`; `needs/owner` removed.
- **Queue:** 5 tasks against `queue_low` 18; nothing fileable from an automated run (#1088 waits for a planning pass).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (cloud, final pre-Fable preparation for #929)
- **A195, wirescape-test #98:** writable-path policy for the agent job (scratch writable; config, binary, runner and `PATH` protected; mid-run settings inert). V4 authorized at the final #103 head. #103 merges on five conditions; V5 is one supervised task after the merge. Codex is correcting #103.
- **A196, #1061 WR-7:** the stock-card gate is in scope (task body amended). #1114 stays held under A192.
- **#1125 split:** its two evidence-capture workflows move to this PR (comment now points to S1c #1122). The role-doc changes are not adopted. They are input on [#1142](https://github.com/kalharbi11/wirescape-lab/issues/1142). #1125 is closed as superseded.
- **#1133 cleared:** its A192 row and 2026-12-01 entry are carried here byte for byte. #1133 is closed as superseded.
- **#1142:** draft holder for the final workflow v3 and agent-docs package. #929 stays the working thread until the entry criteria are met.
- **Held:** the #929 proposal (HOLD), the product pause, #95 `agent/paused`, #1036 behind this PR's merge.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, WR-6 and Random)
- **#1140 WR-6: changes requested** at `e74aab8`. The branch-conflict and snapshot-order parts are right. The new `stuck` rule escalates only a run that is still going and drops the case it was written for: a pending verdict with no run in progress (a required workflow that never started). A194: fall back to `head_pushed_at`, then `pending_seen`.
- **#1114 PROMO Random:** still held under A192 at `3738944`, with `needs/owner` (the answer on #1130). Nothing changed.
- **Queue:** 5 tasks against `queue_low` 18; nothing fileable from an automated run (#1088 waits for a planning pass).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, WR-3a and Random)
- **#1138 WR-3a approved** at `756722e`. A builder wrote it within its paths; `Reviewed 756722e: ok`; Lab CI green. The legacy `seen` list now migrates before `fold_ledger` runs, so the order no longer matters. No findings.
- **#1114 PROMO Random:** still held under A192 at `3738944`. It now also carries `needs/owner`, because it waits on the owner's one-line answer on #1130 (wait for Codex, or let a Claude builder take STOCK-ISO).

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-02 (automated, reason `batch`, WR-5 and Random)
- **#1136 WR-5 approved** at `093af8d`. A builder wrote it within its paths; `Reviewed 093af8d: ok`; Lab CI green; Tick tests pass at the head. The builder's label-time window and the prefix format are recorded as A193.
- **#1114 PROMO Random:** still held under A192 at `3738944`. #1130 STOCK-ISO waits for Codex (offline) or the owner's answer on #1130. Nothing new to rule.

Signed: claude-architect, 2026-12-02

## Architect run — 2026-12-01 (automated, reason `batch`, WR-3 and Random again)
- **#1132 WR-3:** the Codex lead's `Approved for merge 3002705` stands (A187: a builder wrote it, within its task). I read the non-test hunks and found no High or Medium issue. I removed `needs/architect` so Tick can merge it. Low follow-up filed as WR-3a: the legacy `seen` migration can be skipped once `fold_ledger` creates `architect_hist`.
- **#1114 PROMO Random:** still held under A192 at `3738944`. #1130 (runner local) waits for Codex, which is offline. The owner is asked on #1130 whether to wait for Codex or let a Claude builder take it (`runner: any`).
- Once WR-3 merges, a key the Architect has seen twice escalates itself to `needs/owner` 6 h later. Expect that on #1114 if #1130 is still open.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `batch`, WR-4 and Random)
- **#1128 WR-4 approved** at `59a8b15`. The Codex-authored correction has `Reviewed 59a8b15: ok`, which came after the cloud approval, so the approval is restated at the same head. Tick tests pass.
- **#1114 PROMO Random: held under A192** until #1130 STOCK-ISO merges (runner local, Codex offline). After that: merge `main`, stock cards green at the new head, and a fresh approval.
- **Still held:** `--render` is missing from the PROMO blocks' `matrix.py` must_pass line (#975 and later).

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (cloud, pre-Fable preparation for #929)
- **#1128 WR-4 approved** at `59a8b15` (Codex-authored correction; 306 tests rerun; lab/verdict green). Low: live timeline shapes still to be watched on the first Tick board.
- **A192, #1114 Random stock cards:** the GUTTR z-index 57→58 is a page-global counter in the sequential capture, not a panel change. The fix goes in the spec only, as task #1130 (codex-lead, runner: local); #1114 waits for it. No field is ignored.
- **Workshop:** #101 (LFO LR-8 tail) reviewed and merged `6ad42dd`, #97 closed. #102 (LOOP re-block) merged `d443a88` after T0/T1 green at `dd10bfb`; #100 closed. Seven WR tasks and #1130 are ready, and no lab builder is live or stale (22:25 ET). The #98 security bar and the hosted validation steps V1–V5 are on wirescape-test#98; #95 stays `agent/paused`.
- **Held:** the #929 proposal (owner HOLD); product queue and promotions (owner pause); #1125 (owner merge); #1036 capture behind #1125.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `batch`, WR splits second round)
- **#1116 WR-9a, #1117 WR-11a, #1118 WR-7a approved** at `7173f40`, `805b72f`, `429f83e`. Each fix matches the last request, and each has `Reviewed <sha7>: ok`. WR-7a now settles from the Lab CI run's `created_at` instead of the commit date. The window stays 180 s (A178).
- **#1128 WR-4: changes requested.** `review_state` only recognises `Reviewed <sha7>: changes requested`. The review job writes `Changes requested:` (REVIEW.md), so a real request never suppresses the merge prompt.
- **#1114 PROMO Random: changes requested.** `Studio stock cards` is red on `3738944` and nobody has read the cause. A new module's card is allowed (A136), so the red needs its log read. Also: fill in the PR block at the new SHA.
- **#1122 S1c: block fixed.** It had `effort: low`. Also `Engine::p_` is private by class default, so `#define private public` cannot reach it. Builders now use the explicit-instantiation accessor and drop the macro (`Impl`'s members are already public).
- **PR #1123 superseded.** It conflicted, and its rulings reused A188/A189, which main had already given to #1110 and #1116. Its facts, M4, proposal 0033 and TASKS rows are carried here, renumbered **A190** (headless UI guide) and **A191** (M4 capture at `15661d4`). #1121, #1122, #1127 and the CN-6 commit cite A191 as "A189". The next run closes #1123 once this docs PR merges. #1124 depends on it, so it is not closed now.
- **Held:** the PROMO task blocks' `matrix.py --module <m>` lacks `--render` (the tool requires it). Fix this when #975 and the later blocks are next edited.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (cloud, owner: #1036, #1088, Claude role docs)
- **#1036 → A191** (filed as "A189"). `continuity.yml` `head_capture` at `15661d4` (= main `982d9a6`, workflow-only diff; run 46740680644). Gaps 1 and 4 closed (voice-count held note 3/3 identical; A50 285/285; A83 row in caps); `setTransport` 15/15. The three `setData` rows were **refused** (`invalid`, payload shape): CN-6 #1121. Gap 2 ruled: reply-based `restarted`. M4 not accepted yet.
- **#1088 (option (a)).** Q-OBc row 5 measured (8 gestures, 0 clicks; local Windows run). M7: `offline-facts` at main (run 46740983793), Linux x64 pack committed; M7-A3 #1124 filed. S1: S1b merged `f1e6468`; the probe does not compile at main → S1c #1122. #939 item 3 → contract 0033 (A190; filed as "A188") for the headless session.
- **Role docs** (control-path PR `claude/architect-cloud-2026-12-01b`, independent review then the owner's merge): ARCHITECT (lead work only while Codex is offline; cloud-run mechanics), BUILDER (deps cache A181, SR21 slices), REVIEWER and REVIEW (A187 routing), CLAUDE.md; plus the `head_capture` and plan-order workflow steps.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `batch`, the WR splits)
- **#1110 WR-15 approved** at `5006dfc`. The review raised two points, both ruled in A188: the `queue` wake stays inside the daily gate, and local rows count while Codex is online. A Low follow-up, WR-15b, goes in TASKS "Not filed yet".
- **#1115 WR-14b approved** at `b4fa80c` (`Reviewed b4fa80c: ok`; a two-line flip).
- **#1116 WR-9a: changes requested.** Under A189 a `tokens` object keeps its shape, so manual/Codex usage is no longer lost.
- **#1117 WR-11a: changes requested.** A null or list protection response crashed, and non-string contexts passed.
- **#1118 WR-7a: changes requested.** A timestamp with no offset raised `TypeError`, and a partial path map skipped the settle delay.
- **#1036, #1088 → `needs/owner`.** Both need a cloud `architect:run` that only the owner can start. Codex's `Review prep:` comments come from the owner's account and re-woke the Architect as "Owner answered".
- **`queue_exhausted` set.** Nothing in the written plan can be filed from an automated run. A cloud or planner run that files rows clears it.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `waited`, WR-14 and the slots)
- **#1095 WR-14 agreed.** Codex reviewed it (`Reviewed ec9c90d: ok`, one Low) and approved `ec9c90d` on a green verdict. That approval is valid: Claude wrote the code (A187). I read the `tick.py` and `config.json` hunks. The role is off (`review_enabled: false`), and the run title `review …` is classified correctly. `needs/architect` is removed, so Tick merges.
- **WR-14b filed** (order 308, depends #1084): turn on `review_enabled`. #1083 landed the workflow role and `docs/roles/REVIEW.md`, so #1098 closes.
- **#844 `reset_attempts`.** A181's trusted deps step landed in #1083 (`fb409a3`), so #1080 closes. The promotion chain runs as one lane.
- **#1088 → `needs/owner`.** The plan still holds no disjoint product rows that an automated run can file. The Codex lead agrees. The owner's one-line choice is still (a), (b) or (c).

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `starved`, desktop runner race)
- **#1095 WR-14 and #1104 SC6c (`UNRELATED:`) → A186.** Both heads (`tools/lab/`-only, `apps/studio/`-only) failed `apps/desktop/tests/scripting-runner.spec.cjs` with `ENOENT` on the stub's args file. From source: `scripting-runner.ts:88` sets `running` at spawn; the stub writes the file after it starts; the test reads at `running`. Two fact rows; no rerun or waiver. FLAKE-3 filed (test polls for the files, test only). Both PRs held under `needs/lead` until FLAKE-3 merges; the next run sends each to merge `main`.
- **Starved:** the eight ready WR tasks share `tools/lab/**` with PR #1095 and stay blocked until it merges; FLAKE-3 is disjoint. #1088 still waits on the owner.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `waited`, WR-14)
- **#1095 WR-14 (`UNRELATED:`, fix rounds used up) → A185.** The asked switch (`review_enabled`, off, with a test) is in at `318089d`. The red is a first linux-arm64 `abi2_sidecar_protocol_tests` event on a `tools/lab/`-only head: fact row, no rerun. `reset_attempts` #1084, then request_changes: the fixer merges `main` only; approval waits for a fully green new head.
- **Queue:** 17 ready + queued; nothing fileable from an automated run (TASKS "More disjoint product rows"); #1088 still waits on the owner.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `starved`, WR-14 and C-2b)
- **#1095 WR-14 → fixer (request_changes).** The code is sound, but merging it would make Tick dispatch `agent-architect.yml` with role `review`, which the workflow's `role` choice (`architect`, `reviewer`) refuses, and `docs/roles/REVIEW.md` does not exist. Fix: a `review_enabled` config switch, off, with a test. Cloud-run issue filed for the workflow role, REVIEW.md and switching it on.
- **#1094 C-2b (`UNRELATED:`) → A183.** Third Windows `abi2_sidecar_audio_recovery_tests` event, on an `apps/studio/`-only head with FLAKE-1's diagnostics; fact row; fixer round 2 merges `main` only. FLAKE-2 filed.
- **C-2b builder's question → A184.** 0025 §4.4 amended: untouched generic-default rows with no cable are free. C-2b merges under the old rule; SC6c filed (`review: design`).
- **Starved:** every ready WR task shares `tools/lab/**` with PR #1095; FLAKE-2 (host test) is disjoint and can start now. #1088 still waits on the owner.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `batch`, WR-2, SNAP-1, C-2b)
- **#1092 WR-2 approved** at `a698048` (Lab CI green, `tools/lab/**` only). A trusted `Released: reset` newer than the last fixer dispatch gives the open PR one fresh round 1 on its head, once. Lows: one extra timeline read per tracked PR per Tick; the reset also lifts a `needs/lead` set for another reason on that path.
- **#1089 SNAP-1 approved** at `e1f9ecd`. Lows: dead `STUCK_NEXT`; Codex presence and timeline reading copy `tick.py` (fold when the board moves onto the snapshot, 0032 Stage 2); push time is the committer date; `fetch()` untested live.
- **#1043 C-2b → A182.** Both attempts stopped correctly: only App holds the module id, `doc.ui`, history and module creation. SR7 grants `App.ts` for a three-item seam (written in the body); attempts reset.
- **Queue:** 18 ready + queued with #1043 back to ready = `queue_low`; nothing filed. #1088 still waits on the owner.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `queue`, #1088 and WR-1)
- **#1069 WR-1 approved** at `0c4593c` (lab suite green; `tools/lab/**`-only head). A failed dispatch of any kind restores the state and labels it assumed; a canceled claim does not count as an attempt. Lows: a dispatch accepted by GitHub but reported as an error is retried (WR-8 limits it); a failed release comment leaves the task to claim expiry.
- **#1088 (8 slots):** the written plan holds no further product rows an automated run can file; every remaining row waits on P3, on network or a dispatch, on Windows, or is parked (TASKS "Not filed yet"). The owner is asked on #1088: (a) a cloud `architect:run` for the network items plus the next batch, (b) a `planner: run`, or (c) wait. TASKS refreshed (C-1a/C-1b merged; #1043–#1045, #1084–#1087; #844 after PR #1083 + `reset_attempts`).
- **WR-15 filed** (order 355): Tick also wakes the Architect, reason `queue`, when fewer than `slots` tasks run or could start now.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `starved`)
- **#1036 (M4 capture):** owner said yes. CN-5 merged (`cc41995`); recorded in M4.md. An automated run cannot dispatch `continuity.yml`, so #1036 goes back to `needs/owner`: start a cloud `architect:run` for it.
- **#844 (PROMO Random):** two attempts blocked on the same offline `wire-describe` rebuild (no nlohmann_json). A181: the trusted inputs step stages `build/deps-cache` via `tools/cloud/git_deps.py`; cloud-run issue filed. #844 stays blocked; P2–P5b (#975, #976, #1040–#1042) wait behind it.
- **Starved:** the 8 ready WR tasks all share `tools/lab/**` with WR-1 #1055 (PR #1069, awaiting a green head per A180). Queue 18 (8 ready + 10 queued) = `queue_low`; nothing filed. The next unfiled rows are `.github/**` (cloud run) or wait for Stage 1.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `batch`, J3 and WR-8 approvals)
- **#1051 M8-2 J3 approved** at `baf377f` (Lab CI, golden same-runner gate, M1 paired, instruction count, SDK drop-in, Cortex-M7 advisory green). GUTTR's 768 KiB FFT tables move to prepare scratch (permanent block 4,583,680 → 3,815,680 B at 44.1/48 kHz); `module_cpu_probe` lends scratch around `prepare` as `engine/build.cpp` does, outside the watched region (A177). Low 1: the GUTTR test rig lends 16-byte-aligned scratch against a declared 64 (the module needs 8). Low 2: the benchmark aligns by hand instead of using the declared alignment. LR-6 closes with the merge.
- **#1071 WR-8:** the cloud run's approval at `1e273da` came from the owner's account; re-issued as an action at the same head, no new review.
- **Queue:** 22 (14 queued + 8 ready), above `queue_low`; nothing filed.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (cloud, owner `architect:run`, WR review and lead items)
- **#1071 WR-8 approved** at `1e273da` (Lab CI green). Build publishing now requires the live trusted claim to match the run's attempt (from the server-side run title) and the prepared branch. Low 2: the tier pattern is a second copy of the tier names; fixers still have no claim to check (the issue's Open point).
- **#1070 WR-12 (lead) → A179.** Three links that `test_doc_links.py` checks broke in protected files. SR7 grants link targets in `README.md` and `docs/context/planner/02_PLANNER_RUNS.md`; `KNOWN_BROKEN` refused. The retargets were pushed as `ed38fe8` (the fixer had pushed nothing).
- **#1069 WR-1 (lead, `UNRELATED:`) → A180.** The Windows `abi2_sidecar_audio_recovery_tests` silent failure is the second event (fact row), so A150's overturn condition is met. `Merge main:` for a green new head; task FLAKE-1 #1072 on the test.
- **Queue:** 23 (15 queued + 8 ready), above `queue_low`; only #1072 filed.

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (cloud, owner `fable:run`, workflow revision)
- **Plan:** [0032](../../proposals/0032-workflow-revision.md). Stage 1 is filed as tasks; section 6 (roles, who merges control paths, the laptop worker) waits for the owner. Facts: [`dispatch-and-ci-2026-12-01`](../../facts/workflow/dispatch-and-ci-2026-12-01.md).
- **#1009:** split from #1038 as PR #1053 (2 files). Codex `Reviewed 3c90a64: ok`, CI green. The owner merges; that releases #972, #844, #1047 and the promotion chain. #1038 is parked; its lead ruling is not adopted.
- **A178 (pacing):** PR #1054. `tools/lab/**` leaves the product CI except `block.py`, `paths_check.py`, `config.json`; the lab suite runs in `foundation`; 8 builders. Codex `Reviewed fa15547: ok` after four rounds. The owner merges.
- **#1051 (lead):** both fix rounds were spent before A177's path grant, and a reset does not reach an open PR. Rounds cleared, branch updated; the next fixer works from #997's body.
- **Queue:** WR-1 to WR-13 filed (#1055 to #1067): Tick recovery and re-wake, board review states, verdict, publish claim check, ledger ids, doctor settings, the document archive.
- **This file:** cut to the newest ten entries. Older ones are in [`docs/archive/CURRENT-2026-11.md`](../archive/CURRENT-2026-11.md).

Signed: claude-architect, 2026-12-01

## Architect run — 2026-12-01 (automated, reason `starved`, J3 path grant)
- **#1051 / #997 M8-2 J3 (lead, out-of-path stop) → A177.** The fixer's cause holds: `engine/tests/module_cpu_probe.cpp:157-162` calls `prepare` with no scratch, so GUTTR's correct refusal fails MB2 isolation and M1 paired (Lab CI and golden same-runner gate green). SR7 grants the probe file; the fix lends scratch as `engine/build.cpp:82-102` does, outside the watched region. Attempts reset. The open uninitialised-scratch question is settled: `pulses.build` writes every scratch value before reading it.
- **Queue:** 13; nothing fileable (Not-filed table unchanged: #1038/#1009, cloud runs, P3, C-1b or the owner).

Signed: claude-architect, 2026-12-01

## Architect run — 2026-11-30 (automated, reason `starved`, J5 approved)
- **#1032 M8-1b J5 approved** at `296e82b` (Lab CI, golden same-runner gate, instruction count, SDK drop-in green; Cortex-M7 advisory red is #1025's). Seven readouts declared and written every 4th block from state only; audio path and `panel.json` untouched. S0 fixture is the A175 pure insertion (69720 → 70407 bytes) with its provenance bullet, confirmed by the S0 snapshot test in Lab CI. Low 2: `readout_phase` is not cleared in `reset()` (refresh phase only, no sound); the handoff's tap headroom (19 of 256 in the largest stock patch with GUTTR) is computed from `plan()` rules, not measured by the engine. Merging J5 releases M8-2 J3 #997.
- **Queue:** 14 (13 after the merge, + #997 ready); nothing fileable, as in the previous run (every Not-filed row waits on #1038/#1009, a cloud run, P3, C-1b or the owner).

Signed: claude-architect, 2026-11-30

## Architect run — 2026-11-30 (automated, reason `batch`)
- **#1046 (CN-5) approved at `a4e5015`.** Four rows (`setData` Groove `pattern`, OSC In `routes`, CC to CV `mapping`; `setTransport bpm` 121), each gated on hello `data_slots`/`transport` with a recorded skip; existing rows, metrics and windows unchanged. Low: the Groove payload sets `length_2` 32 where the v2 adapter gives the unused track 2 its own length; the capture shows whether the engine accepts each payload. Next: the capture cloud run (#1036, owner).
- **#1009 → `needs/owner`.** Cause found by the owner's cloud run; fix in #1038 (control path, owner merges). When it lands, close #1009; that releases #972, #844, #1047 and the first trusted-input build verifies it.
- **#1048 closed (stale).** Q-OBc row 5's trace was designed in A164 and merged in #989 (CSV fixture, CTest `ob_c_echo_gesture_tests`). Only its eight click counts in `facts/tests/ob_c_row5_echo_gestures.md` are left; they need a CI log (network). TASKS row updated.
- **Queue:** 14, nothing fileable; every Not-filed row waits on #1038/#1009, a cloud run, P3, C-1b or the owner.

Signed: claude-architect, 2026-11-30

## Architect run — 2026-11-30 (automated, reason `starved`, W6 A-1)
- **No waiting items.** J4 #1029 and S-5 #1033 merged; J5 PR #1032 is with its fixer (round 2); #1011 stays `needs/owner`.
- **W6 A-1 (M4 acceptance) read, A176: not accepted.** Met on numbers: E4b 282/282 unaffected comparisons identical, latency probe, buffer smaller 15/15 and larger within A83. Not shown: voice-count held-note silence 0 (only row 12.479 ms, before E5v); data-edit subject `restarted` (not testable); `setData`/`setTransport` rows not measured; every row predates M8-1b/M8-2. Written in M4.md Acceptance.
- **Filed:** CN-5 (order 448, `merge: architect`): `setData` per data user and `setTransport bpm` rows in `bench/continuity` (no metric or load change). **Owner question filed:** an Architect cloud run dispatches `continuity.yml` at main after CN-5 and records the capture; then gap (2) is ruled and items 1–3 recorded.
- **Queue:** still starved; every other Not-filed row waits on #1009, a cloud run, P3, C-1b or the owner. A-2 (M7) and A-3 (OB1) next for a run with room.

Signed: claude-architect, 2026-11-30

## Architect run — 2026-11-30 (automated, reason `starved`, J4 approved)
- **#1029 M8-1b J4 approved** at `04abdae` (Lab CI, golden, SDK drop-in green; Cortex-M7 advisory is #1025's). The fixture is exactly A175 (190-byte pure insertion, sha256 `f54c7691…0a74`) with its provenance bullet. Low 2: the e2e gate check depends on null-audio timing (a flake becomes a fact row and a task under SR5); the step readout shows `step + 1` even while the sequencer is stopped (documented).
- **#994 J5:** the A175 grant of the two S0 files is recorded on the issue. This run couldn't rewrite the block, so if the path check stops a builder there, the next run adds the files and runs `reset_attempts`.
- **#1011:** `needs/lead` removed again; it stays `needs/owner`.
- **Queue starved:** nothing new can be filed (Not filed table unchanged). J4's merge releases #994 and S-5 #1007.

Signed: claude-architect, 2026-11-30

## Architect run — 2026-11-30 (automated, reason `starved`, J4 fixture)
- **#1029 M8-1b J4 sent back** (fix round 2). The red `abi2_sidecar_snapshot_tests` is the contracted catalogue change. A175 grants `s0_catalogue.ndjson` and `S0_PROVENANCE.md` to #993 under SR7, and the fixer gets the exact 190-byte insertion and the new sha256. The rest of the diff was read and holds: readouts are written once per block, sound and state are untouched, and the end-to-end test checks the 30 Hz cap.
- **#994 J5 (GUTTR)** will hit the same tripwire. Its paths need the two S0 files before release (A175); the next run that can edit #994 adds them.
- **#1011:** `needs/lead` removed again; it stays `needs/owner`.
- **Queue starved:** nothing new can be filed (the Not filed table is unchanged).

Signed: claude-architect, 2026-11-30

## Architect run — 2026-11-30 (automated, reason `starved`, J2)
- **#1027 M8-2 J2 approved** at `04fb84c` (Lab CI with `abi2_staged_tests`, golden, SDK drop-in green). Matches 0031 §4: request read before `prepare`, cap 64 MiB, alignment power of two ≤4096 raised to 32, scope-guard free on every path, off `Instance::allocations`. Low 3: "freed" checks bite only under ASan; the local `ws2_config` still holds the freed pointer at the second `memory_requirements` call (null it on a later touch); tests in `staged_tests.cpp`, not `sdk_tests.cpp` (that target does not link the engine; accepted). The J1 Low "clear the config scratch pointer" is therefore still open, harmless.
- **#1011:** `needs/lead` removed again; stays `needs/owner`.
- **Queue starved:** 11 open, 8 live; nothing new can be filed (Not filed table unchanged). Every remaining row waits on #1009 (trusted inputs), #1025 or another Architect cloud run, or the owner.

Signed: claude-architect, 2026-11-30

## Architect run — 2026-11-30 (automated, reason `batch`, J1 and J3b)
- **#1016 M8-2 J1 approved** at `cc42f23` (Lab CI, golden, SDK drop-in green). Round 2 fixed the Medium: `legacy_config_size`/`legacy_memory_size`, field-wise `memory()` writes, `copy_config` (no read past an old-size config), canary tests through the descriptor. Low 3: `Instance::config` keeps the scratch pointer after `prepare` (never read; clear it in J2 if convenient); a module's `memory_requirements` must set `struct_size` for its scratch to count (J3 GUTTR notes it); `-Wextra` field-initializer warnings in old test lines. The Cortex-M7 advisory still fails on this head; its local unit tests pass and no ARM compile is possible here, so it stays unattributed: cloud-run issue filed to read the log (a diff-caused SDK error overturns this approval into a fix task).
- **#1023 M8-1b J3b approved** at `ab95039` (green incl. PV1 drift). `readout_table_ok` matches `engine/build.cpp` `readout_table` rule for rule. Low 2: the two copies are kept in step by comment only; invalid UTF-8 in a catalogue string makes `dump()` throw in `hello` (pre-existing, all strings).
- **#1011:** `needs/lead` removed again; it stays `needs/owner` (owner closes it by hand).
- **Queue:** 13 open; nothing new can be filed (Not filed table unchanged).

Signed: claude-architect, 2026-11-30

## 2026-12-03 — owner-started GPT Lead technical recovery

SR5: no test reruns or gate waivers. Updated #1345, #1352, #1354 and #1363 with current main; #1356 landed during this session. Fresh must-pass logs still have empty trust variables (fact: `facts/tests/stock-card-footer-2026-12-03.md`); integration cannot read variable settings (403). #1365 repairs tall stock-card screenshots capturing the live status bar; full local catalogue passes. #1041's task command now builds and supplies the required matrix renderer. Remaining OSC advisory enqueue drops retain their failed verdicts.

Signed: gpt-lead, 2026-12-03
