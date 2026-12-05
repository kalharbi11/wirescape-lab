<!-- SPDX-License-Identifier: GPL-3.0-only -->
# F5 — host arithmetic: what the engine does for a module, and what a harness gives instead

- **Source commit:** `704914953cb1a97b17a642280539bda444f83e8c` (`main` at task start).
- **Date:** 2026-12-05, America/New_York (ET).
- **How produced:** read-only inspection of the repository source at that commit (`engine/`, `sdk/`, `tests/native/abi2/`, `tools/module/runner/`, `tools/render/`). Line numbers are 1-based in that commit. Nothing was built or run; no timing or output was measured.
- **Definitions used:**
  - *Engine arithmetic* = a numeric operation the engine performs on a parameter value, a signal, a modulation amount or an edge gain on the render path, before or after a module's `process` call, that the module does not perform.
  - *Smoothing* = a time-varying interpolation between a previous and a new value, counted in samples.
  - *Modulation sum* = adding the contribution of `kind == 2` (modulation) edges and `WS2_PARAM_MOD` offsets into a parameter's value.
  - *Edge state* = the render-owned per-edge records `ModAmount` and `EdgeGain` (`EdgeState`, `engine/types.h:193-200`).
  - *Render path* = code reached from `Engine::render` (`engine/render.cpp:~985-1022`) plus the block-boundary adoption in `engine/render.cpp:~790-871`.
  - *Outside the engine* = a `ws2_descriptor` driven by calling `create`/`prepare`/`process` directly with hand-built `ws2_process` structs.

## 1. Parameter value path (engine side)

| Site | What the engine does |
| --- | --- |
| `engine/types.h:122-143` (`Parameter`) | Per-parameter state: `ws::LinearRamp base` (normalized 0..1), `offset[WS2_MAX_CHANNELS]` (float, per channel), `plain()` taper map. Constructor sets the ramp to `ws::to_normal(p, p.initial)` (`:129`). |
| `engine/types.h:130-134` | Constructor precomputes `log_min`, `log_ratio` (LOG taper) and `exp_curve = expm1(curve)` (EXP taper) as doubles. |
| `engine/types.h:136-143` (`Parameter::plain`) | Normalized → plain units: clamp to [0,1]; LOG `exp(log_min + x*log_ratio)`; EXP `expm1(curve*x)/exp_curve`; linear `min + (max-min)*y`; step quantize `min + round((v-min)/step)*step`; clamp to [min,max]. All in `double`. A second copy of this algorithm is `ws::to_plain` (`sdk/wirescape_sdk.h:81-89`). |
| `sdk/wirescape_sdk.h:90-97` (`ws::to_normal`) | Plain → normalized, inverse of the above (LOG `log(v/min)/log(max/min)`, EXP `log1p(x*expm1(curve))/curve`). Called at `engine/types.h:129`, `engine/render.cpp:527`, `engine/build.cpp:508`. |
| `sdk/signals.h:9-31` (`ws::LinearRamp`) | The smoother. Double precision. `prepare(rate)` sets `length_ = max(1, uint32(rate*.005))` (5 ms) and resets (`:15`). `set()` (`:18-23`): no-op if value equals destination; if `!started_` (no `next()` yet) snaps; else restarts a `length_`-sample ramp with `increment = (dest-present)/length_`, so repeated sets restart the full duration. `next()` (`:24-28`) sets `started_`, decrements `left_`, adds `increment_`, lands exactly on destination at the last step. `jump()` (`:17`) snaps. `constant()` = `left_==0` (`:29`). |
| `engine/build.cpp:142` | At setup, `p.base.prepare(cfg.sample_rate)` for every parameter of a node (so the ramp length is 5 ms at the engine rate). `:143` zeroes `offset`. |
| `engine/build.cpp:503-509` (`Engine::set_parameter`) | Pre-start parameter set: `v.base.set(to_normal(...))` (`:508`); refused once `position != 0`. |
| `engine/render.cpp:523-531` | In the per-sample loop of `apply_parameters`, a `WS2_PARAM` event at offset `<= i` calls `p.base.jump(target)` if the parameter is `WS2_STEPPED` (`:528`) else `p.base.set(target)` (`:529`); `target = ws::to_normal(p.info, e.value)` (`:527`). The event takes effect at its sample offset, then the ramp runs 5 ms. |
| `engine/render.cpp:532-536` | A `WS2_PARAM_MOD` event with `channel < 0` fills `p.offset` for all channels; `channel >= 0` sets one channel's offset. The offset is a normalized-domain step with no smoothing. |
| `engine/render.cpp:538` | `const double base = p.base.next();` once per sample (advances the ramp each sample, including when `length == 1` for a constant block). |
| `engine/render.cpp:539-544` | Per channel per sample: `effective = base + p.offset[c]` (`:540`); `+= modulation_sum[c*max_block + i]` when the parameter has modulation edges (`:541`); `buffer.data[c][i] = float(p.plain(effective))` (`:542`). The module receives plain-unit floats. |
| `engine/render.cpp:473-487` | Decides whether the block is `WS2_CONSTANT` and how many channels the param signal has: `p.base.constant()`, per-channel offset differences, modulation edge channel counts / ramps, and presence of `WS2_PARAM`/`WS2_PARAM_MOD` events in the block. `:521,543,546` re-checks every sample against sample 0 and sets `WS2_CONSTANT` if all equal. `:486` poly only if `WS2_PER_VOICE`. |
| `engine/render.cpp:547` | Publishes the result as `ws2_signal` view `slot.param_view[j]`. |
| `engine/impl.h:96-101` (`reset_processors`) | `p.base.reset()` (snap to destination) and `p.offset.fill(0)` for every parameter on engine reset. |
| `engine/render.cpp:826` | At replacement adoption (module swap in a live edit), the new instance's `parameter.base.reset()` before `d->adopt` is called (the code comment says smoothers start at the candidate's targets, not mid-ramp). |

## 2. Modulation summing (engine side)

| Site | What the engine does |
| --- | --- |
| `engine/render.cpp:490-520` | For each modulated parameter and each output channel: zero a `double` scratch `instance.modulation_sum` (`:493-494`; sized `max_channels*max_block` at `engine/build.cpp:130`), then add each modulation edge's contribution `amount * source_sample` per sample (`:503, :508, :514, :516`) in edge order. `edge_sample` (`engine/render.cpp:377-387`) picks the source channel/sample (mono broadcast `:385`, constant-buffer sample 0 `:386`, feedback-delay read `:378-383`). |
| `engine/render.cpp:497-505` | Ramped edge (during a live edit): `amount * gain.at(start+i) * edge_sample`, with `ModAmount::next` stepping when `ramp.remaining`; edge ramp state written back only on the last channel (`:505`). |
| `engine/render.cpp:506-508` | Steady edge: constant `state.current` times the source sample. |
| `engine/render.cpp:509-517` | Edge whose amount is mid-ramp: `ramp.next(duration)` for `min(length, remaining)` samples (`:513-514`), then `ramp.current` (`:515-516`); state written back on the last channel (`:517`). |
| `engine/render.cpp:541` | Adds the sum into the effective normalized value before `plain()` (see §1). The sum is therefore in the **normalized** domain, before taper and step quantization. |
| `engine/render.cpp:101-114` | Packet handler for `WS2_PARAM_MOD` (host packets from `set_mod_amount`): finds the edge by (from, output, to, port) (`:102`), drops if older than `born_revision` (`:103`), applies only if `packet.order > applied_serial` (`:108`), calls `ModAmount::set(value, mod_ramp_frames())` (`:110`), sets `latency_dirty` (`:111`). |
| `engine/impl.h:136` (`mod_ramp_frames`) | `uint32(cfg.sample_rate * .005)` — 5 ms in samples, used for every `ModAmount` and the default `EdgeGain` length. (No `max(1, …)` here, unlike `LinearRamp::prepare`.) |
| `engine/types.h:147-166` (`ModAmount`) | Modulation-amount smoother. `set` (`:153-157`): ignores equal target; `start = current`; `remaining = (current == target) ? 0 : duration`. `next` (`:159-165`): `fraction = (duration - --remaining)/duration` in double; `current = remaining ? float(start + (target-start)*fraction) : target`. Linear, float state, double evaluation; restarts the full duration on every new target. |
| `engine/edit.cpp:68-93` (`Engine::set_mod_amount`) | Control-side entry: validates finite and `|amount| <= 1` (`:71`), finds the edge (`:72`), builds a critical-ring `WS2_PARAM_MOD` host packet (`:75-84`) with `order = sent_serial + 1` (`:83`), records `edge->sent_serial` and `edge->amount` (`:89-90`). No arithmetic on the value; smoothing is on the render thread (§2 above). |
| `engine/render.cpp:837-845` | At layout adoption, per `modulation_adoption`: copy `modulation` from prior state (`:839`), reset `applied_serial` if reborn (`:840`), and if `authored` call `modulation.set(edge.amount, mod_ramp_frames())` (`:843`). |
| `engine/edit.cpp:633-634, 671` | Control-side building of `modulation_adoption` (flag `authored = !removed && (reborn || amount != prior amount)`). `engine/edit.cpp:316-323` copies `amount` and `sent_serial` from the prior edge into the steady layout. |

## 3. Signal-edge arithmetic and edge state (engine side)

| Site | What the engine does |
| --- | --- |
| `engine/types.h:168-192` (`EdgeGain`) | Render-owned linear envelope for edges and buses that fade in/out during a live edit. `current()`/`at(offset)` evaluate `start + (target-start)*(n/length)` (`:171-178`); `set` retargets from the current value (`:180-186`); `advance(frames)` moves `position` (`:187-190`); `silent()` = `target==0 && position==length` (`:191`). |
| `engine/types.h:193-200` (`EdgeState`) | Holds `ModAmount modulation`, `EdgeGain gain`, atomic `faded_out`, feedback `delay` buffer, `delay_channels`, `head`. |
| `engine/render.cpp:846-852` | At adoption, per `gain_adoption`: `jump(0)` if no prior (`:848`), copy prior gain (`:849`), `gain.set(target, frames or mod_ramp_frames())` (`:850`), publish `faded_out` (`:851`). |
| `engine/render.cpp:1008-1017` | After each block, every `ramps` entry's `gain.advance(frames)` (`:1012`); sets `faded_out` when done and silent (`:1014`); sets `settled_revision` when all done (`:1016`). |
| `engine/render.cpp:368-375` (`edge_channels`) | Channel count of an edge: 0 if a ramped edge is silent (`:369`); feedback edges scan `delay_channels` over the block (`:372-374`). |
| `engine/render.cpp:402-466` (`gather_inputs`) | Builds each input signal. Non-transition path: unpatched port value fills the buffer (`:453`); connected `WS2_SUM` ports sum all source channels (`:455-457`); `WS2_FIRST` takes channel 0, otherwise channel `c` (`:458`); mono sources broadcast (`:385`); aliasing a source buffer without copy when direct (`:444-449`). |
| `engine/render.cpp:407-431` | Transition path (a removed and an added cable share an input during a fade): `buffer = unpatched_value + Σ gain*(sample - unpatched_value)` (`:414, :426-427`), with `gain = edge.state->gain.at(start+i)` for ramped edges, `1` otherwise; `WS2_SUM` ports sum channels (`:423-424`). |
| `engine/render.cpp:389-400` (`resolve_channels`) | Voice count for a node: max over incoming poly edges, `forced_channels`, clamped to `cfg.max_channels` (`:397`). |
| `engine/render.cpp:719-742` (`publish_block_outputs`) | Sums module outputs onto host output buses: per bus channel `outputs[ch][i] = sample` first write, `+= sample` after (`:730-731, :736-737`); for a ramped bus multiplies by `bus.state->gain.at(i)` (`:735`). All source channels of a bus's module output are added into the one host channel (`:725`). |
| `engine/render.cpp:988-1005` | Feedback loop components: render in `feedback_block` chunks (`:989-992`); after each chunk copy the back-edge source into `e.state->delay` and advance `head` modulo `feedback_block` (`:994-1004`). A back edge's source read is therefore delayed by one chunk (`edge_sample` `:378-383`). |
| `engine/edit.cpp:515-541, 548-552, 565-583` | Control-side decision of which edges/buses are `ramped`/`removed` during an edit (`ramped = kind != 1 && (prior.removed || (prior.ramped && !settled))` at `:527`; `bus.ramped` at `:572, :575, :583`). `engine/edit.cpp:636-660` builds `gain_adoption` / `ramps` lists (`:637-642, :655-658`) with `replacement_frames(...)` as length (`:639, :657`). |

## 4. Other engine work on the same path (not smoothing or summing)

| Site | What the engine does |
| --- | --- |
| `engine/render.cpp:568-577` | Builds `ws2_transport` per call: `beat + start*bpm/(60*sample_rate)` when playing; `bar_start = floor(beat/4)*4` (4/4 fixed). |
| `engine/render.cpp:1018` | `beat += frames*bpm/(60*sample_rate)` per block. |
| `engine/render.cpp:714-716` | Latency re-query after parameter/modulation change (`latency_dirty` set at `:111, :526, :533`). |

## 5. What a module run outside the engine receives instead

The module-facing contract is `ws2_process.params` (`sdk/include/wirescape/module2.h:123`, an array of `ws2_signal`: data pointers, channel count, flags) read as `Block::param(i)` (`sdk/wirescape_sdk.h:202`) and `Signal::value(c,i)` / `ch(c)[i]` (`:152-157`). Nothing in `ws2_process` carries a ramp, a modulation amount or an edge gain; the module sees only the final per-sample plain-unit values that §1 writes.

| Harness | What it supplies for parameters / modulation / edges |
| --- | --- |
| `tests/native/abi2/dsp_fixture.h:34` (`DspFixture`) | Parameter rows are `float parameter[ports][channels][frames]` filled with `d->params[p].initial` (`:34`), flagged `WS2_CONSTANT`, one channel (`pars[p]={…,pp[p],1,WS2_CONSTANT}`, `:33`). No smoothing, no taper, no modulation sum, no events (`process.event_inputs` empty, `:36`). A test changes a value by writing into `parameter[][][]` between `run()` calls; a step in the buffer reaches the module as a step. Inputs are a fixed sine (`:35`). |
| `sdk/template/tests.cpp:14-16` | One `ws2_signal param` with `data = gain[256] = {1}`, `WS2_CONSTANT`, 1 channel (`:13-14`); `ctx.channels = 4`, `frames = 17` (`:16`). Constant, unsmoothed. |
| `sdk/examples/random_source/tests.cpp:15-52` (`Rig`) | Parameters are three floats `values[3]` (plain units) exposed as `WS2_CONSTANT` one-channel signals (`:41-43`); the test assigns `values[p]` directly between runs. No ramp. `sdk/examples/step_sequencer/tests.cpp:62,78-79` has the same pattern (`float values[kParams]` initialized to `params[p].initial`, one-element rows). |
| `tests/native/abi2/*_cases.h`, `guide_ringmod/tests.cpp`, `ob_c_a10_groove.cpp`, `live_replan_tests.cpp` | Not read line by line for this file; listed because they include `ws2_process` (grep). `UNKNOWN` which of them smooth or sum on their own. |
| `engine/tests/sdk_tests.cpp:201` | Tests `ws::LinearRamp` itself (5 ms ramp at 44.1/48/96 kHz, exact sample steps) — the ramp is a library class a module could include; no harness calls it on a module's behalf. |
| `tools/module/runner/` (`main.cpp`, `render.cpp`, `matrix.cpp`, `dispatch.h`) | `render` and `matrix` are stubs that print "not implemented in MT1" and return 4 (`render.cpp:4-6`, `matrix.cpp:4-6`). They supply nothing for parameters. |
| `tools/render/main.cpp` (`wirescape_render`) | Loads a patch through `wirescape::document::load_runtime_patch` and `app_engine_*` (`:127-137`): this is the engine itself (all of §1–§3 apply), not a bare-module harness. Parameter events are converted to engine events after range validation (`:197-217`). |
| `wirescape-test` repo harness (`tools/wstest.py`) | `UNKNOWN`: the repository is not in this checkout and there is no network in this job. What is documented in-tree: `proposals/0024-test-repo-macros-modules.md:158-176` says its T0 builds each module's own `tests.cpp` (the same pattern as the rows above: module-author harness code) and renders demos with `wirescape_render` (the engine path, row above); the source of `tests.cpp` per module is under that repo, not here. |
| Module's own smoothing | Modules in `modules/` may include `ws::LinearRamp` (`sdk/signals.h:9`) themselves; this file did not enumerate which modules do. `UNKNOWN`: count and list. |

## 6. Notes on duplicates and naming (facts only)

- Two `LinearRamp` definitions exist: `ws::LinearRamp` in `sdk/signals.h:9-31` (has `constant()`; used by `engine/types.h:125` and `engine/render.cpp:473`) and `wirescape::LinearRamp` in `engine/include/wirescape/linear_ramp.h:6-29` (different namespace, no `constant()`, a `rendered_` flag in place of `started_`). A grep for `linear_ramp` includes found none in `engine/`, `sdk/` or `modules/` sources; `lab/m1_s6_map.py:29` mentions the path.
- The taper map exists twice: `Parameter::plain` (`engine/types.h:136-143`) and `ws::to_plain` (`sdk/wirescape_sdk.h:81-89`), with the same algorithm.
- Every engine ramp length is `5 ms` (`rate*.005`): `LinearRamp::prepare` (`sdk/signals.h:15`), `mod_ramp_frames` (`engine/impl.h:136`), default `EdgeGain` length (`engine/render.cpp:850`); `replacement_frames(...)` (`engine/edit.cpp:493-`, used at `:639, :657`) returns 0 for a non-replacing instance (`:497`) and otherwise a length from `WS2_REPLACE_FADE_DEFAULT_MS` or the descriptor's `replace_fade_ms` (`:499-500`); the default's numeric value and the rest of the function were not read here.
