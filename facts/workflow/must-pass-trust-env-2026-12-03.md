<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Lab CI must-pass exits 2 on every task PR until `ci.yml` exports the trust settings, 2026-12-03

Neutral facts. Read at `main` `875dcbf` by an automated Lead run (2026-12-03).

| Fact | Source |
|---|---|
| The `Run the task's must_pass lines` step sets only `GH_TOKEN`, `REPO`, `PR`, `HEAD_REF` in `env:` | `.github/workflows/ci.yml:90-95` at `875dcbf` |
| `mustpass.py` returns 2 without running anything when `gh.trusted_logins()` is empty (`OWNER_LOGIN` / `APP_SLUG` unset) | `tools/lab/mustpass.py:118`, `tools/lab/gh.py:119` |
| `agent-build.yml` and `agent-architect.yml` set both values from `vars.OWNER_LOGIN` and `vars.AGENT_APP_SLUG` | `agent-build.yml:112-113`, `agent-architect.yml:89-90` |
| Observed: PR #1363 head `998e3d7`, Lab CI run 47139762278, must-pass step `exit code 2`, all other Lab CI jobs passed | CI digest on #1363 |
| The same head passes its only must_pass line locally: `python -m unittest discover -s tools/lab/tests -b` → 847 tests OK | Lead run 2026-12-03, clone at `998e3d7` |
| The fix is PR #1356 (exports both values and checks out the exact PR head); protected path, waits for the owner | board, 2026-12-03 |

Consequence: from `da5dab4` (W3d #1346) until #1356 merges, a task PR whose diff is correct still gets a red
must-pass. Such a PR needs a new head (branch update) after #1356 merges; a re-run of the same run does not
pick up the new `ci.yml`.
