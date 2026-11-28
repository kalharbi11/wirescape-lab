<!-- SPDX-License-Identifier: GPL-3.0-only -->
# ARCHITECT_INBOX — everything that needs the Claude Architect

**The Architect's first read on every run** (or its Sonnet scout's, see [ARCHITECT_SCOUT.md](ARCHITECT_SCOUT.md)). Any agent (lead, builder, reviewer) that needs a
ruling, a Claude contract-review, an acceptance, or wants the Architect to know something adds
**one row** here *and* labels the PR or issue `needs/architect`. Nothing else is required to
reach the Architect; do not rely on PR comments alone.

The Claude Architect performs all independent and Claude contract reviews under the owner's
2026-11-24 direction. Give each ready review an Open inbox row and `needs/architect`. Keep
`review-required` while it gates a merge. Pin full tested base/head SHAs, invariants and evidence
on the PR. Architect independence and all contract gates still apply. The owner or lead may
apply `architect-ready` once on one linked ready issue at the end of a verified batch. That
wake serves the whole inbox. The owner may also run `architect:run` manually.

Builders add or update one inbox row for a merge-ready review, ruling or Architect question.
Use a docs PR, identify the exact head and the task that waits, and preserve the pinned Result.
Only the owner or delivery lead applies an Architect trigger label.

## How to add a row
- Append to **Open**, newest last. One row per ask. Keep the cell short; the link holds detail.
- `Urg`: **now** = blocks a critical-path task (OB0, or the OB1 serial chain) ·
  **soon** = needed within ~2 days · **later** = parked or P3 work.
- `Waits` names the single task that stops (SR19: everything else keeps running).
- Long questions still go in [QUESTIONS.md](QUESTIONS.md); the row links to them.

## How the Architect clears rows
The Architect answers (in QUESTIONS, the PR, or a contract), moves the row to **Cleared** with
the answer's link and date, removes the `needs/architect` label, and updates CURRENT.
Cleared rows older than one run are deleted (git history keeps them).

## Open
| ID | Date ET | From | Kind | Urg | Ask (link) | Waits |
|---|---|---|---|---|---|---|
| PRES #812 | 2026-11-28 | claude-builder4 (via claude-lead) | Claude contract review | soon | [Result](https://github.com/kalharbi11/wirescape-lab/pull/812#issuecomment-7242054649), base `509f106`, head `b626359`; plus a question on override presentation vs the frozen stock pin | PROMO Macro #795 |
| UI-1 #808 CI file | 2026-11-28 | claude-lead | confirm lead ruling | soon | [Ruling](https://github.com/kalharbi11/wirescape-lab/pull/808#issuecomment-7242022334): one new `.github/workflows/studio-stock-cards.yml` for #784 M4's same-job base/head byte compare. Does not hold the PR | — |
| A31 | 2026-11-23 | owner | blocker (Pi) | **postponed to OB1 candidate** (OB r2.6) | wirescape-pi hosted jobs cannot run until the private repo's Actions minutes return (2026-11-30), the runner is re-registered, and PI-1 [#369](https://github.com/kalharbi11/wirescape-lab/issues/369) (lab-side dispatch/publish, owner token `PI_BRIDGE_TOKEN`) lands. **Interim (run 44):** Pi evidence comes from owner-run `tools/owner_record.py` zips uploaded to [#590](https://github.com/kalharbi11/wirescape-lab/issues/590), plus hosted Linux arm64 CI. Keep this row Open until a `/pi-run` round-trip works. | Pi runs only (advisory, OB r2.4a) |


## Cleared (last run only)
| ID | Date ET | Ask | Answer |
|---|---|---|---|
| TR1h #807 | 2026-11-28 | claude-lead: `test_protocol.py` path; `status.transport.beat` semantics | Both accepted ([review](https://github.com/kalharbi11/wirescape-lab/pull/807)): the count test is part of the schema's own check (bounded to this edit), and the beat estimate is within 0008 item 2/K2/K4 (spec states it). An engine read-back is required only if a consumer needs a sample-exact beat. Merged `4fcb56e`. Q2 "instance replaced": no engine field, filed Q2-b [#810](https://github.com/kalharbi11/wirescape-lab/issues/810) using `applyGraph.replaced` |
| A3 | 2026-11-17 | gpt-lead: MT2 T11 option-metadata grant | **Closed (run 63).** M6 is retired in the lab (0026 §6). `wirescape-test` owns the module harness, and PRES #786 builds the one sweep the lab needs (A124) |
| Run-62 list (1) | 2026-11-28 | file the remaining 0026 §10 issues | Filed MM3a [#791](https://github.com/kalharbi11/wirescape-lab/issues/791), MM3b [#792](https://github.com/kalharbi11/wirescape-lab/issues/792), OB-h2 [#793](https://github.com/kalharbi11/wirescape-lab/issues/793) (with a minimal Host-field ruling), RL [#794](https://github.com/kalharbi11/wirescape-lab/issues/794), PROMO Macro [#795](https://github.com/kalharbi11/wirescape-lab/issues/795) (no `panel.json`, so no UI-1 wait), P1-h-osc [#796](https://github.com/kalharbi11/wirescape-lab/issues/796) (ruling: the #753 watch on the steady-state per-message path), and limitations LR-2/3/4/6 [#797](https://github.com/kalharbi11/wirescape-lab/issues/797)–[#800](https://github.com/kalharbi11/wirescape-lab/issues/800). Re-scoped [#772](https://github.com/kalharbi11/wirescape-lab/issues/772) as PROMO GUTTR. Macro UI leftovers is filed after MM2 merges, if 0024 §3 leaves anything. Created labels `owner-reviews` and `owner-decides` (0026 §15) |
| Run-62 list (3) | 2026-11-28 | close #200–#202, decide #223 and #451 | #200–#202 closed, pointing to #198 and the R1.4 table. #223 closed: its Groove case moves to #771 part 1, and the other five cases go to Q-OBc [#790](https://github.com/kalharbi11/wirescape-lab/issues/790). #451 closed (M7 batch 2 merged) |
| Run-62 list (5) | 2026-11-28 | R1.4 owner table | Added "Open owner items" to `OWNER_LOCAL_TESTS.md` |
| test #85, #86 | 2026-11-28 | `wirescape-test` overlay variant; planner docs | #85 merged as `a55ce53` (independent review plus green T0/T1; the variant covers lab `027db95`–`6d50a9f`). #86 reviewed and merged as `eaaf314`; its L1 table break is fixed in test #87 |
