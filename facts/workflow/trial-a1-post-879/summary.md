# Workflow run data

## Per task

| task | title | tier | merge | attempts | fix rounds | tokens | output tokens | CLI est. $ (not used) | merged |
|---|---|---|---|---|---|---|---|---|---|
| #860 | A1-01: PROMO-h: promotions stop editing three bench tests; S | standard | lead | 3 | 0 | 396054 | 4351 | 0.20 | 2026-11-29T10:23:03Z |
| #861 | A1-02: Drop-in order check: exact folder-ID equality and a d | light | lead | 3 | 0 | 422514 | 10015 | 0.02 | 2026-11-29T09:21:51Z |
| #862 | A1-03: X2: CPU probe plays a held note and a chord for instr | standard | lead | 3 | 2 | 1185457 | 12413 | 0.73 | 2026-11-29T19:44:37Z |
| #863 | A1-04: W-2: `dev.py accept` reads the task block | standard | lead | 2 | 0 | 487195 | 8691 | 0.29 | 2026-11-29T10:31:08Z |
| #864 | A1-05: W-4: Tick scenario tests: every task life converges a | standard | architect | 2 | 0 | 654774 | 18756 | 0.49 | 2026-11-29T10:40:45Z |
| #865 | A1-06: P1-h-osc: allocation and lock watch on the OSC worker | standard | architect | 2 | 1 | 1149651 | 11352 | 0.48 | 2026-11-29T11:52:55Z |
| #866 | A1-08: T-SHARED (Pi half): minimum-version checks, per-versi | standard | lead | 2 | 0 | 525842 | 11404 | 0.31 | 2026-11-29T10:50:09Z |
| #867 | A1-09: Q-OBc step 1: inventory of the five OB-c device-free  | standard | lead | 2 | 0 | 298698 | 3923 | 0.18 | 2026-11-29T09:30:28Z |
| #868 | A1-10: RL: "Reload engine" action in Studio and desktop | standard | lead | 2 | 1 | 1330782 | 11044 | 0.53 | 2026-11-29T10:58:55Z |
| #869 | A1-11: W-6: Codex worker for the owner's laptop | heavy | architect | 2 | 1 | 1674506 | 53214 | 2.49 | 2026-11-29T11:18:27Z |
| #870 | A1-07: M3 contract: PROMO-n row no longer lists the three be | light | lead | 2 | 0 | 177049 | 1892 | 0.08 | no |
| #871 | A1-R: Trial A1 report | standard | lead | 1 | 0 | 1431153 | 29541 | 0.74 | 2026-11-29T20:02:47Z |
| #872 | P-01: Device runbook P5: build the GUTTR benchmark from modu | standard | lead | 1 | 1 | 2294659 | 14735 | 0.66 | 2026-11-29T21:27:10Z |
| #890 | G-1: Groove STOP double press in the module (second press wi | standard | lead | 1 | 1 | 1010619 | 13727 | 0.47 | 2026-11-29T13:46:59Z |
| #891 | G-2: Studio Groove Play/Stop acts on press, armed blink, too | standard | lead | 1 | 0 | 1352210 | 9763 | 0.46 | 2026-11-29T14:30:06Z |
| #896 | Q-OBc-3: basics-04 gate steps as a device-free CTest (OB-c r | standard | lead | 1 | 0 | 478591 | 9970 | 0.31 | 2026-11-29T12:18:01Z |
| #897 | Q-OBc-4: scene-07 click events after panic as a device-free  | standard | lead | 1 | 0 | 1096468 | 17195 | 0.51 | 2026-11-29T20:49:24Z |
| #901 | Q-OBc-1: panic drone gap as a device-free CTest (OB-c row 1) | heavy | lead | 1 | 2 | 2211511 | 21631 | 1.68 | 2026-11-29T22:34:19Z |
| #902 | Q-OBc-2: buffer-size change as a device-free CTest and fact  | standard | lead | 1 | 0 | 861027 | 9244 | 0.34 | 2026-11-29T14:14:18Z |
| #903 | G-3: mapped Groove STOP test: MIDI CC, MIDI note and OSC pre | standard | lead | 1 | 0 | 2359545 | 20642 | 0.80 | 2026-11-29T15:05:56Z |
| #904 | W-8: Tick adds needs/lead once per UNRELATED: comment, not o | standard | architect | 1 | 0 | 294332 | 4061 | 0.19 | 2026-11-29T13:56:34Z |
| #908 | RL-2: Studio "Restart engine" moves next to the engine statu | standard | lead | 1 | 0 | 503363 | 6957 | 0.25 | 2026-11-29T12:43:45Z |

## Per role

| role | jobs | tokens | CLI est. $ (not used) |
|---|---|---|---|
| architect | 8 | 6986810 | 6.08 |
| builder | 23 | 19415335 | 9.96 |
| fixer | 9 | 2780665 | 2.22 |
| reviewer | 1 | 363490 | 0.45 |

## Per model

| model | tokens | CLI est. $ (not used) |
|---|---|---|
| claude-haiku-5-5 | 527716 | 0.03 |
| claude-opus-5-5 | 11470571 | 11.00 |
| claude-sonnet-5-5 | 17548013 | 7.68 |

## Totals

| jobs | tokens | input | output | cache_write | cache_read | CLI est. $ (not used) |
|---|---|---|---|---|---|---|
| 41 | 29546300 | 14794 | 385587 | 1739864 | 27406055 | 18.72 |

Averages per merged PR (21): 1,048,521 tokens (CLI cost estimate $0.58, not used; task jobs only; Architect runs are not attributed to a task).

Largest peak context: 114298 (architect #None, 2026-11-29T09:44:48Z).

## Jobs that hit a limit

| time | role | issue | kind | resets at | text |
|---|---|---|---|---|---|

## Architect and reviewer runs

| time | role | reason | turns | tokens | CLI est. $ (not used) |
|---|---|---|---|---|---|
| 2026-11-29T09:44:48Z | architect | batch | 26 | 2083631 | 1.61 |
| 2026-11-29T10:34:16Z | reviewer | waited | 9 | 363490 | 0.45 |
| 2026-11-29T10:50:40Z | architect | batch | 30 | 1986625 | 1.35 |
| 2026-11-29T11:22:42Z | architect | starved | 12 | 553695 | 0.60 |
| 2026-11-29T12:28:07Z | architect | batch | 19 | 942287 | 0.81 |
| 2026-11-29T12:54:26Z | architect | starved | 8 | 273208 | 0.39 |
| 2026-11-29T20:06:11Z | architect | batch | 12 | 519166 | 0.53 |
| 2026-11-29T21:30:15Z | architect | starved | 10 | 428024 | 0.48 |
| 2026-11-29T23:01:20Z | architect | starved | 6 | 200174 | 0.31 |
