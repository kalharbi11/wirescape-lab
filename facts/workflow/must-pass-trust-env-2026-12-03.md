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
| #1356 merged as `8c55a64`: `ci.yml:97-98` now sets `OWNER_LOGIN: ${{ vars.OWNER_LOGIN }}` and `APP_SLUG: ${{ vars.AGENT_APP_SLUG }}`, with no fallback (unlike `agent-build.yml:113` and `agent-architect.yml:90`, which fall back to `steps.appid.outputs.app-slug`) | `.github/workflows/ci.yml` at `a5c9a07` |
| Reported, after #1356: must-pass still exits 2 with both values empty. #1363 head `70474bf` (contains `8c55a64`): run 47177236356, job 144506339052. #1354: run 47177345626, job 144506729060. So the repository-level Actions variables are not visible to Lab CI. | gpt-lead comment on #1363 and #1352, 2026-12-03 18:48Z; the Lead did not read the log |

Consequence: from `da5dab4` (W3d #1346) until #1356 merges, a task PR whose diff is correct still gets a red
must-pass. Such a PR needs a new head (branch update) after #1356 merges; a re-run of the same run does not
pick up the new `ci.yml`.
