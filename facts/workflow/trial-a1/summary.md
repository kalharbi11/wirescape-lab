# Workflow run data

## Per task

| task | title | tier | merge | attempts | fix rounds | tokens | output tokens | CLI est. $ (not used) | merged |
|---|---|---|---|---|---|---|---|---|---|
| #860 | A1-01: PROMO-h: promotions stop editing three bench tests; S | standard | lead | 3 | 0 | 1047852 | 14127 | 0.83 | 2026-11-29T10:23:03Z |
| #861 | A1-02: Drop-in order check: exact folder-ID equality and a d | light | lead | 3 | 0 | 695644 | 19380 | 0.09 | 2026-11-29T09:21:51Z |
| #862 | A1-03: X2: CPU probe plays a held note and a chord for instr | standard | lead | 3 | 2 | 1934102 | 22432 | 1.21 | 2026-11-29T19:44:37Z |
| #863 | A1-04: W-2: `dev.py accept` reads the task block | standard | lead | 2 | 0 | 875150 | 20941 | 0.63 | 2026-11-29T10:31:08Z |
| #864 | A1-05: W-4: Tick scenario tests: every task life converges a | standard | architect | 2 | 0 | 1734929 | 80369 | 1.66 | 2026-11-29T10:40:45Z |
| #865 | A1-06: P1-h-osc: allocation and lock watch on the OSC worker | standard | architect | 2 | 1 | 1316511 | 13626 | 0.67 | 2026-11-29T11:52:55Z |
| #866 | A1-08: T-SHARED (Pi half): minimum-version checks, per-versi | standard | lead | 2 | 0 | 1069597 | 23075 | 0.66 | 2026-11-29T10:50:09Z |
| #867 | A1-09: Q-OBc step 1: inventory of the five OB-c device-free  | standard | lead | 2 | 0 | 856149 | 12247 | 0.54 | 2026-11-29T09:30:28Z |
| #868 | A1-10: RL: "Reload engine" action in Studio and desktop | standard | lead | 2 | 1 | 2014300 | 19672 | 0.87 | 2026-11-29T10:58:55Z |
| #869 | A1-11: W-6: Codex worker for the owner's laptop | heavy | architect | 2 | 1 | 2729121 | 119262 | 4.85 | 2026-11-29T11:18:27Z |
| #870 | A1-07: M3 contract: PROMO-n row no longer lists the three be | light | lead | 2 | 0 | 177049 | 1892 | 0.08 | no |
| #890 | G-1: Groove STOP double press in the module (second press wi | standard | lead | 1 | 1 | 1010619 | 13727 | 0.47 | 2026-11-29T13:46:59Z |
| #891 | G-2: Studio Groove Play/Stop acts on press, armed blink, too | standard | lead | 1 | 0 | 1352210 | 9763 | 0.46 | 2026-11-29T14:30:06Z |
| #896 | Q-OBc-3: basics-04 gate steps as a device-free CTest (OB-c r | standard | lead | 1 | 0 | 478591 | 9970 | 0.31 | 2026-11-29T12:18:01Z |
| #902 | Q-OBc-2: buffer-size change as a device-free CTest and fact  | standard | lead | 1 | 0 | 861027 | 9244 | 0.34 | 2026-11-29T14:14:18Z |
| #903 | G-3: mapped Groove STOP test: MIDI CC, MIDI note and OSC pre | standard | lead | 1 | 0 | 2359545 | 20642 | 0.80 | 2026-11-29T15:05:56Z |
| #904 | W-8: Tick adds needs/lead once per UNRELATED: comment, not o | standard | architect | 1 | 0 | 294332 | 4061 | 0.19 | 2026-11-29T13:56:34Z |
| #908 | RL-2: Studio "Restart engine" moves next to the engine statu | standard | lead | 1 | 0 | 503363 | 6957 | 0.25 | 2026-11-29T12:43:45Z |

## Per role

| role | jobs | tokens | CLI est. $ (not used) |
|---|---|---|---|
| architect | 6 | 6338085 | 5.28 |
| builder | 32 | 19234382 | 13.26 |
| fixer | 6 | 2075709 | 1.65 |
| reviewer | 2 | 954049 | 1.20 |

## Per model

| model | tokens | CLI est. $ (not used) |
|---|---|---|
| claude-haiku-5-5 | 781188 | 0.07 |
| claude-opus-5-5 | 10659253 | 12.22 |
| claude-sonnet-5-5 | 17161784 | 9.10 |

## Totals

| jobs | tokens | input | output | cache_write | cache_read | CLI est. $ (not used) |
|---|---|---|---|---|---|---|
| 46 | 28602225 | 49867 | 507013 | 2044140 | 26001205 | 21.39 |

Averages per merged PR (17): 1,243,120 tokens (CLI cost estimate $0.87, not used; task jobs only; Architect runs are not attributed to a task).

Largest peak context: 130634 (builder #864, 2026-11-29T08:48:26Z).

## Jobs that hit a limit

| time | role | issue | kind | resets at | text |
|---|---|---|---|---|---|

## Architect and reviewer runs

| time | role | reason | turns | tokens | CLI est. $ (not used) |
|---|---|---|---|---|---|
| 2026-11-29T08:38:20Z | architect | starved | 22 | 498639 | 0.53 |
| 2026-11-29T08:39:18Z | reviewer | batch | 28 | 590559 | 0.75 |
| 2026-11-29T09:44:48Z | architect | batch | 26 | 2083631 | 1.61 |
| 2026-11-29T10:34:16Z | reviewer | waited | 9 | 363490 | 0.45 |
| 2026-11-29T10:50:40Z | architect | batch | 30 | 1986625 | 1.35 |
| 2026-11-29T11:22:42Z | architect | starved | 12 | 553695 | 0.60 |
| 2026-11-29T12:28:07Z | architect | batch | 19 | 942287 | 0.81 |
| 2026-11-29T12:54:26Z | architect | starved | 8 | 273208 | 0.39 |

