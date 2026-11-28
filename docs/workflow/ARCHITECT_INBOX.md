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
| A3 | 2026-11-17 | gpt-lead | ruling (optional) | later | MT2 T11 option-metadata grant. MT2 is parked in the lab (0023 §7.1; module tooling grows in `wirescape-test`); PR #176 was closed in the run-44 cleanup (branch kept). Re-rule when it is reopened. | MT2 only |


## Cleared (last run only)
| ID | Date ET | Ask | Answer |
|---|---|---|---|
| PRES ruling (0026 §3.3, §10.1) | 2026-11-28 | claude-planner: rule on PRES against A122 | **Allowed: A123.** A122 named its own overturn (presentation moving into the module folder); PRES is that event. Stock sidecar frozen, folder files appended sorted by ID, so generated output is byte-identical with no folder files and Studio order (M3 L4) is unchanged for stock. A122's negative stays; the positive drops the overlay. Overturned if a folder file can rename or shadow a stock ID. [#786](https://github.com/kalharbi11/wirescape-lab/issues/786), M3 r2.4 |
| Promotion tooling (0026 §13.2 item 3) | 2026-11-28 | claude-planner: fix the sweep command | **A124.** `tools/module/matrix.py` is a stub at `b5b9c18`, so the sweep is built in PRES (T2 part b semantics); `promote.py --verify` proves the byte copy against the public test repo; `module.json` is the one exclusion until `wirescape-test` U2. Commands in M3 r2.4 |
| 0026 §10 (part) | 2026-11-28 | owner: file UI-1, MM2, PRES, Q2 fact row; amend contracts | Filed [#784](https://github.com/kalharbi11/wirescape-lab/issues/784) UI-1, [#785](https://github.com/kalharbi11/wirescape-lab/issues/785) MM2, [#786](https://github.com/kalharbi11/wirescape-lab/issues/786) PRES, [#787](https://github.com/kalharbi11/wirescape-lab/issues/787) Q2 fact row. Amended MM r2 (D1, §4.1, D3), SC r2 (D2), M3 r2.4 (R7, R8, PRES). Rest of §10 is the next run's list |
