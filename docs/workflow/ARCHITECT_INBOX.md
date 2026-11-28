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
| A31 | 2026-11-23 | owner | blocker (Pi) | **postponed to OB1 candidate** (OB r2.6) | wirescape-pi hosted jobs cannot run until the private repo's Actions minutes return (2026-11-30), the runner is re-registered, and PI-1 [#369](https://github.com/kalharbi11/wirescape-lab/issues/369) (lab-side dispatch/publish, owner token `PI_BRIDGE_TOKEN`) lands. **Interim (run 44):** Pi evidence comes from owner-run `tools/owner_record.py` zips uploaded to [#590](https://github.com/kalharbi11/wirescape-lab/issues/590), plus hosted Linux arm64 CI. Keep this row Open until a `/pi-run` round-trip works. | Pi runs only (advisory, OB r2.4a) |


## Cleared (last run only)
| ID | Date ET | Ask | Answer |
|---|---|---|---|
| PRES #812 | 2026-11-28 | Claude contract review + stock-ID override question | **Approved `b626359`, merged `bd95437`** ([review](https://github.com/kalharbi11/wirescape-lab/pull/812#issuecomment-7242489555)). A125: a promotion may migrate a stock ID into its folder; A126: sweep green needs ≥1 pass, 0 fail |
| UI-1 #808 CI file | 2026-11-28 | confirm lead ruling | **Confirmed** ([comment](https://github.com/kalharbi11/wirescape-lab/pull/808#issuecomment-7242517596)). Base-vs-base noise on `dark/osc.in` found on #815 → UI-1b [#817](https://github.com/kalharbi11/wirescape-lab/issues/817); A129 meanwhile |
| TR3 #814 | 2026-11-28 | decision 8 Groove half; owner-reviews screenshots | **Merged `00c8d8a`.** A127: Groove half split to TR3b [#818](https://github.com/kalharbi11/wirescape-lab/issues/818); A128: Result names the Playwright test + run, no image upload needed; filler DR-art [#819](https://github.com/kalharbi11/wirescape-lab/issues/819) |
