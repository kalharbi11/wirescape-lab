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

Signed: gpt-builder4, 2026-11-16
