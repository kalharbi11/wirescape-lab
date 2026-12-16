<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Glue: design

Our own code. No source was copied: Faust and Airwindows were read for ideas only and are cited where an idea came
from. Every number below that came from a measurement is reproducible with `app/local/glue/measure.py` (workshop).

## Signal path (per sample)
```
L,R ──┬─────────────────────────────────────────────── × gain ─ colour ─ makeup ─┬─ mix ─ out
      └─ SC HPF (12 dB/oct TPT SVF) ─ |x| ─ max(L,R) ─┐                         dry ┘
sidechain ─ SC HPF ─ |x| ───────────(when patched)────┤
                                     level dB ─ gain computer (knee, ratio, feedback β, solved exactly)
                                               ─ release hold (fixed or two-stage Auto) ─ attack smoother
                                               ─ range ceiling ─ gain, GR CV, GR readout
```

## Choices and their sources
1. **Stepped controls from the SSL G layout.** Ratio 2/4/10, attack 0.1/0.3/1/3/10/30 ms, release 0.1/0.3/0.6/1.2 s
   and Auto, threshold about ±20 dB around unity, makeup 0 to 20 dB, a 20 dB GR meter: Gyraf GSSL notes and
   schematic (https://gyraf.dk/gy_pd/ssl/ssl.htm), the SSL 500 G Comp user guide
   (https://www.solidstatelogic.com/assets/uploads/downloads/SSL_500_Series_G_Comp_Module_User_Guide.pdf), DIYRE G Bus
   kit (https://www.diyrecordingequipment.com/products/g-bus-compressor-kit). We add 1:1 and 1.5:1 (gentle mix bus)
   and 20:1 (all-buttons-style slam; 1176 all-buttons lands near 12 to 20:1 per
   https://pulsar.audio/blog/the-history-of-all-buttons-in-mode/ and
   https://www.sweetwater.com/insync/all-button-mode/; no measured curve exists, so we don't imitate its hump).
2. **Feedback-leaning detector, solved instead of delayed.** Gyraf notes the G bus compressor "acts mostly as a
   feed-back compressor" (hybrid FF/FB). Faust `compressors.lib`
   (https://github.com/grame-cncm/faustlibraries/blob/master/compressors.lib) offers FF, FB and FBFF variants.
   A one-sample-delayed feedback term let the peak hold latch the open-loop target (measured overshoot 20 dB vs 15 dB
   settled), so we solve the static loop `f = k·knee(o − β·f)` in closed form (piecewise quadratic; the root uses
   the cancellation-free form `2c / (1 + √(1 + 2qc))`). `k = s / (1 − β s)` with `s = 1 − 1/R` keeps the settled
   slope at exactly `1 − 1/R`, so the ratio labels are true. The audible result of β is a wider, program-dependent
   knee (0.79 dB of reduction at threshold for Glue vs 0.09 dB for Slam). Glue β = 0.7, Slam β = 0 (the verified
   Tame Impala reference is a feed-forward dbx 165, below).
3. **Quadratic soft knee and decoupled peak detector.** Giannoulis, Massberg and Reiss, "Digital Dynamic Range
   Compressor Design: A Tutorial and Analysis", JAES 60(6), 2012: eq. 4 for the knee; the "smooth decoupled"
   detector (release hold, then attack smoothing) because the branching one sags between drum hits and makes the
   threshold depend on attack. Smoothing runs in the dB domain on the gain-reduction signal (Faust's prePost=0
   variant does the same).
4. **Auto release.** The G bus Auto mode uses two RC paths (Gyraf; values of about 91k/6.8 µF and 750k/0.47 µF,
   sources disagree on the pairing), so short peaks recover fast and sustained compression slowly. SSL's Bus+ "Auto 2"
   is described as about 50 ms / 6 s (https://www.soundonsound.com/reviews/ssl-the-bus-plus). Ours is a fast
   release stage (0.12 s Glue / 0.05 s Slam) feeding a slow stage that charges with a 0.5 s (Glue) / 0.2 s (Slam) time constant and releases at
   1.6 s / 0.45 s; the gain follows the larger. Measured time to 37% after a burst: Glue 121 ms (30 ms burst),
   673 ms (0.3 s), 1.5 s (1 s), 1.7 s (3 s); Slam 51, 406, 501, 504 ms.
5. **Range** is a ceiling on total reduction, as in Cytomic The Glue (Andy Simper on KVR: "a hard limit on total
   compression depth" that also changes transients, https://www.kvraudio.com/forum/viewtopic.php?p=4227598). Ours is
   a quadratic rounded corner 3 dB wide (narrower when the range is under 3 dB, so range 1 at no reduction is exact).
6. **Sidechain HPF** on the detector only, 20 to 500 Hz, 12 dB/oct TPT state-variable filter (Zavalishin, "The Art
   of VA Filter Design", ch. 4). The Glue's own HPF is said to be about 6 dB/oct up to ~2 kHz (low-quality source:
   https://blog.dubspot.com/plugins/the-glue); we use 12 dB/oct because LF pumping is the common complaint and 500 Hz
   already lifts the kick out of the detector.
7. **Colour (drive).** A THAT 2181 VCA's own distortion is low (0.0025 to 0.035% THD,
   https://thatcorp.com/that-2181-series-trimmable-blackmer-voltage-controlled-amplifier-ics/), so the bus character
   comes from drive, not the VCA. Shaper `f(u) = (tanh(u+b) − tanh b) / (1 − tanh² b)`: unity slope at 0, the bias
   `b` (0.15 Glue, 0.35 Slam) adds even harmonics. Drive in dB = −12 + colour·(18 Glue | 24 Slam) + (1.15 | 1.3)·GR
   (first 18 dB of GR), capped at +24 dB, so harmonics grow as it compresses, the "crunch" of a slammed VCA. Only
   the distortion `f(u) − u` is added (scaled by `min(1, 5·colour)`), so colour 0 is exactly clean.
   Anti-aliasing is first-order ADAA (Parker, Zavalishin, Le Bivic, "Reducing the aliasing of nonlinear
   waveshaping using continuous-time convolution", DAFx-16; Bilbao, Esqueda, Parker, Välimäki, IEEE SPL 2017;
   Chowdhury's notebook https://ccrma.stanford.edu/~jatin/Notebooks/adaa.html) with the exact log-cosh
   antiderivative, split into odd and even parts so the 8 Hz DC blocker acts on the even part only.
   Airwindows' Logical4/ButterComp2/Pressure5 (https://github.com/airwindows/airwindows, MIT) were read for their
   interleaved detector banks and sag stage; we kept none of it, as they have no dB gain computer to match the
   stepped G controls.
8. **Slam voice and the Tame Impala brief.** The only verified source is Sound On Sound's Kevin Parker profile
   (https://www.soundonsound.com/people/tame-impala): a dbx 165 (a feed-forward VCA compressor) gave Innerspeaker's
   drums their crunch, with a small kit and a deliberately overdriven chain. No parallel processing is mentioned.
   Everything else found (Producerhive's breakdown, Gearspace threads, Fairchild/Phoenix claims) is folklore and
   was not used. Slam therefore means feed-forward, a hard knee, faster Auto release (pumps with the beat), heavier
   GR-driven drive, plus a Parallel smash preset as an option rather than a claim.
9. **RNC Super Nice** (three compressors in series "layered to minimize artifacts", per its manual) was considered
   for the Glue voice and not built: its per-stage settings are unpublished, and the feedback knee already gives
   the soft onset.

## Safety and realtime
- No allocation, locks, I/O or exceptions in `process`; coefficients are cached and recomputed only when a step
  changes. Non-finite input reads as 0; the target reduction is capped at 60 dB so one wild sample cannot pump for
  seconds; drive is capped; states flush below 1e-12 (a denormal tail is exactly 0 after 8 s).

## Known residuals
- **ADAA half-sample leak.** First-order ADAA averages over one sample, so when the shaper is hard-saturated a
  small part of the input leaks at high frequencies (∝ sin(ω/2)). Worst non-harmonic product at 7 kHz, −1 dBFS,
  colour 1: −63 dB (Glue), −57 dB (Slam). Accepted; 2× oversampling would remove it at about 2× the colour cost.
- **LF ripple at fast settings.** At 0.1 ms attack and 0.1 s release a 50 Hz tone shows 1.2% THD from gain ripple
  (0.18% at 10 ms attack; 0.12% at 1.2 s release). That is how a fast peak compressor behaves; the SC HPF reduces it.
- **Peak hold vs branching smoother.** Against a Faust FF peak compressor at the same settings on the same drums,
  Glue reduces more (mean 8.0 vs 4.7 dB) because its hold does not sag between hits. Intended, but presets are
  tuned for it.
- **Feedback is a static knee effect.** The loop is solved at each sample's level, so β shapes the curve but not
  the time constants (a real FB loop also speeds up attack).
- No oversampling; no look-ahead; the GR readout is the block maximum.
