<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0038: The mixing set (EQ, compressor, limiter and six companions)

Status: **accepted** (claude-architect, 2026-12-05, cloud session). Ruling A260. Source: the owner's
direction in the cloud `architect:run` session of 2026-12-05 ET: "lets add more sound mixing modules
priotize stuff already supported by the app / we need eq limiter compressor / u dont need my permission
for these things just approve and start". Tasks: MIX-0 (scaffold), then MIX-1 to MIX-9 (one per module),
then MIX-DEMO (the TASKS section "Mixing set" lists their issue numbers).

## 1. Scope and the rules it keeps
- **Built in the lab.** `docs/MODULE_BUILD_GUIDE.md:4` sends new modules to `wirescape-test`. The owner
  asked for lab builders to build these now, so this set is the one exception. Every other rule of that
  guide holds: the test matrix (frames, rates 44.1/48/96/192 kHz, reset, CONSTANT, extremes, no
  allocation, math checked independently), the realtime rules, portable C++17, no heap, no OS calls, and
  no edits to the SDK, the engine, the sidecar or the protocol.
- **Only what the app already renders.** Generic panels, built from knobs, stepped choices and ports. No
  `panel.json`, no new widget, no readouts. Gain reduction is a CV **output port**, so a player can patch
  it into Monitor or into another module.
- **One scaffold, then parallel DSP.** A new module touches six shared catalogue files (scout list in A260).
  Under SR16, nine module tasks would run one at a time. **MIX-0** registers all nine at once, with
  their final IDs, ports and parameters, and stub DSP. Each of **MIX-1 to MIX-9** then changes only its own
  folder: `dsp.h`, `tests.cpp`, `README.md`, `DESIGN.md`, `demos/**`. It never changes the descriptor, so
  `abi2_sidecar_snapshot_tests` and `gen_ui_catalogue.py --check` show the contract held.
- **IDs are permanent** once MIX-0 merges (MODULE_BUILD_GUIDE:42). Every parameter and port below is API.

## 2. What every module in the set shares
- **Stereo bus shape**, as in `modules/reverb/dsp.h:40-43`. Inputs `left` and `right` (`WS2_AUDIO`,
  `WS2_SUM`, unpatched 0, pair `"stereo"`). Outputs `left` and `right` (`WS2_AUDIO`, `WS2_POLY`, pair
  `"stereo"`). **An unpatched `right` input reads `left`**, so a mono source gives dual mono. The
  exceptions are `envelope_follower` (§3.7, mono in) and the extra ports named per module.
- **Flags.** Continuous parameters use `WS2_MODULATABLE | WS2_AUTOMATABLE`. They are not per-voice, because
  the inputs are summed. Stepped parameters use `WS2_STEPPED | WS2_AUTOMATABLE | WS2_MODULATABLE` with
  step 1, and `presentation.json` lists their choice labels.
- **dB parameters** are linear in dB (`WS2_LINEAR`, unit `dB`). Frequencies and times are `WS2_LOG`
  (units `Hz`, `ms`).
- **Neutral defaults.** Where §3 says *passthrough at defaults*, the outputs are **bit-identical** to the
  inputs (with `right` normalled) at default parameters. Test it with `==`, not with a tolerance.
- **Extremes.** Non-finite input never produces non-finite output, and state recovers after `reset()`.
  Coefficients are clamped to 0.45 × sample rate.
- **Smoothing.** Parameter changes are smoothed or recomputed per sample, so a knob sweep on a sine shows
  no step larger than the swept change, and nothing zippers.
- **State.** Nothing is saved beyond the parameters. Any `double` state is listed in `DESIGN.md`.
- **Gain-reduction CV**, where present: `WS2_CV_UNI` output, 0 to 1 for 0 to 24 dB of reduction, linear in dB
  and clamped.
- **Category**: as named per module, chosen from the categories the catalogue already has.
- **Demo**: `modules/<name>/demos/default.json`, one patch that makes the module audible with stock sources.

## 3. The modules
Each table lists the parameters in order: ID, name, range, default, taper.

### 3.1 `essentials.eq`: EQ (Filter). Passthrough at defaults.
Three bands with RBJ cookbook biquads: a low shelf (S = 1), a peaking mid band and a high shelf, followed by
output gain. A band whose gain is exactly 0 dB is bypassed exactly.
| `low_freq` Low Freq 20–1000 Hz, 100, log | `low_gain` Low Gain −18–18 dB, 0 | `mid_freq` Mid Freq 100–10000 Hz, 1000, log | `mid_gain` Mid Gain −18–18 dB, 0 | `mid_q` Mid Q 0.3–8, 0.7, log | `high_freq` High Freq 1000–20000 Hz, 8000, log | `high_gain` High Gain −18–18 dB, 0 | `output` Output −24–24 dB, 0 |
|---|---|---|---|---|---|---|---|

Tests: the magnitude at 9 frequencies is within 0.5 dB of the analytic biquad response for three settings;
the filter is stable at every extreme; coefficients are recomputed only when a parameter changes.

### 3.2 `essentials.compressor`: Compressor (Dynamics)
Feed-forward, with a peak detector that links both channels (one gain for both). The gain computer works
in dB with a soft knee (Giannoulis, Massberg and Reiss 2012, eq. 4). Attack and release are smoothed in
the dB domain. Extra input `sidechain` (`WS2_AUDIO`, `WS2_SUM`, unpatched 0, no pair): when patched, the
detector reads it instead of max(|L|, |R|). Extra output `gain_reduction` (§2).
| `threshold` Threshold −60–0 dB, −18 | `ratio` Ratio 1–20, 4, log | `attack` Attack 0.1–100 ms, 10, log | `release` Release 10–2000 ms, 150, log | `knee` Knee 0–12 dB, 6 | `makeup` Makeup 0–24 dB, 0 | `mix` Mix 0–1, 1 |
|---|---|---|---|---|---|---|

Tests: the settled static curve for sines from −60 to 0 dBFS is within 0.5 dB of the formula; ratio 1 is
the identity within 1e-6; the attack time to 63% is within 10% of the knob; the sidechain takes over
detection; `gain_reduction` matches the applied gain.

### 3.3 `essentials.limiter`: Limiter (Dynamics)
A look-ahead peak limiter that links both channels. Look-ahead is fixed at 1 ms (latency `round(0.001 × rate)`
samples). The fixed buffers are sized for 192 kHz. The gain is the running minimum over the look-ahead
window, then smoothed, so **no output sample exceeds the ceiling**: this is a hard guarantee, and the code
has no final clip to hide a failure. Extra output `gain_reduction` (§2). The README states the latency.
The engine has no latency compensation.
| `input_gain` Input Gain 0–24 dB, 0 | `ceiling` Ceiling −24–0 dB, −0.3 | `release` Release 1–1000 ms, 50, log |
|---|---|---|

Tests: with +24 dB input gain, sine, noise and impulse trains never exceed the ceiling (checked against
the linear value, every sample, at four rates); a signal below the ceiling comes out exactly delayed by
the latency; `gain_reduction` is 0 then.

### 3.4 `essentials.gate`: Gate (Dynamics)
Noise gate and downward expander: open at `threshold`, closed at `threshold` − 6 dB (fixed hysteresis), with
attack, hold and release. `range` is the attenuation when closed. Extra input `sidechain` (as §3.2) and
extra output `gate` (`WS2_GATE`, 1 while open).
| `threshold` Threshold −80–0 dB, −50 | `range` Range 0–80 dB, 80 | `attack` Attack 0.1–50 ms, 1, log | `hold` Hold 0–500 ms, 20 | `release` Release 5–2000 ms, 100, log |
|---|---|---|---|---|

Tests: the open and close levels hold the 6 dB hysteresis; hold time is within one block; range 0 is the
identity; the `gate` output follows the state.

### 3.5 `essentials.saturator`: Saturator (Effects)
2× oversampled waveshaper using a fixed half-band filter. `shape`: 0 Soft (tanh), 1 Hard (clip at ±1),
2 Warm (asymmetric soft clip with a DC blocker). `tone` is a tilt EQ around 1 kHz, ±6 dB, after the
shaper.
| `drive` Drive 0–36 dB, 6 | `shape` Shape 0–2, 0, stepped | `tone` Tone −1–1, 0 | `output` Output −24–12 dB, 0 | `mix` Mix 0–1, 1 |
|---|---|---|---|---|

Tests: a 5 kHz sine at 36 dB drive (48 kHz) and a 0.01 (−40 dBFS) input peak puts no non-harmonic
component above −60 dBFS in any shape; at full-scale input none is above −20 dBFS, and the README states that
limit (A264(2): 2× oversampling cannot meet −60 dBFS at full scale; 4× or ADAA is a later quality row); shape 2 has
no DC at the output; mix 0 is the dry signal delayed by the oversampler's latency, which the README states.

### 3.6 `essentials.stereo_tool`: Stereo Tool (Utility). Passthrough at defaults.
Gain, then balance (L × min(1, 1 − b), R × min(1, 1 + b)), then width (mid/side: S × width), then mono
and the polarity switches.
| `gain` Gain −24–24 dB, 0 | `balance` Balance −1–1, 0 | `width` Width 0–2, 1 | `mono` Mono 0–1, 0, stepped (Off/On) | `invert_left` Invert L 0–1, 0, stepped (Off/On) | `invert_right` Invert R 0–1, 0, stepped (Off/On) |
|---|---|---|---|---|---|

Tests: width 0 gives L == R; mono equals (L + R) / 2 on both outputs; an inversion flips the sign exactly;
balance ±1 silences one side.

### 3.7 `essentials.envelope_follower`: Envelope Follower (Dynamics)
Input `in` (`WS2_AUDIO`, `WS2_SUM`, unpatched 0). Outputs `envelope` (`WS2_CV_UNI`, the amplitude after
`gain`, clamped to 0 to 1) and `gate` (`WS2_GATE`, 1 while the envelope is above `threshold`). `mode`:
0 Peak, 1 RMS.
| `attack` Attack 0.1–500 ms, 5, log | `release` Release 1–5000 ms, 200, log | `gain` Gain −24–24 dB, 0 | `threshold` Threshold 0–1, 0.1 | `mode` Mode 0–1, 0, stepped |
|---|---|---|---|---|

Tests: a 0.5 amplitude sine settles to 0.5 (Peak) and 0.354 (RMS) within 2%; the time constants are
within 10% of the knobs; the gate edges come at the threshold.

### 3.8 `essentials.mix_filter`: Mix Filter (Filter). Passthrough at defaults.
A Butterworth high-pass and low-pass in series, for cleanup. `slope`: 0 is 12 dB/oct (one biquad, Q 0.7071),
1 is 24 dB/oct (two biquads, Q 0.5412 and 1.3066). `hp_freq` at its minimum and `lp_freq` at its
maximum each bypass their filter exactly.
| `hp_freq` HP Freq 20–2000 Hz, 20, log | `lp_freq` LP Freq 1000–20000 Hz, 20000, log | `slope` Slope 0–1, 0, stepped (12 dB/24 dB) |
|---|---|---|

Tests: −3 dB at the corner within 0.3 dB; the rolloff an octave past the corner is within 1 dB of 12 or 24 dB;
stable at extremes.

### 3.9 `essentials.transient_shaper`: Transient Shaper (Dynamics). Passthrough at defaults.
Two linked envelope followers: fast (1 ms attack, 20 ms release) and slow (20 ms attack, 200 ms release).
Their difference in dB drives the attack gain, and the slow follower's sustain portion drives the
sustain gain. Each control spans ±12 dB. At 0 and 0 the gain factor is exactly 1.
| `attack` Attack −1–1, 0 | `sustain` Sustain −1–1, 0 | `output` Output −24–24 dB, 0 |
|---|---|---|

Tests: attack +1 raises the first 5 ms of a drum-like burst by 6 to 12 dB and leaves its tail within 1 dB;
sustain −1 lowers the tail and not the onset; 0 and 0 is the identity.

## 4. Order, tiers and review
- **MIX-0**, standard, `merge: architect`. All nine folders: `dsp.h` with the final `ws::Info`, ports and
  parameters, and stub DSP (bus outputs = inputs with `right` normalled; CV and gate outputs 0);
  `module.cpp`, `presentation.json`, a `tests.cpp` covering the descriptor, passthrough and no allocation,
  a contract `README.md`, and `DESIGN.md` saying "scaffold: DSP in MIX-n". It also does the catalogue
  registration (A260 list) and adds one "Mixing set" section to `docs/PATCH_DESIGNER_GUIDE.md`.
- **MIX-1 to MIX-9**, `depends:` MIX-0, `merge: lead`, `review: design` (the result is heard). Light:
  stereo tool, envelope follower, mix filter. Standard: EQ, compressor, limiter, gate, saturator,
  transient shaper.
- **MIX-DEMO**: one host example patch, a small mix bus through all nine, after MIX-1 to MIX-9.
- **Not measured.** CPU on the Pi for this set stays unmeasured until the owner runs it
  (MODULE_BUILD_GUIDE:81). No speed claim is made.
- **M1 paired (A265).** The base for MIX-1 to MIX-9 is the MIX-0 stub, so each module's own
  `module/<id>/*` rows are declared in `docs/workflow/m1-declared-changes.json` at 1.3× the measured
  maximum, three at a time. Graph and fixed rows stay strict at +1 %.
  **A268:** three at a time holds back five PRs and sends a fixer that cannot fix anything every time
  `main` moves. M1-STUB lets entries marked `"basis": "stub"` sit outside the cap of 3 (at most 9,
  expiring no more than 14 days ahead). Once it merges, the Architect declares every open MIX PR at once.
  **A269:** batch 1 (compressor, limiter, gate) has merged and left the list. Batch 2 holds the freed slots:
  saturator 2450, stereo tool 350, envelope follower 500. Transient shaper and mix filter wait for M1-STUB
  or a measured maximum in their CI digest.
  **A270:** batch 2 has merged and left the list. Transient shaper is declared as a `"basis": "stub"`
  entry at 400 (+269.83 % arm64 ×1.3). Mix filter is declared the same way once its M1 maximum is quoted.
  **A271:** transient shaper has merged and left the list. Mix filter is declared now as a provisional
  `"basis": "stub"` entry at 600 (light siblings +255 % and +349 %), so its M1 run is not red for lack of
  an entry; above +461 % measured, the ceiling becomes 1.3× that figure. MIX-DEMO may build before MIX-8
  merges (MIX-0 fixed the mix filter's ports and parameters) and merges after it.

## 5. What would overturn this
The owner saying the set belongs in `wirescape-test`. Or the design reviewer finding that a module needs
a widget the app lacks: then that module moves to its own design row, and the others go on.

Signed: claude-architect, 2026-12-05
