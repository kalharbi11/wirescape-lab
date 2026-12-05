<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Module folder licence census (F3, lane F)

- **Source commit:** `704914953cb1a97b17a642280539bda444f83e8c` (`main` at task start; branch `task/1521-f3-port-licence-licence-census-of-module`).
- **Date:** 2026-12-05 16:11 ET (2026-12-05).
- **How produced:** read-only shell survey of `modules/*` at that commit. For each file under `modules/`: first `SPDX-License-Identifier:` value found anywhere in the file (`grep -o -m1`), or NONE. `modules/*/LICENSE` files: SPDX presence grepped, first lines read. Third-party column from keyword search of each folder's `DESIGN.md`, `README.md`, headers and `CMakeLists.txt` (`third-party`, `upstream`, `MIT`, `pinned`, `licen`, `Copyright`) plus reading the first lines of the files that matched. Counts by `awk` over that list.
- **Definitions:**
  - *Folder main licence:* GPL-3.0-only. It is the SPDX value of 321 of 321 SPDX lines in the census and the licence named by each folder's `DESIGN.md` or `LICENSE`.
  - *SPDX line:* a line containing `SPDX-License-Identifier:` in the file.
  - *NONE:* no such line in the file.
  - *Third-party code:* code or a notice in the folder, or consumed by it at build time, whose author is not the Wirescape repository. Stated as the folder's `DESIGN.md` states it; "none stated" means the keyword search found no such statement.
  - *Pinned source revision:* a commit or SHA-256 written in `DESIGN.md` or `CMakeLists.txt`.
  - *Files:* all files under the folder (every extension). Counts are files, not lines.

## Table: one row per `modules/*` folder

| Folder | Files | SPDX GPL-3.0-only | NONE | LICENSE file | Third-party code (as stated) |
|---|---:|---:|---:|---|---|
| `adsr` | 10 | 7 | 3 | LICENSE (full text, no SPDX) | none stated |
| `blend` | 6 | 6 | 0 | — | none stated |
| `chaos_lite` | 12 | 9 | 3 | — | none copied; structure follows MIT SDK random-source example (DESIGN.md:6) |
| `chord` | 8 | 6 | 2 | — | none stated |
| `clock` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `clock_divmult` | 9 | 7 | 2 | LICENSE (SPDX pointer) | `<wirescape/beat_clock.h>` from lab SDK, MIT (dsp.h:6); DESIGN.md:8 gives no SHA |
| `compressor` | 8 | 6 | 2 | — | none stated |
| `cv_to_notes` | 8 | 6 | 2 | — | none stated |
| `delay` | 9 | 7 | 2 | — | none stated |
| `envelope_follower` | 8 | 6 | 2 | — | none stated |
| `eq` | 8 | 6 | 2 | — | none stated |
| `function_envelope` | 8 | 6 | 2 | LICENSE (SPDX pointer) | none stated |
| `gate` | 8 | 6 | 2 | — | none stated |
| `gate_delay` | 5 | 5 | 0 | — | none stated |
| `groove` | 10 | 8 | 2 | — | none imported; Westlicht Performer is a behavioural reference only (DESIGN.md:4) |
| `guttr` | 20 | 14 | 6 | LICENSE (SPDX pointer) | none stated |
| `host_keyboard` | 7 | 5 | 2 | — | none stated |
| `ladder` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `lfo` | 5 | 4 | 1 | LICENSE (full text, no SPDX) | none stated |
| `limiter` | 8 | 6 | 2 | — | none stated |
| `macro` | 9 | 7 | 2 | LICENSE (SPDX pointer) | none stated |
| `macro_oscillator` | 15 | 14 | 1 | — | Plaits, Mutable Instruments (E. Gillet), MIT; pichenettes/eurorack `f4cfa769`, stmlib `e3bd7c9c` (CMakeLists.txt:5-14); fetched by URL + SHA-256, not vendored; no LICENSE in folder |
| `midi_cc_to_cv` | 7 | 7 | 0 | — | none stated |
| `midi_in` | 7 | 5 | 2 | — | none in folder; allocator and note core in in-repo MIT `native/voice/` (DESIGN.md:5-6) |
| `midi_to_cv` | 9 | 6 | 3 | — | none stated |
| `mix_filter` | 8 | 6 | 2 | — | none stated |
| `mixer` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `monitor` | 6 | 6 | 0 | — | none stated |
| `noise` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `notes_to_cv` | 8 | 6 | 2 | — | none in folder; wraps in-repo MIT `native/voice` NoteToCv (DESIGN.md:4) |
| `osc_in` | 7 | 7 | 0 | — | none stated |
| `osc_out` | 7 | 7 | 0 | — | none stated |
| `output` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `poly_merge` | 5 | 5 | 0 | — | none stated |
| `poly_split` | 5 | 5 | 0 | — | none stated |
| `quad_vca` | 8 | 6 | 2 | — | none stated |
| `quantizer` | 8 | 6 | 2 | — | none stated |
| `random` | 9 | 7 | 2 | LICENSE (SPDX pointer) | lab `sdk/examples/random_source`, MIT, pin `c083b267` (DESIGN.md:4; dsp.h:4) |
| `resonator` | 7 | 7 | 0 | — | none stated |
| `reverb` | 8 | 6 | 2 | — | none stated |
| `rhythm_lanes` | 9 | 7 | 2 | — | `<wirescape/beat_clock.h>` from lab SDK, MIT, pin `c083b267` (dsp.h:5; DESIGN.md:11) |
| `saturator` | 8 | 6 | 2 | — | none stated |
| `scale_offset` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `slew` | 6 | 6 | 0 | LICENSE (SPDX pointer) | none stated |
| `spectral` | 10 | 8 | 2 | — | none stated |
| `stereo_tool` | 8 | 6 | 2 | — | none stated |
| `transient_shaper` | 8 | 6 | 2 | — | none stated |
| `vca` | 5 | 4 | 1 | LICENSE (full text, no SPDX) | none stated |
| `vcf` | 5 | 4 | 1 | LICENSE (full text, no SPDX) | none stated |
| `vco` | 5 | 4 | 1 | LICENSE (full text, no SPDX) | none stated |

## Exceptions

### E1. Files without an SPDX line (NONE)
- `modules/adsr/LICENSE`
- `modules/adsr/demos/delayed-notes.json`
- `modules/adsr/presentation.json`
- `modules/chaos_lite/demos/default-chaos.json`
- `modules/chaos_lite/presentation.json`
- `modules/chaos_lite/presets.json`
- `modules/chord/demos/default-triad.json`
- `modules/chord/presentation.json`
- `modules/clock_divmult/demos/divided-gates.json`
- `modules/clock_divmult/presentation.json`
- `modules/compressor/demos/default.json`
- `modules/compressor/presentation.json`
- `modules/cv_to_notes/demos/cv-note-roundtrip.json`
- `modules/cv_to_notes/presentation.json`
- `modules/delay/demos/default-stereo.json`
- `modules/delay/presentation.json`
- `modules/envelope_follower/demos/default.json`
- `modules/envelope_follower/presentation.json`
- `modules/eq/demos/default.json`
- `modules/eq/presentation.json`
- `modules/function_envelope/demos/trigger-hold-delay.json`
- `modules/function_envelope/presentation.json`
- `modules/gate/demos/default.json`
- `modules/gate/presentation.json`
- `modules/groove/demos/transport.json`
- `modules/groove/presentation.json`
- `modules/guttr/demos/chord-release.json`
- `modules/guttr/demos/keyboard-poly-vowel.json`
- `modules/guttr/demos/low-growl.json`
- `modules/guttr/panel.json`
- `modules/guttr/presentation.json`
- `modules/guttr/presets.json`
- `modules/host_keyboard/demos/keyboard-notes.json`
- `modules/host_keyboard/presentation.json`
- `modules/lfo/LICENSE`
- `modules/limiter/demos/default.json`
- `modules/limiter/presentation.json`
- `modules/macro/demos/lfo-into-knob.json`
- `modules/macro/presentation.json`
- `modules/macro_oscillator/cppcheck-baseline.json`
- `modules/midi_in/demos/idle-identity.json`
- `modules/midi_in/presentation.json`
- `modules/midi_to_cv/demos/active-ump.json`
- `modules/midi_to_cv/demos/idle-identity.json`
- `modules/midi_to_cv/presentation.json`
- `modules/mix_filter/demos/default.json`
- `modules/mix_filter/presentation.json`
- `modules/notes_to_cv/demos/default-voices.json`
- `modules/notes_to_cv/presentation.json`
- `modules/quad_vca/demos/default-vca.json`
- `modules/quad_vca/presentation.json`
- `modules/quantizer/demos/default-major.json`
- `modules/quantizer/presentation.json`
- `modules/random/demos/clocked-melody.json`
- `modules/random/presentation.json`
- `modules/reverb/demos/default-tail.json`
- `modules/reverb/presentation.json`
- `modules/rhythm_lanes/demos/euclidean-vca.json`
- `modules/rhythm_lanes/presentation.json`
- `modules/saturator/demos/default.json`
- `modules/saturator/presentation.json`
- `modules/spectral/demos/default-morph.json`
- `modules/spectral/presentation.json`
- `modules/stereo_tool/demos/default.json`
- `modules/stereo_tool/presentation.json`
- `modules/transient_shaper/demos/default.json`
- `modules/transient_shaper/presentation.json`
- `modules/vca/LICENSE`
- `modules/vcf/LICENSE`
- `modules/vco/LICENSE`

### E2. Files whose SPDX line is not the folder main licence
None. All 321 SPDX lines read GPL-3.0-only.

### E3. Third-party code that carries its own licence
- `modules/macro_oscillator/rng_scope.hpp:12-22` (inside a file tagged GPL-3.0-only, line 1): contains an upstream notice "Copyright 2012 Emilie Gillet. Permission is hereby granted…" (MIT text). Folder licence file: none. Upstream pins: `pichenettes/eurorack` `f4cfa769…`, `stmlib` `e3bd7c9c…` (CMakeLists.txt:5-14).
- `modules/macro_oscillator/` (whole folder, upstream Plaits DSP, fetched at build): MIT, upstream pins as above. The repo's `LICENSES/MIT.txt` is Wirescape's own MIT text ("Copyright (c) 2026 Wirescape contributors"), not the upstream licence.
- `modules/random/dsp.h:4`: derived from lab `sdk/examples/random_source`, MIT, pin `c083b26722b5b4d09e3285ab43f93e93be192f4f` (DESIGN.md:4). Licence file: lab repository, not in this repo.
- `modules/clock_divmult/dsp.h:6` and `modules/rhythm_lanes/dsp.h:5`: include `<wirescape/beat_clock.h>` from the lab SDK, MIT. Pin: `c083b267…` for rhythm_lanes (DESIGN.md:11); clock_divmult DESIGN.md:8-9 says "the pinned lab" without a SHA.

### E4. Files without SPDX that are also licence files (subset of E1)
`modules/adsr/LICENSE`, `modules/lfo/LICENSE`, `modules/vca/LICENSE`, `modules/vcf/LICENSE`, `modules/vco/LICENSE`: full GPL-3.0 text, no SPDX line.

### Not in the folder: repo-internal MIT code referenced by DESIGN.md
`native/voice/` (MIT) is the oracle or base of `notes_to_cv` and `midi_in`; no copy in these folders.

## Not verified
- Third-party column is from keyword search plus reading of the matched files; no full read of every `DESIGN.md`, and no code-similarity check of headers against upstream.
- Pinned SHAs are reported as the text states them; not checked against upstream remotes (no network).
- `modules/*/LICENSE` text is not compared to the GPL-3.0 text in `LICENSES/`.

### Not in a folder: `modules/port_state.h`
One file sits directly in `modules/`, outside any folder, so it has no table row. Its SPDX line reads GPL-3.0-only. Total census: 391 files, 390 in folders plus this one.
