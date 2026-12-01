<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Promotion dry runs: `promote.py --verify` (2026-12)

Dry run of `python3 tools/promote.py --verify` for the next three promotions (P4a, P4b, P5), run
ahead of their PROMO jobs. Nothing was copied into `modules/`. Each command was run with the read-only
input `wirescape-test` as `--test-url` and the lab checkout as `--lab-url`.

Command, per module:
`python3 tools/promote.py --verify --commit fe1af8e74cd1a628d940ba15f787d1941397d7a6 --module <folder> --test-url /opt/inputs/wirescape-test --lab-url "$PWD"`

Run: 2026-12-01 07:39 ET, lab commit `5924599` (branch `task/1047-p8-promote-py-verify-dry-runs-for-functi`,
same tree as `main` at that commit), machine: hosted runner, agent job. Exit status 1 (FAIL) for all three.

| Module (task) | wirescape-test SHA | Lab commit | Date (ET) | Machine | Result | First failing line (verbatim) |
|---|---|---|---|---|---|---|
| `function_envelope` (P4a #1040) | `fe1af8e74cd1a628d940ba15f787d1941397d7a6` | `5924599` | 2026-12-01 | hosted runner, agent job | FAIL | `  bytes differ: DESIGN.md (sha256 7bb2854af2eb vs 28f512f42cce)` |
| `adsr` (P4b #1041, override) | `fe1af8e74cd1a628d940ba15f787d1941397d7a6` | `5924599` | 2026-12-01 | hosted runner, agent job | FAIL | `  bytes differ: CMakeLists.txt (sha256 771d862ff987 vs d6fd65be961b)` |
| `lfo` (P5 #1042) | `fe1af8e74cd1a628d940ba15f787d1941397d7a6` | `5924599` | 2026-12-01 | hosted runner, agent job | FAIL | `  only in kalharbi11/wirescape-test@fe1af8e: CMakeLists.txt` |

The first failing line is the first line after the header in the verify output. Its problem header is
`modules/<folder>/ differs from kalharbi11/wirescape-test@fe1af8e (module.json excluded):`. The verify
header line for each of the three runs reads `override, base 5924599 equals LAB_PIN be8b213`.

## Differences found (file level, `module.json` excluded)

**function_envelope** (8 files compared; 4 differ or are one-sided)
- bytes differ: `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
- only in wirescape-test: `demos/trigger-hold-delay.json`, `presentation.json`

**adsr** (10 files compared; 4 differ or are one-sided)
- bytes differ: `CMakeLists.txt`, `DESIGN.md`, `README.md`, `dsp.h`, `tests.cpp`
- only in wirescape-test: `demos/delayed-notes.json`, `presentation.json`, `wide_fixture.h`

**lfo** (10 files compared; 7 differ or are one-sided)
- only in wirescape-test: `CMakeLists.txt`, `beat_clock.h`, `demos/default-phase.json`,
  `presentation.json`, `test_fixture.h`, `tests.cpp`
- bytes differ: `DESIGN.md`, `README.md`, `dsp.h`
- only in lab: `LICENSE`

No `override is stale` line was printed for `adsr`, so the lab folder on `main` equals the folder at the
commit's `LAB_PIN` (`be8b213`) and the override base is not stale. The `adsr` lab folder differs from
the wirescape-test folder in `CMakeLists.txt`: the lab version adds a native `wirescape_sdk2` branch
that returns early, and the wirescape-test version does not contain it.

## Private helpers in the folder

- `lfo` contains `beat_clock.h` in wirescape-test at `fe1af8e` and no such file in the lab folder.
  Its presence is recorded here as found. Whether the SDK provides it is not checked in this run.
- `lfo` also contains `test_fixture.h`; `adsr` contains `wide_fixture.h`. Both are present only in
  wirescape-test.

## Not verified

- A PASS was not reached for any module, so none is recorded.
- The verify ran against the local path `/opt/inputs/wirescape-test`, not the public GitHub URL that
  `promote.py` uses by default. The byte comparison is the same; the network fetch was not exercised.
- Tests (`tests.cpp`, CMake) were not run.
