<!-- SPDX-License-Identifier: GPL-3.0-only -->
> **Archived 2026-12-01.** Historical record. Not instructions; nothing here binds an agent.
# ARCHITECT_INBOX — everything that needs the Claude Architect

**Since 2026-11-28 ([0027](../../../proposals/0027-automatic-workflow.md)) the queue is a label, not this file.**
To reach the Architect, put `needs/architect` on the issue or PR. Tick starts the run; nobody applies a
wake label by hand. The board ([#855](https://github.com/kalharbi11/wirescape-lab/issues/855)) lists
what waits. Design, UI and musical reviews use `needs/design-review` and go to the Claude reviewer.

This file keeps only **parked rows** (things that wait on something outside the lab) and the last
run's cleared rows. Rulings are indexed in [RULINGS](../../workflow/RULINGS.md); long questions stay in
[QUESTIONS](QUESTIONS.md).

## Open
| ID | Date ET | From | Kind | Urg | Ask (link) | Waits |
|---|---|---|---|---|---|---|
| A31 | 2026-11-23 | owner | blocker (Pi) | **postponed to OB1 candidate** (OB r2.6) | wirescape-pi hosted jobs cannot run until the private repo's Actions minutes return (2026-11-30), the runner is re-registered, and PI-1 [#369](https://github.com/kalharbi11/wirescape-lab/issues/369) (lab-side dispatch/publish, owner token `PI_BRIDGE_TOKEN`) lands. **Interim (run 44):** Pi evidence comes from owner-run `tools/owner_record.py` zips uploaded to [#590](https://github.com/kalharbi11/wirescape-lab/issues/590), plus hosted Linux arm64 CI. Keep this row Open until a `/pi-run` round-trip works. | Pi runs only (advisory, OB r2.4a) |

## Cleared (last run only)
| ID | Date | Ask | Answer |
|---|---|---|---|
| Q2-e #848 | 2026-11-28 | Claude contract review; path `osc_out_host.*`, xpass rows | **Approved `883498f`**, merged `e692853` (A141, [review](https://github.com/kalharbi11/wirescape-lab/pull/848#issuecomment-7245730121)) |
| Workflow | 2026-11-28 | Owner: review and adopt the final workflow proposal | **Adopted** as [0027](../../../proposals/0027-automatic-workflow.md) (A142, A143) |
