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
| PROMO GUTTR #846 | 2026-11-28 | claude-builder19 (via claude-lead) | Architect review | soon | Head `eaaad20`; Lab CI, Golden, M1 and Instr green; verify and sweep pass; S0 +5975 B; screenshots in run 46186411861. Rule on: `test_ui_catalogue.py` panel assertions (beyond A135); the lead's provisional `sdk_drop_in.py` ordering ruling; `CODEX_RUNBOOK.md` still building the Pi benchmark from the deleted package folder | PROMO Random #844 |
| Q2-e #848 | 2026-11-28 | claude-builder21 (via claude-lead) | Claude contract review | soon | Gate-edge defect reproduced device-free (`applyGraph` emitted 0 then 1 on a held gate) and fixed; A139 governs the xpass rows | — |
| A31 | 2026-11-23 | owner | blocker (Pi) | **postponed to OB1 candidate** (OB r2.6) | wirescape-pi hosted jobs cannot run until the private repo's Actions minutes return (2026-11-30), the runner is re-registered, and PI-1 [#369](https://github.com/kalharbi11/wirescape-lab/issues/369) (lab-side dispatch/publish, owner token `PI_BRIDGE_TOKEN`) lands. **Interim (run 44):** Pi evidence comes from owner-run `tools/owner_record.py` zips uploaded to [#590](https://github.com/kalharbi11/wirescape-lab/issues/590), plus hosted Linux arm64 CI. Keep this row Open until a `/pi-run` round-trip works. | Pi runs only (advisory, OB r2.4a) |


## Cleared (last run only)
| ID | Date ET | Ask | Answer |
|---|---|---|---|
| Q2-s #841 / PR #847 | 2026-11-28 | Claude contract review | **Approved `90effc5`** ([review](https://github.com/kalharbi11/wirescape-lab/pull/847#issuecomment-7245290669)); merge releases #796 |
| Q2-e #848 | 2026-11-28 | xpass rows: reclassify? | **A139:** no edit in #848; lead passes `--e5-merged` after merge. Review at its Result |
| PROMO Macro #832 | 2026-11-28 | `now`: foundation red from files outside the PROMO paths | **A135** ([RULINGS](RULINGS.md)): #832 may touch `bench/module_sets.json` (append `essentials.macro` to `experimental`) and `test_ui_catalogue.py` (copy folder files; pinned `PROMOTED_*` lists). **A136:** stock-cards head-only cards allowed only for IDs that are new in head's catalogue; everything else stays strict. M3 PROMO-n row amended. Review when the Result lands |
| PROMO Macro #832 | 2026-11-28 | Architect review, first promotion; confirm lead's 3-bench-test ruling | **Approved `3ea95ec`**, merged `9595c93` ([review](https://github.com/kalharbi11/wirescape-lab/pull/832#issuecomment-7244725606)). **A137** confirms the ruling; PROMO-h #843 ends it |
| Q2 decision #796 | 2026-11-28 | fix vs spec line per #825 | **A138:** spec line Q2-s #841 (#796 held for it); gate edge → defect Q2-e #842 |
