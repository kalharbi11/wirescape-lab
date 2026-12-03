<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Owner Board — contract `owner-board/v1` (RB)

Design and reasons: [proposals/0035](../../proposals/0035-owner-board.md) (A228). This file is what RB tasks
build against. A change to a field's meaning is a version bump, decided by the Architect.

## 1. Rules every RB task keeps
- Code in `tools/report/`, tests in `tools/report/tests/`, run by `python -m unittest discover -s tools/report/tests -b`.
  It imports `tools/lab` modules read-only; it never edits `tools/lab/tick.py` or `tools/lab/config.json`.
- The report never feeds dispatch. Tick never reads the Owner Board issue or the `owner/*` labels.
- Each task names exact files in `paths` (no globs); one module file belongs to one lane.
- **Unknown is `null`, never `0` or `false`.** A failed source sets its `sources[].ok` to `false` and the
  section to `stale` or `partial`; it never empties a section silently.
- Public repo (owner Q9): device aliases only. Never write credentials, tokens, IP addresses, host names,
  user names or personal information into records, fixtures or output.
- Tests are offline: GitHub responses come from recorded fixtures under `tools/report/tests/fixtures/`.

## 2. Top level
```json
{
  "schema_version": "owner-board/v1",
  "snapshot_id": "<generated_at>-<repo_sha7>",
  "generated_at": "<UTC ISO-8601>",
  "repo_sha": "<lab main sha the report was built from>",
  "last_tick": "<lab-state last_tick or null>",
  "sources": [{"id": "lab-state|snapshot|merges|builds|...", "fresh_at": "<ISO or null>", "ok": true, "error": null}],
  "sections": {"<name>": {"status": "ok|partial|stale|not_implemented", "fresh_at": "<ISO or null>", "items": []}}
}
```
**Sections and sources (A231).** A section depends on a source when its name equals the source `id` or its
optional `sources` list names it. A `stale` section, or one tied to a failed source, carries `null`, never `0`.

Section names: `owner_actions`, `development`, `merges`, `milestones`, `builds`, `owner_tests`,
`local_requests`, `modules`, `workflow`, `usage`, `decisions`, `resources`. A section with no code yet is
`not_implemented` and is not rendered in the Markdown view.

**IDs** are repo-qualified: `lab#1241`. The repo map in `tools/report/config.json` names the others
(`test` = `kalharbi11/wirescape-test`, `headless` = `kalharbi11/wirescape-headless`); deployment 1 is lab only.
State between runs is only the last published JSON (the merge cursor lives in it); a cold start rebuilds 30 days.

## 3. Sections (first fields; tasks may add optional fields)
| Section | Item fields | Source | Task |
|---|---|---|---|
| `owner_actions` | `id`, `title`, `url`, `type` (`decision`, `testing`, `approval`, `setup`, `deferred`, `unknown`), `urgent` (`true` or `null`), `since`, `conflict` (list of label pairs or `[]`) | `needs/owner`, `owner-decides`, `owner-reviews`, `owner/*` labels; v3 owner entries (empty while `surfaces` is off) | RB-3 |
| `merges` | `id`, `title`, `summary`, `merged_at`, `merge_sha`, `category` (`product`, `docs`, `evidence`, `workflow`; A231: `workflow` = `.github/**`, `.claude/**`, `tools/lab/**`, `tools/report/**`, `docs/roles/**`, `docs/workflow/**`, the three entry files; `evidence` = `facts/**`, `bench/**`; `docs` = other `docs/**`, `proposals/**`, other top-level `*.md`; `product` = the rest; the first class present in the order product, workflow, evidence, docs; unreadable list `null`), `url` | GitHub `merged_at` and merge sha only; `**Summary:**` handoff line, else the title | RB-2a, RB-2b |
| `development` | counts by status, active PRs with head and verdict, stalled items with their age | `lab-state` on #855 and `snapshot.summarize` | RB-4a |
| `workflow` | Tick freshness, failed dispatches, CI failures on `main`, items waiting by label | same | RB-4a |
| `usage` | the meters `lab-state` publishes (week, checkpoints, `v3` after activation), each figure or `null` | `lab-state` | RB-4b |
| `resources` | links: owner test plan, INSTALL, latest CI runs, build preparation (section 5) | fixed list plus CI | RB-4b |
| `builds` | per device alias: `candidate`, `device_tested`, `owner_confirmed` (each a sha or `null`), `relay` flag, conflicts | `Testing build: <alias> <sha|tag>` lines (section 5) | RB-7 |
| `milestones`, `modules`, `decisions`, `owner_tests`, `local_requests` | later (RB-9, RB-10, Stage 6) | | `not_implemented` |

## 4. Tasks
Lanes run in parallel after RB-1. Merge class `lead` unless shown. Size S ≤ 150 changed lines, M ≤ 300.
| RB | Content | Depends | Lane | Issue |
|---|---|---|---|---|
| RB-C | this file and 0035 | — | — | merged with the Architect docs PR of 2026-12-03 |
| RB-L | labels `owner/urgent`, `owner/setup`, `owner/deferred` | — | — | created 2026-12-03 |
| RB-0 | package skeleton, test import pattern, one Lab CI line (`.github/workflows/ci.yml`); `merge: architect`, owner merges; venue: cloud session | — | first | [#1282](https://github.com/kalharbi11/wirescape-lab/issues/1282), merged `8e730ca` (PR #1289) |
| RB-1 | `model.py`: schema, records, IDs, freshness and unknown rules; fixture | RB-0 | all | [#1283](https://github.com/kalharbi11/wirescape-lab/issues/1283), PR #1292 |
| RB-2a | lab merged-PR collector: incremental with overlap, dedup, cursor, the 1000-item cap | RB-1 | B | [#1284](https://github.com/kalharbi11/wirescape-lab/issues/1284) |
| RB-2b | category from paths, `Summary:` or title, cold start and reconcile | RB-2a | B | [#1293](https://github.com/kalharbi11/wirescape-lab/issues/1293) |
| RB-3 | owner attention | RB-1 | C | [#1285](https://github.com/kalharbi11/wirescape-lab/issues/1285) |
| RB-3b | Architect and Lead ops may set the Q8 labels (`tools/lab/architect_apply.py`; `merge: architect`) | W2o #1258 merged | control | later |
| RB-4a | `development` and `workflow` | RB-1 | A | [#1286](https://github.com/kalharbi11/wirescape-lab/issues/1286) |
| RB-4b | `usage` and `resources` | RB-4a | A | [#1294](https://github.com/kalharbi11/wirescape-lab/issues/1294) |
| RB-5a | `owner_board.py --json/--markdown`, contract test on a recorded live fixture | RB-2b, RB-3, RB-4b | join | later |
| RB-5b | publisher `tools/lab/report_publish.py`, `.github/workflows/agent-report.yml`, the issue; owner merges (deployment 1) | RB-5a | join | later |
| RB-7 | build records parser and per-device records | RB-1 | C | [#1287](https://github.com/kalharbi11/wirescape-lab/issues/1287) |
| RB-8 | update changelog: confirmed sha to candidate | RB-2b, RB-7 | B | later |
| RB-9a, RB-9b | `docs/workflow/registry.json` and drift checker; `milestones` | RB-1, #1163 merged | A | later |
| RB-10a, RB-10b | workshop and Headless sections | RB-2b | B | later |
| RB-6 | packs and role files read board sections (owner merges) | deployment 2, 7-day soak, W2o merged | control | later |
| RB-11 … RB-13 | local requests; build-candidate manifest; CI-built artifacts | Stage 6 | — | later |

Deployment: D1 (`owner_actions`, `development`, `merges`, `workflow`, `usage`, `resources`) ships with the RB-5b
merge; D2 adds `builds`, changelog, `milestones`, `modules`; D3 after Stage 6. A phase ships whole.
**Wrap-up (A228):** on the owner's explicit instruction before v3 activation, no new RB task is admitted.

## 5. Build preparation (owner Q10; for a CLI agent, e.g. Haiku)
Three levels, never merged into one: **candidate** (latest `main` commit whose "Lab CI" workflow run is green;
the required checks are `linux-x64`, `linux-arm64`, `windows-x64`), **device-tested** (the device's own build
and smoke script passed on it), **owner-confirmed** (the owner says it is installed and works). Lab CI alone
never makes a build device-ready.

**Find the candidate** (no device needed):
```sh
gh api "repos/kalharbi11/wirescape-lab/actions/workflows/ci.yml/runs?branch=main&status=success&per_page=1" --jq '.workflow_runs[0].head_sha'
```
**Prepare it on a device.** These run on the device itself; they open no audio or MIDI device. Launching with
audio and MIDI is the owner's step only. Source: [INSTALL](../INSTALL.md).
| Device alias | Check | Build at `<sha>` | Device-tested when | Notes |
|---|---|---|---|---|
| `pi5` (Raspberry Pi 5, 64-bit Pi OS) | `python3 tools/pi/preflight.py --check-only` | `git switch --detach <sha>` then `sh tools/pi/update-and-build.sh <sha>` (add `--jobs 1` if memory is short; 30–60 min first time) | `build_reports/pi-source-build/<sha>/summary.json` exists and `python3 tools/pi/app_smoke.py --report build_reports/pi-app-smoke` passes (needs the desktop session) | the tree must be clean; first-time `apt` and Node setup is a human step (INSTALL "Raspberry Pi 5") |
| `win-laptop` (Windows 10/11 x64, VS x64 Developer PowerShell) | `.\tools\windows\setup.ps1 -CheckOnly` prints `Preflight PASS` | `git switch --detach <sha>` then `.\tools\windows\setup.ps1 -Ref <full 40-character sha>` (10–20 min; `-NoAsio` if the ASIO step fails) | `build_reports\windows-setup\summary.txt` ends `status=windows-device-off-smoke-passed` | `-Ref` refuses a short sha, tag or branch; tool installs are a human step |
| any Linux dev box | `python3 tools/dev.py doctor` | `python3 tools/dev.py build --headless --config Release` (add the desktop build with `python3 tools/dev.py build --config Release`) | `python3 tools/dev.py test` passes | no device install target is documented for Linux x64 |

**Record it** as one comment line, on the build-records issue once RB-7 exists (until then, on the board #855):
`Testing build: <alias> <sha>` plus the report path. An agent's line carries its evidence link and counts as `relay`.
Gaps today: no CI-built device artifacts (RB-12, RB-13 after Stage 6); no agent route to a device.

Signed: claude-architect, 2026-12-03
