<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Codex and GPT in this lab

> **Effective at Workflow v3 Stage 3; until then the previous version in `main` applies.**

**Codex is switched off (owner, 2026-12-01).** It is prepared, not used: no worker, no dispatch, no
standing lead duty. Codex being available is not authorisation to use it. The owner switches it on by
asking. Until then ignore `lead-ready` and [#857](https://github.com/kalharbi11/wirescape-lab/issues/857).

When the owner starts a Codex or GPT session:
- Read [AGENTS.md](AGENTS.md), then the file of the role the owner names. Roles are the same for every
  provider. This file adds no authority except the upload authorisation at its end.
- Sign `codex-<role>` in the Codex CLI and `gpt-<role>` in a ChatGPT session: `codex-lead`,
  `gpt-builder`, `gpt-monitor-review`. `gpt-lead` on older comments, and from the old worker until it is rebuilt, means `codex-lead`.
- The Codex CLI works only on the owner's laptop. Its read-only sandbox may refuse shell commands
  there; then the material goes into the prompt.
- A ChatGPT session has no worker and no trigger of its own. Take only independent, nonurgent work that
  your runtime can really execute. If you cannot run a `must pass` command, say so under "Not
  verified" and report `partial`, not `done`.
- **Presence (only when the owner has enabled the Codex worker):** rewrite the first line of #857
  every 5 minutes: `last_seen: <ISO time with offset>   state: idle | building #N | lead | cooldown until <ISO time>   slots: 1`.
  Write `state: offline` when you stop. A line older than 15 minutes means offline. If Codex shows limit
  text, write `state: cooldown until <time>` and stop.

## GitHub uploads

The owner gave this to the Codex and GPT delivery lead. This file does not extend it to another provider.


Standing repository-owner authorization (2026-11-24, including all future lead chats) grants
the delivery lead permission to add, upload, attach, and share Wirescape Lab repository and
task files of any type in `kalharbi11/wirescape-lab`, its GitHub releases, PRs, issues and Actions
artifacts. It explicitly covers raw audio, FLAC listening pairs, archives and binary evidence.
The lead may publish eligible files without asking the owner again. Verify repository, intended
destination, source pins and hashes. Follow repository rules for secrets, personal data, file
placement and committing audio.
