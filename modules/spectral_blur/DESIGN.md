<!-- SPDX-License-Identifier: GPL-3.0-only -->
# fx.spectral_blur: design notes

## Sources
No outside code is in this module. Sources were read on 2026-12-16 for ideas and licences:

| Source | Licence (read in the repo) | What we took |
|---|---|---|
| PaulXStretch, `essej/paulxstretch` @ `b6175e9`; PaulStretch algorithm by Nasca Octavian Paul, plugin by Jesse Chappell | GPL-3.0 with an app-store exception | The idea: a long window, magnitudes kept, a fresh random phase per bin and frame; spreading in proportion to frequency; care for the amplitude ripple between frames |
| SuperCollider `PV_MagSmear`, `supercollider/supercollider` @ `f76ad5b` | GPL-3.0 | The idea: averaging magnitudes over neighbouring bins |
| `PV_MagSmooth` by Dan Stowell, `supercollider/sc3-plugins` @ `a6a4927` | Its licence file is GPL-2.0; "or later" not checked, no code used | The idea: a one-pole average per bin over time |
| HISSTools Freeze by Alex Harker, `AlexHarker/HISSTools_Freeze` @ `692cfa5` | BSD-3-Clause | Reference only: high overlap, blur as a time |
| Signalsmith Stretch by Geraint Luff @ `88061fd` | MIT | Read, not used |

The radix-2 transform is written for this module (it has to run in slices); it follows the table layout of `../spectral/fft.h`, also ours.

## Method
**Wash** (`blur.h`, `Wash`). Window N = 32768 at 44.1/48 kHz (0.68 s), doubled at 88.2/96 kHz and again above 132 kHz; hop N/4.
1. Left and right go through one complex FFT. Power below 20 Hz is cut (24 dB per octave), so an offset in the input can't become a slow swing in the wash. Each bin's **power** is averaged with a one-pole filter. Averaging power rather than magnitude keeps the long-term level equal to the input's, however sparse the input is.
2. Two box averages with a width proportional to frequency (running sums) spread each bin over up to 3 semitones each way per pass.
3. A tone tilt around 500 Hz. The result is scaled so its loudness-weighted power equals that of the unshaped spectrum, within 9 dB.
4. Fresh random phases. The right side uses the left side's phase plus a random offset whose range is Width. Magnitudes don't change, so there is no combing.
5. Inverse FFT, Hann window, overlap-add. With unrelated frames, powers add, and Hann² at N/4 sums to a constant (1.5), so frames don't pump.

Highs fade faster than lows (the decay rate grows with f / 8 kHz), as in a room.

**Direct path** (`Melt`). Gain = slow envelope / fast envelope turns an attack into a swell; a one-pole low-pass goes from 18 kHz to 1.2 kHz. Both come in with the square of Blur, so notes sink evenly over the whole sweep, and are bypassed at 0.

**Sweep.** Direct and wash are unrelated signals, so cosine and sine gains hold the level. Because the wash has random phase there is nothing to align, and the direct sound needs no delay: `latency_frames` is 0.

## Real-time
A hop's work is cut into 152 units at 48 kHz (more at higher rates, so each costs the same), one per 32 samples, on a sample counter. That avoids a burst, and the output is bit-identical for every block size. A frame sounds 4864 samples (101 ms) after its hop. Memory: 2.1 MB at 48 kHz, 8.2 MB above 132 kHz, allocated in `prepare`. With silence in and nothing sounding, transforms are skipped and the output is marked constant.

## Methods compared (numpy prototypes, `app/local/spectral-blur/compare.py`)
Full wash. Flutter is the share of envelope movement between 2 and 20 Hz per third-octave band, weighted by power (lower is smoother).

| Method | Level of a held tone | Flutter: held tone / melody and pad | Note to -6 dB |
|---|---|---|---|
| A. 4096 window, aligned, magnitude smoothing, phase moving from original to random | -6.0 dB | 0.44 / 0.40 | 100 ms |
| **B. 32768 window, power smoothing, random phase** | -0.2 dB | 0.22 / 0.33 | 686 ms |
| B at 65536 | 0.0 dB | 0.06 / 0.23 | 1211 ms |
| C. 8192 analysis with measured frequencies, 32768 synthesis | 0.0 dB | 0.31 / 0.40 | 393 ms |
| C with slowly wandering phase | +3.6 dB | 0.31 / 0.39 | 360 ms |

A lost level and fluttered most, and it would delay the direct sound by 85 ms. C answers faster but flutters more than B. In the module, 65536 gained little once Spread is above 0 (0.33 against 0.39 at the default), at twice the response time.

## Measurements of the module (`measure.py`, `app/local/spectral-blur/renders/measure.json`)
Synthesised material (`material.py`), 48 kHz, defaults unless stated.

| What | Result |
|---|---|
| Level against the input over the whole sweep | melody and pad -0.1 to +0.3 dB, plucks 0 to +0.5 dB, field texture 0 to +0.8 dB |
| How far notes stand out (98th percentile 20 ms rise), Blur 0 / 0.2 / 0.5 / 0.8 / 1 | plucks 9.5 / 7.7 / 4.5 / 3.6 / 3.5 dB |
| Blur 0 | bit-identical to the input |
| Ringing: strongest autocorrelation of washed noise beyond 5 ms | 0.004, the same as fresh noise (0.003) |
| Clicks on a 220 Hz tone, peak above 6 kHz | 8 Hz sine on Blur -99 dB, freeze toggled at 2 Hz -99 dB, 4 Hz square on Blur -56 dB |
| Level of a tone while an LFO sweeps Blur (0.1, 1, 4 Hz) | -0.7, -0.6, -0.4 dB |
| Frozen wash over 45 s | steady within 0.8 dB |
| Time 1 / 5 / 12 / 30 s, measured fade to -60 dB | 1.2 / 4.2 / 10.2 / 27.8 s |
| New note in the wash | -20 dB after 0.44 s, -6 dB after 0.67 s |
| Hard-left input | stays left at Width 0.5 and up; -4.9 dB on the right at 0.25; centred at 0 |
| CPU (this PC, one core) | 1.9 % at 48 kHz; costliest 64-sample block 12 % of its time. 96 kHz: 4.2 %, costliest 128-sample block 24 %. 192 kHz: 9.6 %, costliest 64-sample block 48 %. Not measured on the Pi |

Nobody has listened to it yet: the numbers rule out faults, not a sound the owner dislikes.

## Limits
- Window lengths are set for 44.1 kHz and up. At lower rates the module works, but the wash answers more slowly (the window is 4.1 s at 8 kHz).
- `reset()` clears the audio history: 0.8 MB at 48 kHz.
- A wash from a single held note breathes: band-limited noise always does. More partials, Spread or Width hide it.
- Blur at mid positions has both a softened direct sound and a wash that arrives half a second later; fast, dry rhythms read as two layers.
- Not modulated per sample: Time, Spread, Tone, Width, Freeze (hop rate, 0.17 s).
