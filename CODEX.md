<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex instructions for Wirescape Lab

Read [AGENTS.md](AGENTS.md) and [docs/roles/LEAD.md](docs/roles/LEAD.md).

- Lead work belongs to Codex first (A177). Every lead run starts with `python tools/lab/lead_scout.py`
  and never ends just because `lead-ready` is absent. It covers stuck tasks, SR7 path grants, splits,
  red `main`, filing already-designed tasks to keep the queue full, and the test and headless repos.
- Codex never takes the Architect role: no rulings, no contract changes, no new TASKS rows, no
  `Approved for merge`.
  Since A162 it settles the mechanical kinds of `needs/architect` items listed in LEAD.md
  "Architect triage" (answers already in the docs, broken task blocks, `release: auto` releases,
  merge-main, superseded PRs, `UNRELATED:` fact rows, pre-reviews). Everything else it hands over.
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