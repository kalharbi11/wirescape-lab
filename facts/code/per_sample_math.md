<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Per-sample `double` libm calls in module sources (F1 PORT-MATH)

- **Source commit (full):** `704914953cb1a97b17a642280539bda444f83e8c` (`main` at task start). Links pin this commit.
- **Date:** 2026-12-05, America/New_York (ET).
- **Produced by:** `python3 bench/portability/math_census.py` (a text scan of tracked C++ text under `modules/`; no compiler, no execution, no timing). The script reuses the commit and date above, so it regenerates this file byte for byte.

## Definitions

- **Scope:** every `.h`, `.hpp` and `.cpp` under `modules/<folder>/`, recursively, except `tests.cpp`, `test_*`, files whose name contains `fixture`, files under a `test`/`tests` directory and files whose first six lines say `Test-only`.
- **Call:** an unqualified, `std::` or `::` call to `sin`, `cos`, `tan`, `pow`, `exp`, `log`, `fmod` or `sqrt`. Float forms (`sinf` …), member calls and longer identifiers are not counted. The scan cannot read types: the *Double argument* column says whether the argument text contains `double`, an unsuffixed floating literal or a name declared `double` in the same file; `not evident` is not a claim that the argument is `float`.
- **Enclosing function:** the outermost function-like brace block containing the call (lambdas count toward their owner).
- **Reached:** the function is named `process`, `event` or `reset`, or is called by name (any file of the same folder) from a reached function. Name matching ignores overloads, class membership and indirect calls.
- **Rate class:** `per sample` = lexically inside a loop whose header names `frames`/`frame`, or in a function called from such a loop; `per block` = reached from `process` outside such loops (loops with a small constant or channel-count bound do not change the class); `per event` = reached only from `event` or `reset` (a reset is counted as an event), or inside a lambda taking a `ws2_event` (for example the event callback given to `Block::split`).
- **Unresolved:** the scan cannot give a rate: the call is inside a loop whose bound is neither frames nor a small constant, or no enclosing function was found. **Not reached:** the enclosing function is not reachable by name from `process`/`event`/`reset` (for example `prepare`, constructors, table builders).

## Summary

Sites: 206 (resolved 132, unresolved 12, not reached 62). Resolved by rate: per sample 78, per block 51, per event 3. Module folders: 50.

| Module | Per sample | Per block | Per event | Unresolved | Not reached |
|---|---|---|---|---|---|
| `adsr` | 0 | 0 | 0 | 0 | 0 |
| `blend` | 3 | 0 | 0 | 0 | 0 |
| `chaos_lite` | 5 | 0 | 0 | 0 | 0 |
| `chord` | 0 | 0 | 0 | 0 | 0 |
| `clock` | 0 | 0 | 0 | 0 | 0 |
| `clock_divmult` | 0 | 0 | 0 | 0 | 0 |
| `compressor` | 4 | 0 | 0 | 0 | 1 |
| `cv_to_notes` | 0 | 0 | 0 | 0 | 0 |
| `delay` | 5 | 0 | 0 | 2 | 4 |
| `envelope_follower` | 2 | 0 | 0 | 0 | 0 |
| `eq` | 17 | 0 | 0 | 0 | 1 |
| `function_envelope` | 0 | 0 | 0 | 0 | 0 |
| `gate` | 4 | 0 | 0 | 0 | 2 |
| `gate_delay` | 0 | 0 | 0 | 0 | 0 |
| `groove` | 0 | 0 | 0 | 0 | 0 |
| `guttr` | 0 | 50 | 2 | 3 | 31 |
| `host_keyboard` | 0 | 0 | 0 | 0 | 0 |
| `ladder` | 1 | 0 | 0 | 0 | 0 |
| `lfo` | 2 | 0 | 0 | 0 | 0 |
| `limiter` | 4 | 0 | 0 | 0 | 1 |
| `macro` | 0 | 0 | 0 | 0 | 0 |
| `macro_oscillator` | 0 | 0 | 0 | 0 | 4 |
| `midi_cc_to_cv` | 0 | 0 | 0 | 1 | 0 |
| `midi_in` | 0 | 0 | 0 | 0 | 0 |
| `midi_to_cv` | 0 | 0 | 0 | 0 | 0 |
| `mix_filter` | 6 | 0 | 0 | 2 | 1 |
| `mixer` | 0 | 0 | 0 | 0 | 0 |
| `monitor` | 0 | 0 | 0 | 0 | 0 |
| `noise` | 0 | 0 | 0 | 0 | 0 |
| `notes_to_cv` | 0 | 0 | 0 | 0 | 0 |
| `osc_in` | 0 | 1 | 0 | 0 | 0 |
| `osc_out` | 0 | 0 | 0 | 0 | 0 |
| `output` | 0 | 0 | 0 | 0 | 0 |
| `poly_merge` | 0 | 0 | 0 | 0 | 0 |
| `poly_split` | 0 | 0 | 0 | 0 | 0 |
| `quad_vca` | 0 | 0 | 0 | 0 | 5 |
| `quantizer` | 0 | 0 | 0 | 0 | 0 |
| `random` | 0 | 0 | 0 | 0 | 0 |
| `resonator` | 1 | 0 | 0 | 0 | 1 |
| `reverb` | 9 | 0 | 0 | 0 | 0 |
| `rhythm_lanes` | 2 | 0 | 0 | 0 | 0 |
| `saturator` | 4 | 0 | 0 | 0 | 4 |
| `scale_offset` | 0 | 0 | 0 | 0 | 0 |
| `slew` | 0 | 0 | 0 | 0 | 0 |
| `spectral` | 4 | 0 | 0 | 4 | 5 |
| `stereo_tool` | 1 | 0 | 0 | 0 | 1 |
| `transient_shaper` | 1 | 0 | 0 | 0 | 1 |
| `vca` | 0 | 0 | 0 | 0 | 0 |
| `vcf` | 1 | 0 | 0 | 0 | 0 |
| `vco` | 2 | 0 | 1 | 0 | 0 |

## Resolved sites on process, event and reset paths

### `adsr`

no calls on a resolved path.

### `blend`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/blend/dsp.h:165`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/blend/dsp.h#L165) | `step` | `std::cos` | per sample | not evident |
| [`modules/blend/dsp.h:169`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/blend/dsp.h#L169) | `step` | `std::cos` | per sample | not evident |
| [`modules/blend/dsp.h:169`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/blend/dsp.h#L169) | `step` | `std::sin` | per sample | not evident |

### `chaos_lite`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/chaos_lite/dsp.h:118`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/chaos_lite/dsp.h#L118) | `wave` | `std::sin` | per sample | not evident |
| [`modules/chaos_lite/dsp.h:132`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/chaos_lite/dsp.h#L132) | `wave` | `std::sin` | per sample | not evident |
| [`modules/chaos_lite/dsp.h:151`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/chaos_lite/dsp.h#L151) | `process` | `std::sin` | per sample | not evident |
| [`modules/chaos_lite/dsp.h:155`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/chaos_lite/dsp.h#L155) | `process` | `std::cos` | per sample | not evident |
| [`modules/chaos_lite/dsp.h:189`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/chaos_lite/dsp.h#L189) | `process` | `std::exp` | per sample | yes (`rate` declared double in file) |

### `chord`

no calls on a resolved path.

### `clock`

no calls on a resolved path.

### `clock_divmult`

no calls on a resolved path.

### `compressor`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/compressor/dsp.h:81`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/compressor/dsp.h#L81) | `process` | `std::exp` | per sample | yes (unsuffixed literal `0.11512925464970229`) |
| [`modules/compressor/dsp.h:81`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/compressor/dsp.h#L81) | `process` | `std::exp` | per sample | not evident |
| [`modules/compressor/dsp.h:105`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/compressor/dsp.h#L105) | `update_times` | `std::exp` | per sample | yes (`double` in argument) |
| [`modules/compressor/dsp.h:109`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/compressor/dsp.h#L109) | `update_times` | `std::exp` | per sample | yes (`double` in argument) |

### `cv_to_notes`

no calls on a resolved path.

### `delay`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/delay/dsp.h:247`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L247) | `update_tone` | `std::pow` | per sample | yes (unsuffixed literal `25.0`) |
| [`modules/delay/dsp.h:250`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L250) | `update_tone` | `std::pow` | per sample | yes (unsuffixed literal `75.0`) |
| [`modules/delay/dsp.h:253`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L253) | `update_tone` | `std::exp` | per sample | yes (unsuffixed literal `6.283185307179586`) |
| [`modules/delay/dsp.h:574`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L574) | `process_transition` | `std::cos` | per sample | yes (unsuffixed literal `1.5707963267948966`) |
| [`modules/delay/dsp.h:575`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L575) | `process_transition` | `std::sin` | per sample | yes (unsuffixed literal `1.5707963267948966`) |

### `envelope_follower`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/envelope_follower/dsp.h:68`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/envelope_follower/dsp.h#L68) | `process` | `std::pow` | per sample | yes (`double` in argument) |
| [`modules/envelope_follower/dsp.h:78`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/envelope_follower/dsp.h#L78) | `process` | `std::sqrt` | per sample | not evident |

### `eq`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/eq/dsp.h:130`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L130) | `to_domain` | `std::log` | per sample | yes (`v` declared double in file) |
| [`modules/eq/dsp.h:132`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L132) | `frequency` | `std::exp` | per sample | not evident |
| [`modules/eq/dsp.h:140`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L140) | `update_low` | `std::pow` | per sample | yes (unsuffixed literal `10.0`) |
| [`modules/eq/dsp.h:141`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L141) | `update_low` | `std::cos` | per sample | not evident |
| [`modules/eq/dsp.h:141`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L141) | `update_low` | `std::sin` | per sample | not evident |
| [`modules/eq/dsp.h:141`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L141) | `update_low` | `std::sqrt` | per sample | yes (unsuffixed literal `2.0`) |
| [`modules/eq/dsp.h:142`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L142) | `update_low` | `std::sqrt` | per sample | yes (`A` declared double in file) |
| [`modules/eq/dsp.h:156`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L156) | `update_mid` | `std::pow` | per sample | yes (unsuffixed literal `10.0`) |
| [`modules/eq/dsp.h:157`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L157) | `update_mid` | `std::cos` | per sample | not evident |
| [`modules/eq/dsp.h:157`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L157) | `update_mid` | `std::exp` | per sample | not evident |
| [`modules/eq/dsp.h:157`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L157) | `update_mid` | `std::sin` | per sample | not evident |
| [`modules/eq/dsp.h:171`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L171) | `update_high` | `std::pow` | per sample | yes (unsuffixed literal `10.0`) |
| [`modules/eq/dsp.h:172`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L172) | `update_high` | `std::cos` | per sample | not evident |
| [`modules/eq/dsp.h:172`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L172) | `update_high` | `std::sin` | per sample | not evident |
| [`modules/eq/dsp.h:172`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L172) | `update_high` | `std::sqrt` | per sample | yes (unsuffixed literal `2.0`) |
| [`modules/eq/dsp.h:173`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L173) | `update_high` | `std::sqrt` | per sample | yes (`A` declared double in file) |
| [`modules/eq/dsp.h:183`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L183) | `update_output` | `std::pow` | per sample | yes (unsuffixed literal `10.0`) |

### `function_envelope`

no calls on a resolved path.

### `gate`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/gate/dsp.h:75`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/gate/dsp.h#L75) | `process` | `std::exp` | per sample | yes (`double` in argument) |
| [`modules/gate/dsp.h:79`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/gate/dsp.h#L79) | `process` | `std::exp` | per sample | yes (`double` in argument) |
| [`modules/gate/dsp.h:85`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/gate/dsp.h#L85) | `process` | `std::exp` | per sample | not evident |
| [`modules/gate/dsp.h:100`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/gate/dsp.h#L100) | `process` | `std::exp` | per sample | not evident |

### `gate_delay`

no calls on a resolved path.

### `groove`

no calls on a resolved path.

### `guttr`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/guttr/guttr/common.h:33`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L33) | `db` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/common.h:34`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L34) | `hz` | `std::pow` | per block | yes (unsuffixed literal `2.`) |
| [`modules/guttr/guttr/common.h:51`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L51) | `antiderivative` | `std::exp` | per block | yes (`a` declared double in file) |
| [`modules/guttr/guttr/common.h:58`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L58) | `set` | `std::cos` | per block | not evident |
| [`modules/guttr/guttr/common.h:58`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L58) | `set` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/common.h:58`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L58) | `set` | `std::sin` | per block | not evident |
| [`modules/guttr/guttr/common.h:61`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/common.h#L61) | `set` | `std::sqrt` | per block | yes (`A` declared double in file) |
| [`modules/guttr/guttr/engine.h:178`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L178) | `update_voice_grit` | `std::sqrt` | per event | yes (`c` declared double in file) |
| [`modules/guttr/guttr/engine.h:292`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L292) | `add_note` | `std::pow` | per event | yes (unsuffixed literal `.44`) |
| [`modules/guttr/guttr/engine.h:314`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L314) | `finish_steal` | `std::pow` | per block | yes (unsuffixed literal `.44`) |
| [`modules/guttr/guttr/engine.h:354`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L354) | `control` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/engine.h:363`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L363) | `control` | `std::sqrt` | per block | not evident |
| [`modules/guttr/guttr/engine.h:372`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L372) | `control_singer` | `std::exp` | per block | yes (`dt` declared double in file) |
| [`modules/guttr/guttr/engine.h:377`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L377) | `control_singer` | `std::pow` | per block | yes (unsuffixed literal `.7`) |
| [`modules/guttr/guttr/engine.h:383`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L383) | `control_singer` | `std::exp` | per block | yes (`dt` declared double in file) |
| [`modules/guttr/guttr/engine.h:384`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L384) | `control_singer` | `std::sin` | per block | yes (unsuffixed literal `.37`) |
| [`modules/guttr/guttr/engine.h:385`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L385) | `control_singer` | `std::sin` | per block | yes (`time` declared double in file) |
| [`modules/guttr/guttr/engine.h:385`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L385) | `control_singer` | `std::sin` | per block | yes (`time` declared double in file) |
| [`modules/guttr/guttr/engine.h:386`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L386) | `control_singer` | `std::sin` | per block | yes (`time` declared double in file) |
| [`modules/guttr/guttr/engine.h:387`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L387) | `control_singer` | `std::exp` | per block | yes (unsuffixed literal `.6`) |
| [`modules/guttr/guttr/engine.h:388`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L388) | `control_singer` | `std::exp` | per block | yes (unsuffixed literal `1.4`) |
| [`modules/guttr/guttr/engine.h:391`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L391) | `control_singer` | `std::sin` | per block | not evident |
| [`modules/guttr/guttr/engine.h:393`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L393) | `control_singer` | `std::pow` | per block | yes (`cents` declared double in file) |
| [`modules/guttr/guttr/engine.h:395`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L395) | `control_singer` | `std::exp` | per block | yes (`dt` declared double in file) |
| [`modules/guttr/guttr/engine.h:413`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L413) | `control_singer` | `std::tan` | per block | yes (`hpf` declared double in file) |
| [`modules/guttr/guttr/engine.h:419`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L419) | `control_singer` | `std::tan` | per block | yes (`ffc` declared double in file) |
| [`modules/guttr/guttr/engine.h:421`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L421) | `control_singer` | `std::sqrt` | per block | yes (unsuffixed literal `1.`) |
| [`modules/guttr/guttr/engine.h:427`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L427) | `control_singer` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/engine.h:428`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L428) | `control_singer` | `std::sqrt` | per block | yes (unsuffixed literal `1e-12`) |
| [`modules/guttr/guttr/engine.h:431`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L431) | `control_singer` | `std::exp` | per block | yes (unsuffixed literal `.12`) |
| [`modules/guttr/guttr/engine.h:432`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L432) | `control_singer` | `std::pow` | per block | yes (unsuffixed literal `0.`) |
| [`modules/guttr/guttr/engine.h:436`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L436) | `control_singer` | `std::sin` | per block | not evident |
| [`modules/guttr/guttr/engine.h:438`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L438) | `control_singer` | `std::cos` | per block | yes (`pan` declared double in file) |
| [`modules/guttr/guttr/engine.h:439`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L439) | `control_singer` | `std::sin` | per block | yes (`pan` declared double in file) |
| [`modules/guttr/guttr/engine.h:441`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L441) | `control_singer` | `std::exp` | per block | yes (unsuffixed literal `1.9`) |
| [`modules/guttr/guttr/engine.h:442`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L442) | `control_singer` | `std::exp` | per block | yes (`lpf` declared double in file) |
| [`modules/guttr/guttr/engine.h:445`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L445) | `control_singer` | `std::exp` | per block | yes (`sr` declared double in file) |
| [`modules/guttr/guttr/engine.h:512`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L512) | `singer_sample` | `std::sqrt` | per block | yes (`pre` declared double in file) |
| [`modules/guttr/guttr/engine.h:650`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L650) | `finish_tick` | `std::exp` | per block | yes (unsuffixed literal `.4`) |
| [`modules/guttr/guttr/room.h:52`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L52) | `set` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/room.h:53`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L53) | `set` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/room.h:54`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L54) | `set` | `std::pow` | per block | yes (unsuffixed literal `10.`) |
| [`modules/guttr/guttr/room.h:56`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L56) | `set` | `std::exp` | per block | yes (`sr` declared double in file) |
| [`modules/guttr/guttr/room.h:57`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L57) | `set` | `std::exp` | per block | yes (`sr` declared double in file) |
| [`modules/guttr/guttr/room.h:86`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L86) | `control` | `std::sin` | per block | not evident |
| [`modules/guttr/guttr/room.h:88`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/room.h#L88) | `control` | `std::sin` | per block | not evident |
| [`modules/guttr/guttr/singer.h:58`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/singer.h#L58) | `place` | `std::pow` | per block | yes (unsuffixed literal `1.6`) |
| [`modules/guttr/guttr/singer.h:90`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/singer.h#L90) | `start` | `std::pow` | per block | yes (unsuffixed literal `1200.`) |
| [`modules/guttr/guttr/singer.h:113`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/singer.h#L113) | `closure` | `std::sqrt` | per block | yes (unsuffixed literal `0.`) |
| [`modules/guttr/guttr/singer.h:136`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/singer.h#L136) | `closure` | `std::exp` | per block | yes (unsuffixed literal `.55`) |
| [`modules/guttr/guttr/singer.h:136`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/singer.h#L136) | `closure` | `std::pow` | per block | yes (unsuffixed literal `.55`) |
| [`modules/guttr/guttr/tables.h:210`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L210) | `bandwidth` | `std::pow` | per block | yes (unsuffixed literal `1.6`) |

### `host_keyboard`

no calls on a resolved path.

### `ladder`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/ladder/dsp.h:20`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/ladder/dsp.h#L20) | `process` | `std::tan` | per sample | yes (unsuffixed literal `3.14159265358979323846`) |

### `lfo`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/lfo/dsp.h:37`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/lfo/dsp.h#L37) | `process` | `std::sin` | per sample | not evident |
| [`modules/lfo/dsp.h:40`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/lfo/dsp.h#L40) | `process` | `std::fmod` | per sample | yes (`tau` declared double in file) |

### `limiter`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/limiter/dsp.h:66`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/limiter/dsp.h#L66) | `ceiling_to_linear` | `std::pow` | per sample | yes (unsuffixed literal `10.0`) |
| [`modules/limiter/dsp.h:91`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/limiter/dsp.h#L91) | `process` | `std::pow` | per sample | yes (`double` in argument) |
| [`modules/limiter/dsp.h:97`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/limiter/dsp.h#L97) | `process` | `std::pow` | per sample | yes (`double` in argument) |
| [`modules/limiter/dsp.h:106`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/limiter/dsp.h#L106) | `process` | `std::exp` | per sample | yes (`double` in argument) |

### `macro`

no calls on a resolved path.

### `macro_oscillator`

no calls on a resolved path.

### `midi_cc_to_cv`

no calls on a resolved path.

### `midi_in`

no calls on a resolved path.

### `midi_to_cv`

no calls on a resolved path.

### `mix_filter`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/mix_filter/dsp.h:57`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L57) | `process` | `std::log` | per sample | yes (`double` in argument) |
| [`modules/mix_filter/dsp.h:62`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L62) | `process` | `std::log` | per sample | yes (`double` in argument) |
| [`modules/mix_filter/dsp.h:121`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L121) | `redesign` | `std::exp` | per sample | yes (`hp_log_` declared double in file) |
| [`modules/mix_filter/dsp.h:122`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L122) | `redesign` | `std::exp` | per sample | not evident |
| [`modules/mix_filter/dsp.h:123`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L123) | `redesign` | `std::tan` | per sample | yes (`kPi` declared double in file) |
| [`modules/mix_filter/dsp.h:123`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L123) | `redesign` | `std::tan` | per sample | yes (`kPi` declared double in file) |

### `mixer`

no calls on a resolved path.

### `monitor`

no calls on a resolved path.

### `noise`

no calls on a resolved path.

### `notes_to_cv`

no calls on a resolved path.

### `osc_in`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/osc_in/dsp.h:127`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/osc_in/dsp.h#L127) | `derive` | `std::exp` | per block | yes (unsuffixed literal `1000.`) |

### `osc_out`

no calls on a resolved path.

### `output`

no calls on a resolved path.

### `poly_merge`

no calls on a resolved path.

### `poly_split`

no calls on a resolved path.

### `quad_vca`

no calls on a resolved path.

### `quantizer`

no calls on a resolved path.

### `random`

no calls on a resolved path.

### `resonator`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/resonator/dsp.h:119`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/resonator/dsp.h#L119) | `process` | `std::exp` | per sample | not evident |

### `reverb`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/reverb/dsp.h:236`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L236) | `refresh` | `std::exp` | per sample | yes (`delay` declared double in file) |
| [`modules/reverb/dsp.h:270`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L270) | `process_core_sample` | `std::sin` | per sample | not evident |
| [`modules/reverb/dsp.h:271`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L271) | `process_core_sample` | `std::sin` | per sample | not evident |
| [`modules/reverb/dsp.h:328`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L328) | `process` | `std::cos` | per sample | not evident |
| [`modules/reverb/dsp.h:330`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L330) | `process` | `std::sin` | per sample | not evident |
| [`modules/reverb/dsp.h:377`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L377) | `process` | `std::sin` | per sample | not evident |
| [`modules/reverb/dsp.h:378`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L378) | `process` | `std::sin` | per sample | not evident |
| [`modules/reverb/dsp.h:412`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L412) | `process` | `std::cos` | per sample | not evident |
| [`modules/reverb/dsp.h:417`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/reverb/dsp.h#L417) | `process` | `std::sin` | per sample | not evident |

### `rhythm_lanes`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/rhythm_lanes/dsp.h:128`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/rhythm_lanes/dsp.h#L128) | `wave` | `std::cos` | per sample | not evident |
| [`modules/rhythm_lanes/dsp.h:177`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/rhythm_lanes/dsp.h#L177) | `process` | `std::fmod` | per sample | yes (unsuffixed literal `18446744073709551616.`) |

### `saturator`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/saturator/dsp.h:135`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L135) | `process` | `std::pow` | per sample | yes (`v` declared double in file) |
| [`modules/saturator/dsp.h:136`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L136) | `process` | `std::pow` | per sample | yes (`v` declared double in file) |
| [`modules/saturator/dsp.h:139`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L139) | `process` | `std::pow` | per sample | yes (`v` declared double in file) |
| [`modules/saturator/dsp.h:140`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L140) | `process` | `std::pow` | per sample | yes (`v` declared double in file) |

### `scale_offset`

no calls on a resolved path.

### `slew`

no calls on a resolved path.

### `spectral`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/spectral/dsp.h:46`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L46) | `magnitude` | `std::sqrt` | per sample | not evident |
| [`modules/spectral/dsp.h:453`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L453) | `vocoder` | `std::exp` | per sample | yes (unsuffixed literal `.004`) |
| [`modules/spectral/dsp.h:454`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L454) | `vocoder` | `std::exp` | per sample | yes (`hop_s` declared double in file) |
| [`modules/spectral/dsp.h:455`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L455) | `vocoder` | `std::exp` | per sample | yes (unsuffixed literal `.0114`) |

### `stereo_tool`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/stereo_tool/dsp.h:107`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/stereo_tool/dsp.h#L107) | `aim` | `std::pow` | per sample | yes (`double` in argument) |

### `transient_shaper`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/transient_shaper/dsp.h:78`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/transient_shaper/dsp.h#L78) | `process` | `std::exp` | per sample | not evident |

### `vca`

no calls on a resolved path.

### `vcf`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/vcf/dsp.h:22`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/vcf/dsp.h#L22) | `process` | `std::tan` | per sample | yes (`double` in argument) |

### `vco`

| Source | Function | Call | Rate class | Double argument |
|---|---|---|---|---|
| [`modules/vco/dsp.h:48`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/vco/dsp.h#L48) | `process` | `std::sin` | per sample | not evident |
| [`modules/vco/dsp.h:49`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/vco/dsp.h#L49) | `process` | `std::pow` | per sample | yes (unsuffixed literal `2.`) |
| [`modules/vco/dsp.h:55`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/vco/dsp.h#L55) | `process` | `std::pow` | per event | yes (unsuffixed literal `2.`) |

## Unresolved sites

| Source | Function | Call | Rate if reached | Double argument | Why |
|---|---|---|---|---|---|
| [`modules/delay/dsp.h:470`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L470) | `(none)` | `std::cos` | n/a | yes (unsuffixed literal `1.5707963267948966`) | no enclosing function found |
| [`modules/delay/dsp.h:471`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L471) | `(none)` | `std::sin` | n/a | yes (unsuffixed literal `1.5707963267948966`) | no enclosing function found |
| [`modules/guttr/guttr/engine.h:332`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L332) | `control` | `std::pow` | per block | yes (unsuffixed literal `.44`) | inside a loop whose bound is not frames or a small constant |
| [`modules/guttr/guttr/engine.h:401`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L401) | `control_singer` | `std::tan` | per block | yes (`F` declared double in file) | inside a loop whose bound is not frames or a small constant |
| [`modules/guttr/guttr/engine.h:629`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L629) | `finish_tick` | `std::sqrt` | per block | yes (unsuffixed literal `128.`) | inside a loop whose bound is not frames or a small constant |
| [`modules/midi_cc_to_cv/dsp.h:83`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/midi_cc_to_cv/dsp.h#L83) | `derive` | `std::exp` | per block | yes (unsuffixed literal `1000.`) | inside a loop whose bound is not frames or a small constant |
| [`modules/mix_filter/dsp.h:171`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L171) | `(none)` | `std::log` | n/a | yes (unsuffixed literal `20.0`) | no enclosing function found |
| [`modules/mix_filter/dsp.h:172`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L172) | `(none)` | `std::log` | n/a | yes (unsuffixed literal `20000.0`) | no enclosing function found |
| [`modules/spectral/dsp.h:440`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L440) | `vocoder_layout` | `std::exp` | per sample | not evident | inside a loop whose bound is not frames or a small constant |
| [`modules/spectral/dsp.h:465`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L465) | `vocoder` | `std::sqrt` | per sample | yes (`f` declared double in file) | inside a loop whose bound is not frames or a small constant |
| [`modules/spectral/dsp.h:465`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L465) | `vocoder` | `std::sqrt` | per sample | yes (`f` declared double in file) | inside a loop whose bound is not frames or a small constant |
| [`modules/spectral/dsp.h:468`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L468) | `vocoder` | `std::pow` | per sample | yes (`f` declared double in file) | inside a loop whose bound is not frames or a small constant |

## Sites not reached from process, event or reset

| Source | Function | Call | Rate if reached | Double argument | Why |
|---|---|---|---|---|---|
| [`modules/compressor/dsp.h:33`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/compressor/dsp.h#L33) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/delay/dsp.h:77`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L77) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/delay/dsp.h:286`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L286) | `update_tone_settled` | `std::pow` | n/a | yes (unsuffixed literal `25.0`) | function `update_tone_settled` is not named from process/event/reset in this folder |
| [`modules/delay/dsp.h:289`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L289) | `update_tone_settled` | `std::pow` | n/a | yes (unsuffixed literal `75.0`) | function `update_tone_settled` is not named from process/event/reset in this folder |
| [`modules/delay/dsp.h:292`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/delay/dsp.h#L292) | `update_tone_settled` | `std::exp` | n/a | yes (unsuffixed literal `6.283185307179586`) | function `update_tone_settled` is not named from process/event/reset in this folder |
| [`modules/eq/dsp.h:35`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/eq/dsp.h#L35) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/gate/dsp.h:31`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/gate/dsp.h#L31) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/gate/dsp.h:32`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/gate/dsp.h#L32) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/engine.h:91`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L91) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `.0015`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/engine.h:92`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L92) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `.35`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/engine.h:93`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L93) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `.08`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/engine.h:94`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/engine.h#L94) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `.25`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:19`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L19) | `fft` | `std::cos` | n/a | yes (`a` declared double in file) | function `fft` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:19`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L19) | `fft` | `std::sin` | n/a | yes (`a` declared double in file) | function `fft` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:39`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L39) | `lf_params` | `std::exp` | n/a | not evident | function `lf_params` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:42`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L42) | `lf_params` | `std::sin` | n/a | not evident | function `lf_params` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:43`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L43) | `lf_params` | `std::exp` | n/a | not evident | function `lf_params` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:43`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L43) | `lf_params` | `std::log` | n/a | yes (`y` declared double in file) | function `lf_params` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:47`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L47) | `lf_sample` | `std::exp` | n/a | yes (`t` declared double in file) | function `lf_sample` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:48`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L48) | `lf_sample` | `std::exp` | n/a | yes (`t` declared double in file) | function `lf_sample` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:48`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L48) | `lf_sample` | `std::sin` | n/a | yes (`t` declared double in file) | function `lf_sample` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:65`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L65) | `profile_at` | `std::sqrt` | n/a | not evident | function `profile_at` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:65`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L65) | `profile_at` | `std::sqrt` | n/a | not evident | function `profile_at` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:74`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L74) | `area_function` | `std::pow` | n/a | yes (unsuffixed literal `.5`) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:76`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L76) | `area_function` | `std::sqrt` | n/a | yes (`profile_at` declared double in file) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:76`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L76) | `area_function` | `std::sqrt` | n/a | yes (`profile_at` declared double in file) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:78`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L78) | `area_function` | `std::exp` | n/a | yes (unsuffixed literal `.27`) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:78`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L78) | `area_function` | `std::pow` | n/a | yes (unsuffixed literal `.27`) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:79`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L79) | `area_function` | `std::pow` | n/a | yes (`A` declared double in file) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:79`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L79) | `area_function` | `std::pow` | n/a | yes (unsuffixed literal `.3`) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:81`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L81) | `area_function` | `std::pow` | n/a | yes (`A` declared double in file) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:81`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L81) | `area_function` | `std::pow` | n/a | yes (unsuffixed literal `.22`) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:82`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L82) | `area_function` | `std::pow` | n/a | yes (unsuffixed literal `.76`) | function `area_function` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:87`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L87) | `tube_m22` | `std::cos` | n/a | not evident | function `tube_m22` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:87`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L87) | `tube_m22` | `std::sin` | n/a | not evident | function `tube_m22` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:94`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L94) | `tube_m22` | `std::cos` | n/a | not evident | function `tube_m22` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:94`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L94) | `tube_m22` | `std::sin` | n/a | not evident | function `tube_m22` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:94`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L94) | `tube_m22` | `std::sqrt` | n/a | yes (`A` declared double in file) | function `tube_m22` is not named from process/event/reset in this folder |
| [`modules/guttr/guttr/tables.h:157`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/guttr/guttr/tables.h#L157) | `build` | `std::cos` | n/a | yes (unsuffixed literal `.7`) | function `build` is not named from process/event/reset in this folder |
| [`modules/limiter/dsp.h:39`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/limiter/dsp.h#L39) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/macro_oscillator/resampler.h:42`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/macro_oscillator/resampler.h#L42) | `prepare` | `std::sin` | n/a | yes (unsuffixed literal `2.`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/macro_oscillator/resampler.h:44`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/macro_oscillator/resampler.h#L44) | `prepare` | `std::cos` | n/a | yes (`window_phase` declared double in file) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/macro_oscillator/resampler.h:45`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/macro_oscillator/resampler.h#L45) | `prepare` | `std::cos` | n/a | yes (unsuffixed literal `2.`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/macro_oscillator/resampler.h:46`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/macro_oscillator/resampler.h#L46) | `prepare` | `std::cos` | n/a | yes (unsuffixed literal `3.`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/mix_filter/dsp.h:31`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/mix_filter/dsp.h#L31) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/quad_vca/dsp.h:40`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/quad_vca/dsp.h#L40) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/quad_vca/dsp.h:44`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/quad_vca/dsp.h#L44) | `prepare` | `std::pow` | n/a | yes (`ratio` declared double in file) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/quad_vca/dsp.h:45`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/quad_vca/dsp.h#L45) | `prepare` | `std::tan` | n/a | yes (unsuffixed literal `3.14159265358979323846`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/quad_vca/dsp.h:46`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/quad_vca/dsp.h#L46) | `prepare` | `std::pow` | n/a | yes (unsuffixed literal `25.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/quad_vca/dsp.h:47`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/quad_vca/dsp.h#L47) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/resonator/dsp.h:54`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/resonator/dsp.h#L54) | `prepare` | `std::exp` | n/a | not evident | function `prepare` is not named from process/event/reset in this folder |
| [`modules/saturator/dsp.h:63`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L63) | `prepare` | `std::sqrt` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/saturator/dsp.h:64`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L64) | `prepare` | `std::sin` | n/a | yes (unsuffixed literal `2.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/saturator/dsp.h:72`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L72) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/saturator/dsp.h:74`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/saturator/dsp.h#L74) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `2.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/spectral/dsp.h:86`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L86) | `prepare` | `std::cos` | n/a | yes (unsuffixed literal `6.283185307179586`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/spectral/dsp.h:105`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L105) | `prepare` | `std::log` | n/a | yes (unsuffixed literal `12000.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/spectral/dsp.h:108`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/dsp.h#L108) | `prepare` | `std::log` | n/a | yes (`f` declared double in file) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/spectral/fft.h:36`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/fft.h#L36) | `init` | `std::cos` | n/a | yes (`double` in argument) | function `init` is not named from process/event/reset in this folder |
| [`modules/spectral/fft.h:37`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/spectral/fft.h#L37) | `init` | `std::sin` | n/a | yes (`double` in argument) | function `init` is not named from process/event/reset in this folder |
| [`modules/stereo_tool/dsp.h:32`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/stereo_tool/dsp.h#L32) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.0`) | function `prepare` is not named from process/event/reset in this folder |
| [`modules/transient_shaper/dsp.h:35`](https://github.com/kalharbi11/wirescape-lab/blob/704914953cb1a97b17a642280539bda444f83e8c/modules/transient_shaper/dsp.h#L35) | `prepare` | `std::exp` | n/a | yes (unsuffixed literal `1.`) | function `prepare` is not named from process/event/reset in this folder |
