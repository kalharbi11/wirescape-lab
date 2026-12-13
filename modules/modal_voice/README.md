<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Modal Voice
Polyphonic physical-modelling voice: a bowed, blown and struck exciter driving a modal or string resonator, up to 8 voices.

Module ID: `ports.modal_voice` (ABI 2, version 1, category Instrument). A DSP port of the Mutable
Instruments Elements voice by Emilie Gillet (MIT). The Wirescape adapter is GPL-3.0-only. See `DESIGN.md`.

## Ports
| Port | Dir | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `pitch` | in | pitch (1 V/oct, 0 V = middle C) | per voice | 0 V |
| `gate` | in | gate (high at >= 0.5) | per voice | low: no excitation |
| `strength` | in | CV 0..1, added to the `strength` parameter | per voice | 0 |
| `blow` | in | audio, added to the blow exciter (before the diffuser) | sums all voices, fed to every voice | silence |
| `strike` | in | audio, added to the exciter sum | sums all voices, fed to every voice | silence |
| `left` | out | audio (stereo pair with `right`) | one channel per voice | — |
| `right` | out | audio | one channel per voice | — |

## Parameters
All are per voice. Continuous ones are modulatable and automatable.

| Parameter | Range | Default | Meaning |
|---|---|---|---|
| `model` | 0–2, stepped | 0 | Resonator: 0 Modal, 1 String, 2 Strings (5-string chord). Modulatable |
| `envelope` | 0–1 | 1 | Exciter envelope shape: below 0.4 an AD (short and punchy), 0.4–0.6 an ADSR, above 0.6 an AR (sustained, slower attack towards 0.6) |
| `bow` | 0–1 | 0 | Bow level |
| `bow_timbre` | 0–1 | 0.5 | Bow roughness / brightness |
| `blow` | 0–1 | 0 | Blow level; above about 2/3 the tube (a reed/flute model) joins in |
| `flow` | 0–1 | 0.5 | Blow noise texture (the granular sample's restart point) |
| `blow_timbre` | 0–1 | 0.5 | Blow noise colour |
| `strike` | 0–1 | 0.8 | Strike level; above 0.8 the raw strike bleeds into the output |
| `mallet` | 0–1 | 0.5 | Strike type: samples, mallet, plectrum, particles |
| `strike_timbre` | 0–1 | 0.5 | Strike brightness / sample playback rate |
| `geometry` | 0–1 | 0.2 | Modal: partial stretch (plate, bar, bell, string). String: dispersion. Strings: the chord |
| `brightness` | 0–1 | 0.5 | High-frequency content of the resonator |
| `damping` | 0–1 | 0.25 | Decay time (higher = longer) |
| `position` | 0–1 | 0.3 | Excitation / pickup position (comb filtering of the partials) |
| `space` | 0–1 | 0.5 | Stereo width. Near 0 the raw exciter is mixed in; above 0.1 the resonator's side channel spreads, reaching full width at 0.8. No reverb: patch Reverb after the module |
| `strength` | 0–1 | 0.5 | Accent / dynamics; the `strength` input adds to it |
| `coarse` | −48 to +48 st | 0 | Transposition |
| `fine` | −1 to +1 st | 0 | Fine tune |
| `vibrato_depth` | 0–50 cents | 0 | Vibrato depth. 0 is off (the output is then exactly as without vibrato) |
| `vibrato_rate` | 3–8 Hz | 5.5 | Vibrato rate; each voice runs up to ±3% off it |
| `vibrato_delay` | 0–1 s | 0.25 | Time from each gate rise to the vibrato onset, after which it fades in over 0.2 s. Each note starts at a random phase |
| `bow_pressure` | 0–1 | 0.5 | Bow friction: the bow table slope, 2 at 0 to 12 at 1, exponential. 0.5 is upstream's fixed 6 (bit-identical). Lower pressure bows louder, higher quieter |

The last four parameters were appended in Stage 2 (adapter vibrato and a patched bow slope; see DESIGN.md).
Upstream constrains most knobs to 0.9995 (`strike_timbre` to 0.995); the module applies the same clamps.

## Poly behaviour
The voice count follows the `pitch`/`gate` channel count (for example from Notes to CV), up to 8 voices;
channels past 8 output silence. Each voice is an independent Elements voice with its own random
register. `blow` and `strike` are mono and reach every voice.

## Latency and level
The core runs at 32 kHz in 16-frame blocks. Gate to sound is 16 core frames plus the output rate
converter: 95 frames at 48 kHz (about 2 ms), 16 frames at 32 kHz. The blow and strike inputs add the
input converter's delay. Output is the firmware's codec level: each voice is bounded at ±1.

## State
A version word (1) only. Loading state rebuilds every voice (silence until the next gate).
