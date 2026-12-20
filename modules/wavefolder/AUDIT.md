<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Wavefolder audit

Written for the core2 port (`core2/docs/contract-a.md`); the full design and every constant are in `DESIGN.md`.

## Sources
- Original workshop code (2026-12-17): the kernel `dsp/fold.h`, the adapter `dsp.h`.
- Curves from published papers, reimplemented from the equations: Esqueda, Pöntynen, Välimäki and Parker,
  DAFx-17 (Buchla 259 cells); Esqueda, Pöntynen, Parker and Bilbao, Applied Sciences 2017 (Lockhart, Serge).
- The half-band filter design is the workshop's own Ember (`modules/ember/core.h`), rewritten without SIMD.

## Licence
GPL-3.0-only (SPDX headers on every file; `LICENSE`). No third-party code.

## Credit
The paper authors above; antiderivative antialiasing: Parker, Zavalishin and Le Bivic (DAFx-16); Bilbao,
Esqueda, Parker and Välimäki (IEEE SPL 2017). Constants cross-checked with chowdsp_utils
`chowdsp_WestCoastWavefolder.h` (Jatin Chowdhury, GPL-3.0), no code used. Layout idea: the Dannysound Timbre
kit (no open licence, concept only).

## References
- `DESIGN.md` (signal path, tables and ADAA, curves, measurements); `README.md` (ports and parameters).
- `core2/docs/contract-a.md`, `core2/docs/author-guide.md` (the module format and its rules).

## Open questions
- The Serge diode constants and the Serge and Lockhart cascade gains are workshop voicing, not checked
  against the paper's tables.
- The half-band filter is also in Ember; in core2 it belongs in `dsp/` as shared maths, used by both.
- The tables (about 0.25 MB per instance, host memory) could be shared between instances if core2 gets a
  way to share read-only module data; per instance is the safe choice today.
