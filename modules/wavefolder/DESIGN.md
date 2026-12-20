<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Wavefolder: design and sources

Original code (GPL-3.0-only). The curves are published circuit models, reimplemented from the equations; no
outside code was copied. Licences were read on 2026-12-17 in each source's own repo or paper page.

## Signal path (per voice)
`in + b_level · in_b` → 4x interpolation (half-band FIRs, 63 then 23 taps) → `x = gain · u + symmetry` →
folding curve with first-order ADAA → DC blocker (5 Hz, folded path only) → `blend` with the dry `u` → 4x
decimation (same FIRs) → `output`. The FIR design is Ember's (`modules/ember/core.h`).

- **Gain:** `gain = 12^fold`. 12x folds a full-scale sine four (Serge) to six times a side.
- **Dry path:** first-order ADAA of a straight line is the average of the last two samples, a half-sample
  delay at 4x. The dry signal is averaged the same way, so wet and dry stay in phase at any `blend`, and
  `blend` 0 is exactly the input through the oversampling filters (tested to 2e-3 against the analytic delay).
- **Latency:** stage A 31 base samples + stage B 5.5 + the ADAA's half sample at 4x (0.125) = 36.625, reported as 37.
- **Why 4x:** at 2x the same test aliased only 14 to 30 dB under the harmonics; 4x gives 38 to 73 dB.
- **Controls:** linear steps across the four 4x samples. A cable on `fold` or `symmetry` is read per sample
  (`WS2_AUDIO_RATE_OK`), so a complex-oscillator style audio-rate timbre modulation works. The module does
  no smoothing of its own: the host already ramps knob moves and modulation (core2's rule, "don't smooth again").
- **Mode change:** the old and new curves run together for 20 ms (smoothstep crossfade), each with its own
  ADAA state. A new request during a crossfade waits for it to end. `mode` is stepped and not modulatable
  (core2: a stepped parameter takes no cable); it can still be automated.
- **Voices that come back:** a voice whose channel disappears and returns carries on from its state, it is
  not reset (core2's rule; tested).
- **Start:** a fresh voice primes its ADAA state, control ramps and DC blocker on its first sample, so a
  voice that starts with `symmetry` set makes no DC step.
- **Sleep:** when both inputs are unpatched or constant zero for 4096 samples and the folded DC tail is under
  -80 dB (about 0.3 s), the output is marked constant 0.

## Tables and ADAA (`dsp/fold.h`)
Each mode's raw circuit curve `g(v)` is memoryless, so a cascade of stages is still one curve of the input.
The tables (`fold::Tables`, about 250 KB) live in memory the host gives the instance
(`memory_requirements`, `WS2_LARGE`) and are built in `prepare` in about 5 ms. No statics, so the kernel works
where core2 and embedded targets forbid writable globals. Every curve is normalised:
- input: `v = x · v₁`, where `v₁` is the first local maximum of `g` on `v > 0` (stored in `kFirstPeak`,
  checked against a numerical search in the kernel tests), so the first fold is at `x = 1` in every mode;
- output: divided by the largest `|g|` over the table, so the largest peak is 1.

`f(x)` is stored on `[-16, 16]` at 1/128 steps (4097 points) and treated as piecewise linear. Its antiderivative
`F` is then exactly piecewise quadratic, integrated outward from `F(0) = 0` in double precision. First-order
ADAA (Parker, Zavalishin, Le Bivic, DAFx-16; Bilbao, Esqueda, Parker, Välimäki, IEEE SPL 2017):
`y = (F(x) − F(x₁)) / (x − x₁)`, or `f((x + x₁)/2)` when `|x − x₁| < 1e-5`. Because `F` is the exact integral
of the stored `f`, the ADAA is consistent with the table (no table-error noise from the division). Beyond
±16, `f` holds its end value and `F` continues as a straight line. One generic method serves all five curves and any future one.

## The curves
1. **West** (Buchla 259 timbre circuit). Esqueda, Pöntynen, Välimäki, Parker, "Virtual Analog Buchla 259
   Wavefolder", DAFx-17, eqs 13-18 (http://dafx17.eca.ed.ac.uk/papers/DAFx17_paper_82.pdf):
   `V_k = G_k·Vin − B_k·sgn(Vin)` when `|Vin| > T_k`, else 0, with
   (G, B, T, mix) = (0.8333, 0.5000, 0.6000, −12.000), (0.3768, 1.1281, 2.9940, −27.777),
   (0.2829, 1.5446, 5.4600, −21.428), (0.5743, 1.0338, 1.8000, 17.647), (0.2673, 1.0907, 4.0800, 36.363);
   `Vout = Σ mix_k·V_k + 5·Vin`. Cross-checked against chowdsp_utils `chowdsp_WestCoastWavefolder.h`
   (Chowdhury-DSP, module `chowdsp_waveshapers`, GPL-3.0): same constants. The paper's fixed 1.33 kHz
   one-pole tone filter is left out (not memoryless; a `tone` control could add it later). The paper used
   BLAMP at 8x; here it is table ADAA at 4x.
2. **Serge.** Esqueda, Pöntynen, Parker, Bilbao, "Virtual Analog Models of the Lockhart and Serge
   Wavefolders", Applied Sciences 7(12):1328, 2017, eq 39
   (https://www.mdpi.com/2076-3417/7/12/1328): `Vout = Vin − 2λ·ηVT·W₀((R₁Is/ηVT)·e^(λVin/ηVT))`,
   λ = sgn(Vin). Here R₁ = 33 kΩ, Is = 2.52 nA, η = 1.752, VT = 25.864 mV (a generic small-signal silicon
   diode: the paper's own table was not checked, so these are workshop values). The paper cascades six stages
   with an ad hoc gain of 4; here **three stages with a gain of 4** (workshop voicing: six made the first fold
   come too early relative to the rest).
3. **Lockhart.** Same paper, eq 28: `Vout = α·Vin − λ·ηVT·W₀(Δ·e^(λβVin))`, α = 2R_L/R, β = (2R_L + R)/(ηVT·R),
   Δ = R_L·Is/(ηVT), with R_L = 7.5 kΩ, R = 15 kΩ (R not re-checked in the paper's table), Is = 1e-17 A, η = 1,
   VT = 25.864 mV. Four stages, gain 1/3 in and 3 between, as in the paper's cascade.
   In both Lambert-W models the `W₀(·)` value at Vin = 0 is subtracted, so the curve passes through 0 without
   the tiny step the closed form has there (it grows to an audible click through a cascade with gain).
   W₀ is evaluated by Halley iteration, in the log domain for large arguments.
4. **Triangle:** ideal linear folding, period 4, `f(x) = x` on [-1, 1].
5. **Sine:** `sin(πx/2)`.

**Considered, not used:**
- Mutable Instruments Warps' FOLD (`pichenettes/eurorack`, MIT for the STM32 code). Its table depends on a
  binary file `timbre.raw` whose origin isn't documented, so it can't be rebuilt from the source alone.
- Surge / sst-waveshapers fold types (GPL-3.0), Befaco and Bogaudio (GPL-3.0-or-later) and SquinkyLabs: not
  needed once the published models were in.
- The Dannysound Timbre kit: no open licence, so the layout idea only.

## Measurements (2026-12-17, the PC, MSVC Release)
- Aliasing (`abi2_wavefolder_tests`): 4.1 kHz full-scale sine, `fold` 1, 48 kHz, non-harmonic energy under
  the harmonics: West 50.9 dB, Serge 69.9, Lockhart 48.7, Triangle 38.3, Sine 73.0. The test requires 35.
- CPU (`app/local/wavefolder/tool`, one `fold::Voice`, full fold): 0.63 to 0.88% of one core per voice;
  16 voices 10 to 14%. Table build in `prepare`: 4.8 ms.
- Curves (`wavefolder_probe`): over `fold` 0..1 a full-scale input folds 4 (Serge) to 6 times a side.
  Small-signal slope at 0: West 0.85, Serge 1.38, Lockhart 1.08, Triangle 1, Sine 1.57.
- End to end: `app/local/wavefolder_check.py` under `--null-audio` (load, live edit with `in_b` and an LFO on
  `fold`, live `setParam`): finite, peaks 0.85 to 1.27. Both demos pass `tools/render/evidence.py`.

## Core2
The module is built to core2's contract (`core2/docs/contract-a.md`, `author-guide.md`), so porting it is a copy:
- **Kernel/adapter split:** `dsp/fold.h` is the kernel (standard library only, brace defaults, no statics,
  no allocation); `dsp.h` is the adapter. Kernel tests include only the kernel.
- **Memory:** the tables come from `s.alloc(..., WS2_LARGE)` in `prepare`; `prepare` fails cleanly if the
  host refuses.
- **State (version 2):** the running DSP state, so a rebuild or crossfade to a new instance continues where
  the old one was: version, sample rate, lane count, then per lane the silence count and `fold::Voice::visit`
  (filter rings, ADAA memory, crossfade, DC blocker, last controls). Only lanes that have run are written (a
  voice is about 3 KB). Loading is all or nothing: it reads into a staging copy in host memory, checks ranges and
  finiteness, and refuses another sample rate. Version 1 (version only) still loads, as a fresh start.
- **Rules followed:** no own smoothing, returning voices continue, stepped `mode` is not modulatable,
  `prepare` under 50 ms, instances independent (tested by rendering two side by side).
- **Trial:** `app/local/wavefolder/core2_trial.sh` builds a core2 module folder from this one: the kernel,
  kernel tests and C6 scenario are copied unchanged; `module.cpp` is `dsp.h` with the core2 SDK include,
  the ID `wirescape.wavefolder` (alias `essentials.wavefolder`, as the VCA did) and mode names through
  `ws::with_options`; `module.json` comes from presentation.json. It then runs core2's module checker,
  the kernel tests and C6 (app module against core2 port, bit for bit). Result 2026-12-17: all four core2
  tests pass (checker: 48 renders, state round-trips, prepare 3.95 ms; C6 bit-identical; bench core2/app 0.999).
- **For the move:** the half-band FIRs are generic and could become a shared core2 `dsp/` helper; Ember has
  the same design.
