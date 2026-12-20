<!-- SPDX-License-Identifier: GPL-3.0-only -->
# M1 r2 S0 — actual sidecar snapshot provenance

**Source capture:** `facts/device/results/pi5/2026-11-14-cd9a6a5-device-off/compare-null/engine-protocol.ndjson`,
lab commit `cd9a6a5d447bf6c078df0c9b9f9f5df869e71ff2`, 2026-11-14 ET,
Linux ARM64 Pi 5, **null-sink process / no physical audio or MIDI device**.
Source `manifest.json`: `engine_hello_validated: true`, `mode: null_sink_process`,
`measured: false`. All captured message fields are actual sidecar protocol output,
not a synthetic catalogue. The snapshot source precedes M1 S0; comparing against
the current implementation is intended to detect changes to I7, not update expected bytes.

| Test fixture | Exact source, byte selection, test control |
| --- | --- |
| `s0_catalogue.ndjson` | Original first-line `hello.catalogue` JSON *raw byte range* from the full on-wire `hello`, plus terminal newline; 34 complete modules, ports and parameters. No key sorting, rounding, filtering or object reconstruction. The production `nlohmann::json::dump()` serializer must reproduce those bytes exactly. |
| `s0_status.ndjson` | Original **entire** first `status` wire message (line 4); the **only** reference change is replacing its random `session` value `2051839750-298415007150` with the explicitly fixed test-only session token `s0-fixture-session`. No field is stripped or normalized. Every other byte, including `gen`, full audio/MIDI/OSC status and numeric spellings, is retained verbatim. |
| `s0_setparam_request.ndjson` | Pinned test-created strict protocol request `setParam(moduleId=9,paramId=frequency,value=440)` after adding the native `essentials.vco` node at id 9. This is a deterministic test input, not claimed to be a historical Pi capture. |
| `s0_setparam_reply.ndjson` | Pinned complete `Session::reply` serialization for the preceding real control request at generation 1, with the same fixed test-only session token. Initially derived from `native/sidecar/session.cpp::Session::reply`; only a successful hosted `abi2_sidecar_snapshot_tests` verifies it as *actual emitted serializer bytes*. No production device/protocol path is altered. |

**Test-only determinism:** `native/CMakeLists.txt` generates a separate
`s0_snapshot_session.cpp` into the **build directory** from the current
`native/sidecar/session.cpp`. The sole behavioral substitution is the constructor's
`token_ = std::to_string(random()) + "-" + std::to_string(app_engine_clock_ns());`
to `token_ = "s0-fixture-session";`; the test-only binary also pins
`WIRESCAPE_ENGINE_SHA` to `s0-fixture-build`. Its relative include path
is adjusted for the generated file's binary-directory location. Neither the
product sidecar nor its parser, JSON encoder, catalogue, IDs or protocol changes.
There is **no output normalization**: `snapshot_tests.cpp` compares literal
`Json::dump() + "\\n"` from the real `Session` implementation to every
fixture byte. The actual sidecar transport uses that same `Json::dump()`.
Snapshot mismatches fail; no test automatically regenerates expected data.

**Device policy:** tests run at `--null-audio` equivalent with audio,
MIDI and LAN disabled; no hardware, OSC network bind or localhost client is
needed. No physical/timestamp measurements are inferred. The complete
status message is sampled before starting the null sink to keep input state
deterministic; the parameter round trip starts only the in-process null sink.
The status case, not the nondeterministic telemetry `time` field, satisfies
S0's permitted "one meter/status message" alternative.

**Future I7/I8 review:** changing any byte requires a review of the exact
protocol/catalogue difference and source provenance. The historical capture is
not a golden oracle for performance or musical sound; it is a byte tripwire.
JSON/NDJSON files deliberately have no embedded license comment because
adding one would corrupt the original protocol bytes; this provenance file
carries their GPL-3.0-only SPDX statement.

**Reviewed byte changes since capture:**
- TR1h (#740, 0008 decision 2): `s0_status.ndjson` gains exactly one key,
  `status.transport = {"beat":0.0,"bpm":120.0,"playing":true}` (the default
  host transport, sorted after `osc`). No other byte changes.
- PROMO Macro (#832): `s0_catalogue.ndjson` 61380 -> 63555 bytes, sha256
  `4f06fcc8dffc72b8ae475c08662033ffe1d8ac781c28a6ba012f55dc1e4cdcd9`; pure
  insertion of `essentials.macro` (38 -> 39 modules, the others byte-identical and
  in order). Architect review on #832.
- M8-1b J4 (#993, A175): `s0_catalogue.ndjson` 69530 -> 69720 bytes, sha256
  `f54c7691a528ddcd1aedab5e2fa6e73ba762fffb46c759a343bb69580eec0a74`; pure
  insertion of the `readouts` array in `example.step_sequencer`, no other byte
  changes. Architect ruling A175.
- M8-1b J5 (#994, A175): `s0_catalogue.ndjson` 69720 -> 70407 bytes, sha256
  `ad04a00e540412934c5cb24214cd36b4561e9de3ae06f636291b92e33e833a76`; pure
  insertion of the seven-entry `readouts` array in `guttr`, no other byte
  changes. Architect ruling A175.
- P6 flag batch A (#1414, A251): `s0_catalogue.ndjson` 79790 -> 79710 bytes, sha256
  `265fad2bff10f29cc417f97ff2a265f8bbe6774eedd75d0985c1ccbe49540db8`; 39 parameter
  `modulatable` false -> true flips (0024 §4.6; chord 8, cv_to_notes 1, groove 10,
  midi.to_cv 3, notes_to_cv 0, quantizer 16, host.keyboard 1, midi.in 0) and 8 `category`
  values falling back to `"Native"` (chord, cv_to_notes, groove, host.keyboard, midi.in,
  midi.to_cv, notes_to_cv, quantizer). A251, no other byte.
- SIDECAR-CAT (#1422, A251): `s0_catalogue.ndjson` 79710 -> 79770 bytes, sha256
  `cf0832f1a739bc4d8123f7f32203861158f2fe8891796d23e22035458f1a382f`; the 15 `category`
  values that were `"Native"` now come from each module folder's `presentation.json`
  (`native/CMakeLists.txt` reads them first, then the stock sidecar): essentials.adsr
  Native -> Envelope, essentials.chord -> Pitch, essentials.clock_divmult -> Timing,
  essentials.cv_to_notes -> MIDI / control, essentials.function_envelope -> Envelope,
  essentials.macro -> Utility, essentials.notes_to_cv -> MIDI / control,
  essentials.quantizer -> Pitch, essentials.random -> Random / control, guttr -> Instrument,
  host.keyboard -> MIDI / control, midi.in -> MIDI / control, midi.to_cv -> MIDI / control,
  sequencing.groove -> Sequencer, sequencing.rhythm_lanes -> Timing. No other byte changes.
- P7 flag batch B (#1451, A257): `s0_catalogue.ndjson` 79770 -> 79760 bytes, sha256
  `ce8559a1e651db2eebcfe5e62f2401d32cceaced023bda607ef408cd71611f04`; 10 parameter
  `modulatable` false -> true flips (essentials.quad_vca 4: mode1-mode4; fx.delay 2: division,
  mode; fx.reverb 1: freeze; sound.spectral 3: curve, pitch, phase). No `category` change.
  A257, no other byte.
- MIX-0 mixing set scaffold (#1459, A260): `s0_catalogue.ndjson` 79760 -> 92090 bytes, sha256
  `250a731d83455258db4eebef8bdbd609fcae0a3a53c89cf926f4e0782fa38d4f`; nine IDs added
  (essentials.eq, compressor, limiter, gate, saturator, stereo_tool, envelope_follower,
  mix_filter, transient_shaper). A260, no other change.

- P7b chaos_lite promotion (#1472, A257/A251): `s0_catalogue.ndjson` 92090 -> 92085 bytes, sha256
  `40f85fa6f13fe8f1d7870e14cb51eae0875b9bd704f912d508f840489aa209c8`; 5 parameter
  `modulatable` false -> true flips (essentials.chaos_lite: octave_a, octave_b, route,
  lfo_target, lfo_shape). No `category` change. A251, no other byte.
- LOGIC-0 logic set scaffold (#1531, A274): `s0_catalogue.ndjson` 92085 -> 96437 bytes, sha256
  `55dc21b2c49947b1af6a8e01bc2e076b68f262ba7d49613f2a774adea64a9f19`; six IDs added
  (essentials.compare, logic, min_max, arithmetic, sample_hold, ab_switch). A274, no other change.
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 96437 -> 97386 bytes, sha256
  `79d85c61ff52d567df1e9849a5bbf2fd713f881bfd7eb7deb369004bfbc4aea9`; one workshop ID added
  (essentials.quad_pan). No other change.
- Workshop eq-presets (local only, lab upgrade candidate): `s0_catalogue.ndjson` 97386 -> 97384 bytes, sha256
  `3ab17ac5233cfacf4328f7c99d3b7be776e814cc2c3be50846a98f5a461d93c3`; essentials.mix_filter `lp_freq`
  minimum 1000.0 -> 40.0. No other change.
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 97384 -> 101075 bytes, sha256
  `b421dfdbef30d6cdb9a36ecc019dd2f9577609438ff36ba5bbeed6bc9ca990a2`; one workshop ID added
  (essentials.multi_output). No other change.
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 101075 -> 104110 bytes, sha256
  `0a7eef089b1d32f73c48dc6861f69c041485e0fdbf8e808913550ed7305193d5`; chord-ui: `essentials.chord`
  gains 19 appended parameters (`mode`, `c0..c11`, `inversion`, `voicing`, `octave`, `key`, `scale`,
  `size`) and a four-entry `readouts` array. The other 59 modules are byte-identical. Captured from the
  Release engine's `hello.catalogue` (`app/local/chord_check.py --write-s0`).
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 104110 -> 104396 bytes, sha256
  `734601342eec3ed7117ac4513971e13df97cafae11a16a60f6d185aaf8c5322d`; batch `batch/modules-1` merge:
  `essentials.quantizer` gains its quantizer-ui `readouts` array (`note`, `mask`, `in`). No other change.
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 104396 -> 106958 bytes, sha256
  `e3f7509fd64cf99b8d60b65b155485481301e3f11f97db555d888d899ee107c3`; batch `batch/modules-1` merge of
  texture-cloud: one workshop ID added (`ports.texture_cloud`); chord-ui and quantizer-ui entries above
  unchanged, the other modules byte-identical. Captured from the merged Release engine's `hello.catalogue`.
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 106958 -> 106958 bytes, sha256
  `e74a5d7ace1f8314d5018a162e1502412888e1955b815de7a1220303357fdf0d`; texture-cloud shimmer:
  `ports.texture_cloud` `mode` maximum 3.0 -> 4.0 (mode 4, Shimmer). No other change. Captured from the
  Release engine's `hello.catalogue` (`app/local/texture_cloud_check.py --write-s0`).
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 106958 -> 111671 bytes, sha256
  `77734a92e9fe1dba9dfb1d7f8ef377fe2b4b66b02d17d76b688157a16008ee55`; random-sampler: one workshop ID
  added (`ports.random_sampler`); the other modules byte-identical. Captured from the Release engine's
  `hello.catalogue` (`app/local/random_sampler_check.py --write-s0`).
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 111671 -> 113665 bytes, sha256
  `b9cb6cbea06c9cf223c9e07859d5b1fc71a40d7d9c2971472404f8dae2c9cc2b`; modal-resonator: one workshop ID
  added (`ports.modal_resonator`); the other modules byte-identical. Captured from the Release engine's
  `hello.catalogue` (`app/local/modal_resonator_check.py --write-s0`).
- Workshop (local only, not upstream): `s0_catalogue.ndjson` 113665 -> 117898 bytes, sha256
  `1339d9037bd83c3cfe44c0eee8734771183bc3d0df0f8ad6d686cf1ef56d99f1`; modal-voice (Stages 1 and 2): one
  workshop ID added (`ports.modal_voice`, 22 parameters); the other modules byte-identical. Captured from the
  Release engine's `hello.catalogue` (`app/local/modal_voice_check.py --write-s0`).
- Workshop shape-lfo (local only, not upstream): `s0_catalogue.ndjson` 117898 -> 121202 bytes, sha256
  `3fdda72bf5e3a7af0f7b8941a6835fddaea59f4eff7986b3a83ca636c9dddc51`; one workshop ID added
  (`essentials.shape_lfo`); the other modules byte-identical. Regenerated from the Release engine's `hello.catalogue` after merging `batch/modules-1`.
- Workshop glue (local only, not upstream): `s0_catalogue.ndjson` 121214 -> 123590 bytes, sha256
  `bf2664607204304d745883b33a6e20eca12296869fedc009d994f1730fd5df09`; one workshop ID added
  (`essentials.glue`); the other modules byte-identical. Captured from the Release engine's `hello.catalogue`
  (`app/local/glue_check.py --write-s0`).
- Workshop ember (local only, not upstream): `s0_catalogue.ndjson` 121214 -> 124739 bytes, sha256
  `3d67758cd88f16f11318d4ca85d0966d64eb15e4e4eb6ad0dcf88d798e4defef`; one workshop ID added (`essentials.ember`);
  the other modules byte-identical. Captured from the Release engine's `hello.catalogue` (`app/local/ember_check.py --write-s0`).

Signed: gpt-builder4, 2026-11-16
- Workshop batch/modules-2 (glue + ember, after the lab base 02fe15d keywords update): `s0_catalogue.ndjson` -> 127115 bytes,
  sha256 `88c786431ae513592b50efdbdce3259e01ba244be19795b0727c5d4060d48fbc`; exactly `essentials.glue` and `essentials.ember`
  added vs `main`, every other module identical. Captured with `app/local/glue_check.py --write-s0`.
- Workshop lush-reverb (local only, not upstream): `s0_catalogue.ndjson` -> 130251 bytes, sha256
  `bd543e80ff32f991227f6e536b42990c332c1b755b318e0f796bdfcc4aaf0ccd`; one workshop ID added (`essentials.lush_reverb`).
  Captured from the Release engine's `hello.catalogue` (`app/local/lush_reverb_check.py <engine> --write-s0 <file>`).
- Workshop tape (after lush-reverb): `s0_catalogue.ndjson` 130251 -> 135076 bytes, sha256
  `9b474eec29827a342c5aa3bcfbeb88c54a07021cf619c37d669d88988f0e9bb3`; one workshop ID added (`essentials.tape`);
  every other module identical. Captured from the Release engine's `hello.catalogue` (`app/local/tape_check.py --write-s0`).
- Workshop sound-field (local only, not upstream): `s0_catalogue.ndjson` -> 146196 bytes, sha256
  `ef4207c2207bef6f64bd230f0e352f60b0ce607a1f3edc47e439d800ff66a98c`; one workshop ID added (`essentials.sound_field`).
  Captured from the Release engine's `hello.catalogue` (`app/local/sound_field_check.py --write-s0`).
- Workshop ensemble (local only, not upstream): `s0_catalogue.ndjson` 146196 -> 148232 bytes, sha256
  `12d9bfd04664635d51178934a10d1aa1cf920a44d8662eb06ee1884ef9f8a6d7`; exactly `essentials.ensemble` added, every other module identical.
  Captured with `app/local/ensemble_check.py --write-s0`.
- Workshop spectral-blur (local only, not upstream): `s0_catalogue.ndjson` 148232 -> 149946 bytes, sha256
  `f102c21e8d54789a42df8344fa89688265669a1a3962444be6a0bd1a15145d90`; exactly `fx.spectral_blur` added, every other module identical.
  Captured with `app/local/spectral_blur_check.py <engine> --write-s0 <file>`.
- Workshop channel-mixer (local only, not upstream): `s0_catalogue.ndjson` 149946 -> 156452 bytes, sha256
  `a318a900adc4a805c70a775c8bb2663ae0360045a1863c233dc40e4391964ee9`; exactly `essentials.channel_mixer` added, every other module identical.
  Captured with `app/local/channel_mixer_check.py <engine> --write-s0 <file>`.
- Workshop sound-field and shape-lfo (local only, not upstream): `s0_catalogue.ndjson` 156452 -> 156857 bytes, sha256
  `34301347bda24db7c0fd28697137b7af22261c284b1b9dcea8a01ed1173e23eb`; only `essentials.sound_field` (`play`, `level_cv`) and `essentials.shape_lfo` (`slow`, longer cycle readout) changed.
  Captured with `app/local/sound_field_check.py <engine> --write-s0 <file>`.
- Workshop limiter-vca (local only, not upstream): `s0_catalogue.ndjson` 156857 -> 157742 bytes, sha256
  `15b8a077672f15d130d8c7d276c4ba75aa9666020fa9f76e18ca546a90441c52`; only `essentials.limiter` (five readouts) and `essentials.vca` (CV 1 name, `cv2`, two parameters) changed.
  Captured with `app/local/limiter_vca_check.py <engine> --write-s0 <file>`.
- Workshop multi-filter (local only, not upstream): `s0_catalogue.ndjson` 157754 -> 159630 bytes, sha256
  `f8b6bee40373902cf31518759e5a66794ff7a32e107aea4db4fae41e8541d542`; exactly `essentials.multi_filter` added, every other module identical.
  Captured with `app/local/multi_filter_check.py <engine> --write-s0 <file>`.
- Workshop lpg (local only, not upstream): `s0_catalogue.ndjson` 159630 -> 160034 bytes, sha256
  `ab92d8ffe4b31a30bb7452e856808dc743038b1c11dad8fc4dd09b157651e49b`; only `essentials.vca` (version 3, `strike`, `mode`, `decay`) changed (Quad VCA's version is not in S0).
  Captured with `app/local/lpg_check.py <engine> --write-s0 <file>`.
- Workshop vco-upgrade (local only, lab upgrade candidate): `s0_catalogue.ndjson` 160046 -> 162394 bytes, sha256
  `7fb9494dab451407d86520987220fd3c18c8f5190586b2f40ab4e7747ba0c3a5` (on top of lpg); `essentials.vco` version 2 -> 3 gains
  3 appended inputs (`sync`, `lin_fm`, `exp_fm`), 6 appended outputs (`sine`, `triangle`, `saw`, `square`,
  `even`, `sub`) and 9 appended parameters (`octave`, `fine`, `wave`, `pulse_width`, `sub`, `sub_octave`,
  `lin_fm_depth`, `exp_fm_depth`, `drift`). The other modules are byte-identical. Captured from the Release
  engine's `hello.catalogue` (`app/local/vco_check.py --write-s0`).
- Workshop wavefolder (local only, not upstream): `s0_catalogue.ndjson` 162394 -> 163702 bytes, sha256
  `df1a96c0f3cb34086a82a4f9b4d5f09fbc87f8aed28cf072ac3e743c27da577e` (on top of lpg and vco-upgrade); exactly `essentials.wavefolder` added, every other module identical.
  Captured with `app/local/wavefolder_check.py <engine> --write-s0 <file>`.
- Workshop wavefolder core2-ready (local only): 163702 -> 163703 bytes, sha256
  `b0ee78bfa780f36f161b83574346b9055e2341ea6d2828c9ec98b8b33458e5ae`; only `essentials.wavefolder` `mode` changed
  (`modulatable` true -> false: core2 makes stepped parameters non-modulatable). Same capture command.
- Workshop fm-voice (local only, not upstream): `s0_catalogue.ndjson` 159630 -> 162153 bytes, sha256
  `2a6bbeb227e5597663728415d51eab68732a90577feff41463f3dd66814e6086`; exactly `essentials.fm_voice` added, every other module identical.
  Captured with `app/local/fm_voice_check.py <engine> --write-s0 <file>`.
- Workshop acid-voice (local only, not upstream): `s0_catalogue.ndjson` 162165 -> 165506 bytes, sha256
  `29c750205179e26f02a762b631b7e71a8fd6846c7e81861d2cac3772dd87af87`; exactly `essentials.acid_voice` added, every other module identical.
  Captured with `app/local/fm_voice_check.py <engine> --write-s0 <file>` (any module check script with that flag works).
- Workshop batch/modules-3 integration (local only): after merging main (fm-voice, acid-voice) into the batch with lpg, vco-upgrade and wavefolder, s0_catalogue.ndjson regenerated 165506 -> 169579 bytes, sha256 `1037e42e964242a6a48391f74aef97b8745db895932d5fe7f395f33b201229fa` (a different hash from the per-item lines above, which each applied to a different base); adds the lpg, vco-upgrade and wavefolder changes on top of main's. Captured with `app/local/wavefolder_check.py <engine> --write-s0 <file>`.
- Workshop sequencer (local only, not upstream): `s0_catalogue.ndjson` 169579 -> 175086 bytes, sha256
  `01df23f08db45a143adb010e8bb2b44d9b51fe6dc3051482588da5bf4e9fded8`; exactly `essentials.sequencer` added, every other module identical.
  Captured with `app/local/sequencer_check.py <engine> --write-s0 <file>`.
- Workshop drum-module (local only, not upstream): `s0_catalogue.ndjson` 165506 -> 187149 bytes, sha256
  `b69e5b7f0b272f859c86b93507419b685aa74bdbcaa0388769f7b0d3877764f2`; exactly `essentials.drum_machine` added, every other module identical.
  Captured with `app/local/drum_machine_check.py <engine> --write-s0 <file>`.
- Workshop drum-module pane (local only, not upstream): `s0_catalogue.ndjson` 187149 -> 187933 bytes, sha256
  `0ce3f9ef55d1026854728595173d3339a0ee565067ec67f029f3afa93df4fab2`; exactly `essentials.drum_machine` gains its eight `readouts` (kick..m2), every other module identical.
  Captured with `app/local/drum_machine_check.py <engine> --write-s0 <file>`.
- Workshop drum-module merged with main (local only): `s0_catalogue.ndjson` 169579 -> 192006 bytes, sha256
  `130be09e2a10f6d1b519d7e2a10be33fe883c73a77e5a06bba8e3030f572f28c`; exactly `essentials.drum_machine` (with its readouts) added to main's catalogue, every other module identical.
  Captured with `app/local/drum_machine_check.py <engine> --write-s0 <file>`.
- Workshop drum-module merged with main after the sequencer (local only): `s0_catalogue.ndjson` 175086 -> 197513 bytes, sha256
  `80a6931920ed7fb38f6c2b4eeb8f05d1b544850cb4d028cb2ef7f7ebdf01a49d`; exactly `essentials.drum_machine` (with its readouts) added, every other module identical.
  Captured with `app/local/drum_machine_check.py <engine> --write-s0 <file>`.
- Workshop pattern generator (local only, not upstream): `s0_catalogue.ndjson` 197513 -> 200901 bytes, sha256
  `fd21fbbb06ccfa51cc6d4375f8c1d3c1f28a257c3e13129b46a04564e3311b74`; exactly `essentials.pattern_generator` added, every other module identical.
  Captured with `app/local/pattern_generator_check.py <engine> --write-s0 <file>`.
