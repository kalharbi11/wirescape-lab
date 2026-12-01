<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Tick cadence, CI cost and document sizes, 2026-12-01

Neutral measurements. Taken 2026-12-01 (ET) at `main` `1a389e2` from the owner's Windows laptop with
read-only `gh` calls and `git`, by three investigator sessions of an Architect cloud run. No number here is
an opinion; the plan that uses them is `proposals/0032-workflow-revision.md`.

## 1. Tick runs (`agent-tick.yml`)
Source: `gh run list --workflow agent-tick.yml --json event,createdAt,conclusion,status,databaseId`,
window 2026-11-29 06:00:49Z to 2026-12-01 10:22Z (52.35 h; the earliest the API returned), 1,429 runs.

| Event | Runs | Per hour | Success | Cancelled | Skipped | Failed |
|---|---|---|---|---|---|---|
| `issues` | 721 | 13.8 | 81 | 369 | 271 | 0 |
| `workflow_run` | 604 | 11.5 | 521 | 83 | 0 | 0 |
| `workflow_dispatch` | 100 | 1.9 | 96 | 3 | 0 | 1 |
| `schedule` | 4 | 0.08 | 4 | 0 | 0 | 0 |

- Schedule configured: 6 an hour (`agent-tick.yml` cron), about 314 in the window. Delivered: 4 (1.3%).
- External cron (the owner's service): first seen 2026-11-30 10:22Z at minutes :07, :22, :37, :52; 95 of the
  100 dispatches fall on those minutes.
- Gaps between successful Ticks (n = 702): median 2.0 min, p90 9.6, p99 15.8, max 351.6.
- Longest gaps: 2026-11-30 04:07Z to 09:59Z (352 min); 2026-11-29 15:28Z to 18:07Z (159 min);
  2026-11-29 06:20Z to 08:11Z (111 min). All before the external cron started.
- Since the external cron started: 356 successful Ticks, longest gap 15.0 min.
- After a cancelled run, the next successful Tick came after median 58 s, p90 207 s, max 689 s.
- The one failed run (46455238432): `update_branch` on PR 1011 returned HTTP 422 "merge conflict".
- Busiest five minutes: 49 runs. Busiest hour: 118 runs.

## 2. Watchdog runs (`agent-watchdog.yml`)
Same window: 3 runs (2 by schedule, 2026-11-30 10:31Z and 23:38Z; 1 manual). The schedule is hourly.

## 3. Lab CI by kind of change
Source: `gh run view <id> --json jobs`.

| PR | Paths changed | Lab CI run | Wall time | Jobs run |
|---|---|---|---|---|
| #1052 | `docs/workflow/**` | 46542122776 | 41 s | changed-scope 6 s, foundation 36 s |
| #1050 | `docs/workflow/**` | 46534164248 | 45 s | the same two |
| #953 | `facts/io/**` | 46337169921 | 44 s | the same two |
| #986 | `tools/lab/**` only | 46418128062 | 9 min 03 s | all; windows native 8 min 34 s |
| #983 | `tools/lab/**` and docs | 46416091602 | 9 min 04 s | all; windows native 8 min 39 s |

- Required status contexts on `main` (branch protection, read 2026-12-01): `desktop`, `foundation`,
  `linux-arm64`, `linux-x64`, `sanitizers`, `studio`, `windows-x64`. `strict` is false. `lab/verdict` is not
  in the list.
- No CI job ran `tools/lab/tests` at `1a389e2` (`ci.yml` discovers `tools/foundation/tests` only).
- The lab suite on the laptop (Windows, Python 3.12): 223 tests in 1.96 s, 1 error (`cp1252` cannot encode
  "→" printed by `tools/lab/safeio.py` `summary`); with `PYTHONUTF8=1`, 223 pass.

## 4. Commit to merge, docs and lab PRs
Source: commit time, `lab/verdict` status time (`gh api repos/.../commits/<sha>/statuses`) and merge time, UTC.

| PR | Kind | Commit | CI done | Verdict green | Merged | Commit to merge |
|---|---|---|---|---|---|---|
| #1052 | docs | 00:04:00 | 00:05:14 | 00:07:28 | 00:07:30 | 3 min 30 s |
| #1050 | docs | 23:09:59 | 23:11:13 | 23:18:15 | 23:18:17 | 8 min 18 s |
| #1049 | docs | 22:25:33 | about 22:27 | 22:29:10 | 22:29:13 | 3 min 40 s |
| #1037 | docs | 21:51:44 | about 21:53 | 21:56:08 | 21:56:12 | 4 min 28 s |
| #953 | facts | 01:49:14 | 01:50:25 | 01:52:49 | 01:52:51 | 3 min 37 s |
| #986 | `tools/lab` | 12:22:44 | 12:32:15 | 12:32:41 | 12:36:51 | 14 min 07 s |
| #983 | `tools/lab`, docs | 12:10:34 | 12:19:44 | 12:20:19 | 12:20:22 | 9 min 48 s |

`verdict_settle_seconds` was 180, measured from the head commit's committer date (`tick.py` `load_snapshot`).

## 5. Document sizes
Source: `git ls-files` and file sizes at `1a389e2`.

| File or chain | Bytes |
|---|---|
| `docs/workflow/CURRENT.md` (939 lines, 64 run entries, 260 commits, 145 in the last 7 days) | 135,992 |
| `docs/workflow/RULINGS.md` (139 rows) | 42,111 |
| `docs/workflow/TASKS.md` (200 lines) | 27,888 |
| `CLAUDE.md` with `AGENTS.md` (loaded by every Claude session) | 11,238 |
| Builder start chain (`CLAUDE.md`, `AGENTS.md`, `BUILDER.md`) | 14,822 |
| Architect start chain (`CLAUDE.md`, `AGENTS.md`, `ARCHITECT.md`) | 15,893 |
| Codex lead start chain (`CODEX.md`, `AGENTS.md`, `LEAD.md`; with STANDING) | 13,415; 27,016 |
| Chain from `README.md:10` (`CODEX_LEAD`, `BUILDERS`, `ROADMAP`, `CURRENT`, `STANDING`) | about 178,000 |

## 6. One stuck item
PR #1051 carried `needs/lead`, `fix-round/1` and `fix-round/2` from 2026-12-01 00:18Z until 2026-12-01T10:53:26Z.
State key `1051:3b1cc76…:needs/lead` was in `architect.seen` on the board for the whole period.

## Not measured
Codex token use per run. The subscription meters during this run. Whether a skipped Tick run displaces a
pending one in the concurrency group (91 of the 455 cancelled runs were directly followed by a skipped run).
