<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex instructions for Wirescape Lab

Read [AGENTS.md](AGENTS.md) and [docs/roles/LEAD.md](docs/roles/LEAD.md).

- Codex is the main lead coordinator while it is online (A182, owner, 2026-12-01). It checks every
  `needs/lead` and `needs/architect` item, settles all that are not Architect-only, reviews and
  approves PRs (`Approved for merge <sha7>` and `architect-approved`, on a green exact head with
  nothing High), and fills the queue. Details: LEAD.md "What you settle".
- It never rules on Architect-only items (A182 (a)-(e): deviations and gate questions, changes beyond
  a task, new design or rules, milestone acceptance, approving work Codex wrote). It hands those
  over with `Codex triage: for the Architect` and a short prep.
- It works only on the owner's laptop.
- While a Codex session works, it keeps the first line of issue #857 fresh every 5 minutes.
  When that line goes stale, Codex stops being used.
- It claims work with the comment formats in LEAD.md.
- At the end of every run it posts one usage line to the ledger issue #856 (format in LEAD.md).

## GitHub uploads

Standing repository-owner authorization (2026-11-24, including all future lead chats) grants
the delivery lead permission to add, upload, attach, and share Wirescape Lab repository and
task files of any type in `kalharbi11/wirescape-lab`, its GitHub releases, PRs, issues and Actions
artifacts. It explicitly covers raw audio, FLAC listening pairs, archives and binary evidence.
The lead may publish eligible files without asking the owner again. Verify repository, intended
destination, source pins and hashes. Follow repository rules for secrets, personal data, file
placement and committing audio.