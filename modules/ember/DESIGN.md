<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Ember: design

`essentials.ember` is a stereo character box: drive, tone shaping before the nonlinearity, one of eight
circuits, tone shaping after it, a resonant filter, a two-band EQ, an envelope follower that can push drive and
filter, and auto-gain. It follows the architecture of boxes such as the Elektron Analog Heat (circuit, then
filter, then per-circuit EQ, then wet/dry), but the circuits, names and code are our own. Every model and
constant below names the source it comes from. "Ours" marks a choice made here, with the reason.

Code: `core.h` (shapers, ADAA, filters, circuits, oversampler), `engine.h` (signal flow, smoothing, auto-gain),
`dsp.h` (SDK adapter). The DSP has no SDK dependency, so `app/local/ember/tool/` drives the same code for
measurement.

## Signal flow (per side; the sides are linked)

```
in ─┬─ envelope follower (linked peak) ──────────────────────────────┐ env (out port, 0..1)
    │                                                                 │ ±dB to drive, ±oct to cutoff
    └─ 4x up (2 half-band stages) ─┬─ dry: ½-sample average ───────────┼──────────────┐
                                   └─ × drive ─ emphasis tilt ─ CIRCUIT ─ de-emphasis ─ DC block 8 Hz
                                      ─ auto-gain (static table × slow loudness trim) ─ SVF ─ Low/High shelf
                                      ─ width (M/S) ─ mix with dry ─ × output ─ 4x down ─ out
```

- **Order:** the filter and the EQ come after the circuit, and the EQ corners are voiced per circuit. This
  matches the Analog Heat signal flow and its "tailor-made" per-circuit EQ (Analog Heat user manual OS1.21C
  §4 and §5.3; Tape Op's MKII review confirms distortion → filter → EQ).
- **Mix in the oversampled domain:** the dry signal goes through the same up/down filters plus a
  half-sample average that matches the ADAA's half-sample delay, so wet and dry stay phase-aligned at any mix
  (ours; the same idea as `essentials.saturator`'s dry-path alignment, done at 4x).
- **Latency:** 37 frames reported at every sample rate (stage A 63 taps = 31 base frames for up plus down,
  stage B 23 taps = 5.5 frames, ADAA 0.125 frame; true group delay 36.625, rounded).

## Anti-aliasing

- **4x polyphase half-band oversampling,** two stages (63 and 23 taps, Kaiser β = 8 windowed sinc, the same
  design `essentials.saturator` uses for its single 47-tap stage), SIMD dot products via `sdk/simd.h`.
- **First-order ADAA on every shaper** (Parker, Zavalishin & Le Bivic, "Reducing the aliasing of nonlinear
  waveshaping using continuous-time convolution", DAFx-16; Bilbao, Esqueda, Parker & Välimäki,
  "Antiderivative antialiasing for memoryless nonlinearities", IEEE SPL 24(7), 2017). Evaluated in double,
  because F ≈ v²/2 loses digits to cancellation at high drive (the circuit survey's point; Chowdhury's ADAA
  notebook https://ccrma.stanford.edu/~jatin/Notebooks/adaa.html). Ill-conditioned steps fall back to
  f(midpoint), as in Faust `aanl.lib` `ADAA1` (which uses EPS 0.001; we use 1e-6 relative).
- **Time-varying drive and bias go before the shaper,** and the shaper stays fixed, so ADAA differences the
  driven signal (the survey's recommendation, after Bilbao et al.).
- Why 4x and ADAA together: with 2x the worst alias of a 5 kHz full-scale sine at drive 36 dB was -30 to -56
  dBFS across circuits, with 4x it is -45 to -79 (measured, `app/local/ember`). 2x remains a compile option
  (`EMBER_OS=2`, latency 31) for a cheaper build.

## The eight circuits

Each circuit is: circuit pre-network → shaper (ADAA) → circuit post-network. Pre/post emphasis pairs are exact
inverses (bilinear first-order shelves, `OnePole::inverse`), so at low level a circuit sounds like its voicing
only, and the emphasis only shows once the shaper bends. The small-signal slope at the operating point is
normalised to 1 (except Fuzz and Fold), so drive means "how far into the curve". **Character** (0..1) is one
per-circuit control, listed below.

| # | Circuit | Shaper f(v) and F(v) | Pre / post networks | Character | Source |
|---|---|---|---|---|---|
| 0 | Clean | soft cubic, knee 2.25, ceiling 1.5 (F: v²/2 − v⁴/(12c²), linear tails) | none | bias 0..0.35 (adds 2nd harmonic) | Faust `aa.cubic1`, scaled; Analog Heat "Clean Boost" is the role |
| 1 | Tape | algebraic sigmoid v/√(1+v²) (F: √(1+v²) − 1) | record high-shelf pre-emphasis, corner 4.55 → 2.27 kHz (IEC 35 µs → 70 µs), +8..+14 dB; exact inverse after; head bump peaking 95 → 55 Hz, Q 1.1, +1.5..+3 dB; gap-loss LP 19 → 12 kHz | slower tape: lower corner, more emphasis, bigger bump, darker | Faust `aa.sinarctan`; IEC/NAB time constants (circuit survey); cheap emphasis model instead of Jiles-Atherton (Chowdhury, "Real-time physical modelling for analog tape machines", DAFx-19, judged over budget); head bump and HF softening after Airwindows ToTape6 |
| 2 | Iron | tanh (F: log cosh, overflow-safe form) | low-shelf pre-emphasis at 110 Hz, +6..+18 dB, exact inverse after; LP 18 kHz; bias 0.06 | more low-end weighting | flux ∝ ∫V, so transformer saturation rises toward the bass (circuit survey; Holters & Zölzer, DAFx-16, for the full JA model we did not use); Faust `aa.tanh1` |
| 3 | Tube | asymmetric tanh: a = 0.6 on the positive (grid-conduction) side, b = 2.2 on the cutoff side; bias 0.15..0.6 | partially bypassed cathode as a −6 dB low shelf at 150 Hz with its inverse; Miller LP 12 kHz; grid-conduction "blocking": positive swings charge a follower (1 ms attack, 60 ms release) that pushes the bias negative by 0.05..0.3 | bias and blocking depth | Koren triode equations judged too costly, so a static asymmetric curve plus a tracking bias, as the survey recommends (Pakarinen & Yeh, "A review of digital techniques for modeling vacuum-tube guitar amplifiers", CMJ 33(2), 2009; Koren, normankoren.com); cathode and Miller values from the survey's 12AX7-stage arithmetic |
| 4 | Diode | asinh (diode pair in op-amp feedback; F: v·asinh v − √(1+v²) + 1) | TS-style: the gain leg high-passed at 720 Hz (4.7 kΩ / 47 nF) and low-passed at 6 kHz (feedback capacitor), clipped, then added to the clean low band (x + clip(HP(x))); tone LP 700 Hz → 9.9 kHz | tone | Yeh, Abel & Smith, "Simplified, physically-informed models of distortion and overdrive guitar effects pedals", DAFx-07; Yeh, PhD thesis (CCRMA 2009); TS808 component values from the survey |
| 5 | Clip | asymmetric hard clip at +1 / −(1 − 0.6c) (F: piecewise v²/2 and linear tails) | op-amp slew LP 14 kHz | asymmetry | Faust `aa.hardclip` |
| 6 | Fuzz | tanh above 0, c·(e^(v/c) − 1) below (cutoff floor at −c, c = 0.5) (F: log cosh / c²·expm1(v/c) − c·v) | +18 dB fixed gain; input coupling HP 80 Hz; LP 5 kHz; bias 0..−0.45 (toward the floor: gating, sputter) | starve | behavioural fuzz model and its antiderivative from the survey (after Holmes, Holters & van Walstijn, DAFx-17) |
| 7 | Fold | sin(v) blended with abs(sin v) (F: 1 − cos v; the rectified fold is integrated piecewise per half-period) | HP 30 Hz; LP 8 kHz; the folder takes half the drive in dB | 0 = fold, 1 = rectified fold (octave up) | Esqueda, Pöntynen, Parker & Bilbao, "Virtual analog models of the Lockhart and Serge wavefolders", Applied Sciences 7(12), 2017 (we use the sine fold, not the diode folders); Airwindows Density2/PurestDrive use sin as a shaper |

What each circuit does with drive (220 Hz, −12 dBFS, measured with `app/local/ember/tune.py` and
`measure.py`): Tube is 2nd-harmonic-led up to about 25 dB of drive and turns odd above; Clean gains 2nd with
character; Tape and Diode are symmetric (odd only), as real tape and a symmetric diode pair are; Iron's
distortion is strongest in the bass; Fuzz gates and sputters at high character; Fold turns to an octave-up
rectified fold at character 1.

## Filter, EQ, emphasis, width

- **Filter:** a TPT state-variable filter (Zavalishin, *The Art of VA Filter Design*, ch. 4, trapezoidal
  SVF), run at 4x. Types Off, Low-pass, Band-pass, High-pass, Notch and Peak (+12 dB bell plus the band) are
  output-weight mixes of the same states, so a type change crossfades the weights over 10 ms. Q = 0.6·20^res
  (0.6..12). Cutoff 20 Hz..20 kHz, clamped to 0.45·fs, and the envelope moves it in octaves. The Analog Heat
  has seven types including LP1/HP1; we keep 2-pole types only (ours: one filter, smaller panel).
- **EQ:** first-order low and high shelves, ±12 dB, corners per circuit (low 70..200 Hz, high 3..9 kHz;
  `kEqLow`/`kEqHigh` in core.h). Per-circuit voicing follows the Analog Heat manual (§5.3); the corner values
  are ours, chosen to sit where each circuit's post-network leaves room.
- **Emphasis** (−1..+1): a ±18 dB first-order tilt about 700 Hz before the circuit and its exact inverse
  after (ours, the "tone shaping around the distortion" concept in RESOURCES.md, after Yeh's conditioning-filter
  structure). Positive drives the highs harder (crisper distortion), negative the lows (warmer, fatter).
- **Width** 0..2: mid/side scaling of the wet signal after the EQ.

## Envelope follower

Linked peak detector on the input, attack 0.5..200 ms and release 5..2000 ms (one-pole), mapped from
−48..0 dBFS to 0..1. Bipolar amounts: Env > Drive ±24 dB and Env > Filter ±6 octaves; the value is also an
output port (`env`) and a readout. The Analog Heat's follower is a band-limited detector with bipolar depths;
we keep it full-band (ours: fewer controls).

## Auto-gain

Two parts, both scaled by the Auto Gain amount (0..1):
1. **Static table** per circuit over drive (0..40 dB in 5 dB steps) × character (5 steps), bilinear, measured
   on pink noise at −18 dBFS RMS by K-weighted loudness (ITU-R BS.1770 K-weighting) with
   `app/local/ember/calibrate.py`, which writes `autogain_table.inc`.
2. **Slow loudness trim:** K-weighted mean squares of the input and of the circuit output (before the filter
   and EQ, so those stay creative), 1 s time constant, ratio clamped to ±12 dB, held while the input is below
   −70 dBFS, gliding over 150 ms, updated every 8 frames. It fixes the table's dependence on input level.

The Analog Heat has no auto-gain (manual; Wet Level is manual matching); Ember adds it because the brief asks
for drive to change character more than level. Result: loudness out minus in stays within about ±0.7 LU on
pink noise at −26, −18 and −10 dBFS for every circuit and drive.

## Switching and smoothing

- Continuous parameters glide over 10 ms. The circuit coefficients are recomputed when Character moves by
  1/1024 or lands on its target, and each recompute re-bases the ADAA's stored antiderivative on the new
  curve (otherwise the next difference quotient mixes two curves and a modulated Character crackles).
- **Circuit changes crossfade over 20 ms:** two circuit slots; the outgoing one keeps running while it fades.
  Switching back to the outgoing circuit during a fade reverses the fade from where it is; any other new
  target waits for the running fade to finish (at most 20 ms), so no slot is ever dropped mid-fade.
- Unpatching R freezes the right side; repatching starts it from cleared state (no replay of old audio).
- Filter types crossfade their output weights (10 ms); EQ corners glide when the circuit changes.

## Realtime and safety

No allocation, locks, logging or I/O in `process`/`reset`. Inputs are sanitised (NaN/Inf to 0, clamped to
±1000), state uses flush-to-zero helpers, and a non-finite output sample is replaced by 0. Silence in gives
exactly 0 out (tested for every circuit at maximum settings). Instance size 9.6 KB.
