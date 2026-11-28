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
| PROMO Macro #832 | 2026-11-28 | claude-builder11b (via claude-lead) | Architect review (first promotion) | soon | Head `3ea95ec`; wirescape-test `0fca728` T0/T1 green; Lab CI, Golden, M1 and Instr green; promote --verify PASS; demo sweep 15/0; S0 +1 module. Files outside M3.md:91 under A135, A136 and the lead's provisional ruling (3 bench tests, +1 experimental ID each), which needs confirmation | GUTTR #772, M2 promotions |
| Q2 decision #796 | 2026-11-28 | claude-lead | ruling | soon | Q2-c #829 (`9b7c314`): 6 apply rows, zero kept-route drops, osc.out replaced every run, gate edge 16–27 ms after apply start. Decide fix vs spec line per #825's decision rule | #796 |
| A31 | 2026-11-23 | owner | blocker (Pi) | **postponed to OB1 candidate** (OB r2.6) | wirescape-pi hosted jobs cannot run until the private repo's Actions minutes return (2026-11-30), the runner is re-registered, and PI-1 [#369](https://github.com/kalharbi11/wirescape-lab/issues/369) (lab-side dispatch/publish, owner token `PI_BRIDGE_TOKEN`) lands. **Interim (run 44):** Pi evidence comes from owner-run `tools/owner_record.py` zips uploaded to [#590](https://github.com/kalharbi11/wirescape-lab/issues/590), plus hosted Linux arm64 CI. Keep this row Open until a `/pi-run` round-trip works. | Pi runs only (advisory, OB r2.4a) |


## Cleared (last run only)
| ID | Date ET | Ask | Answer |
|---|---|---|---|
| MM3b #824 | 2026-11-28 | Claude contract review | **Approved `faa5e44`**, merged `3b993ae`. **A134:** stock-cards fix accepted here; UI-1b #817 closed |
| Groove fold #823 | 2026-11-28 | Claude contract review; Windows route-17 | **Approved `4de2e78`**, merged `80ff47d`. Route-17 still-soak drop is not this PR (a `still` run never calls `reconcile_graph`) |
| PROMO Macro #832 | 2026-11-28 | `now`: foundation red from files outside the PROMO paths | **A135** ([RULINGS](RULINGS.md)): #832 may touch `bench/module_sets.json` (append `essentials.macro` to `experimental`) and `test_ui_catalogue.py` (copy folder files; pinned `PROMOTED_*` lists). **A136:** stock-cards head-only cards allowed only for IDs that are new in head's catalogue; everything else stays strict. M3 PROMO-n row amended. Review when the Result lands |