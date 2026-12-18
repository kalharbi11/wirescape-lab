<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Acid Voice audit

Written for the core2 port (`core2/docs/contract-a.md`); the full design and every constant are in `DESIGN.md`.

## Sources
- **Open303** by Robin Schmidt (rs-met.com), https://github.com/RobinSchmidt/Open303 (also on SourceForge): the oscillator
  tables and mip-mapping, the four-pole TB-303-mode filter and its coefficient fits, the decay, amplitude and accent
  envelopes with the measured envelope-mod mapping, the elliptic quarter-band filter, the one-pole and biquad sections,
  the fixed output network, and the slide rule of its sequencer. Rewritten as `dsp/acid.h`, same structure and numbers
  (2026-12-17/18).
- Original workshop code: the adapter `dsp.h` (gate, trigger and pitch edges to notes, the accent and slide rules,
  the controls), the output soft ceiling, the radix-2 table builder, `module.cpp`, the tests, presets and docs.

## Licence
GPL-3.0-only for the module (SPDX headers on every file). `dsp/acid.h` derives from MIT code (copyright 2009 Robin
Schmidt); the licence text is kept in `LICENSE-MIT.txt`, read from Open303's `License.txt`. MIT is compatible with the
app's GPL-3.0-only (`notes/SOURCES.md`). No other third-party code or data.

## Credit
Robin Schmidt for Open303 (README, DESIGN, `LICENSE-MIT.txt`, the row in `notes/SOURCES.md`). The module's names,
ports and controls use no product or brand names; "Open303" appears only as the credit.

## References
- `DESIGN.md` (signal path, envelopes, rules for accent and slide, fidelity result, decisions); `README.md` (ports,
  parameters, patches).
- `core2/docs/contract-a.md`, `core2/docs/author-guide.md` (the module format and its rules).
- `tests/kernel_tests.cpp` (the comparison with the original Open303, built from source), `tests/adapter_tests.cpp`.

## Open questions
- The kernel matches Open303 to float precision on two 2.5 s notes (plain and accented); other settings, sample rates
  and long glides were not compared against the original.
- Open303 has no output limit; the soft ceiling is an addition and the only audible difference above a signal level of 1.
- The accent and slide thresholds (0.5 on CV, 100/127 on velocity, a 30 ms bridge, a 25 cent pitch jump) are workshop
  choices, not Open303's, apart from the velocity threshold; nobody has tried them with a real sequencer by ear.
- A diode-ladder filter model (from papers, not from AGPL code) could replace or sit beside the TB-303-mode ladder.
- Sanitizers (ASan, UBSan, TSan) were not run on this module in the workshop.
- No Core 2 check (C6) exists for this module yet; its tables (197 KB) are host memory built in `prepare`.
- Not listened to by a person: the sound, the presets and the rules are untested by ear.
