<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Texture Cloud
Stereo granular texture effect: grains, time-stretch, looping delay and spectral modes over a short live buffer,
plus a shimmer reverb mode.

Module ID: `ports.texture_cloud` (ABI 2, version 1, category Effects). A DSP port of Mutable Instruments
Clouds by Emilie Gillet (MIT); mode 4 is Oliverb from Matthias Puech's Parasites firmware (MIT). The
Wirescape adapter is GPL-3.0-only. See `DESIGN.md`.

| Port | Dir | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | in | audio | sums all voices (stereo pair with `right`) | silence |
| `right` | in | audio | sums all voices | reads `left` (mono in, stereo out) |
| `freeze` | in | gate | first voice | low |
| `trigger` | in | gate | first voice | low |
| `left` | out | audio | one channel (stereo pair with `right`) | — |
| `right` | out | audio | one channel | — |

| Parameter | Range | Default | Meaning |
|---|---|---|---|
| `mode` | 0–4, stepped | 0 | 0 Granular, 1 Stretch, 2 Looping delay, 3 Spectral, 4 Shimmer. Modulatable |
| `position` | 0–1 | 0.5 | Where in the buffer grains start (Granular, Stretch), or the delay time (Looping delay) |
| `size` | 0–1 | 0.5 | Grain or window size |
| `pitch` | −24 to +24 st | 0 | Transposition. The value after modulation is clamped to ±48 st |
| `density` | 0–1 | 0.7 | Grain rate (Granular): above the middle random grains, below it regular grains, no new grains near 0.5. Other modes: the update rate or diffusion |
| `texture` | 0–1 | 0.5 | Grain envelope shape, or the diffuser/filter amount in other modes |
| `mix` | 0–1 | 0.5 | Dry/wet |
| `spread` | 0–1 | 0.5 | Stereo spread of the grains |
| `feedback` | 0–1 | 0 | Wet signal fed back into the buffer |
| `reverb` | 0–1 | 0.3 | Built-in reverb amount |
| `freeze` | 0/1, stepped | 0 | Holds the buffer. The effect is `freeze` OR the `freeze` gate. Modulatable |
| `quality` | 0–3, stepped | 0 | 0 Stereo hi-fi, 1 Mono hi-fi, 2 Stereo lo-fi, 3 Mono lo-fi (8-bit buffer, half rate, longer). Not modulatable: a change re-lays the buffer |

Continuous parameters are modulatable and automatable; none is per voice.

**Shimmer (mode 4).** A pitch-shifting reverb. `position` is a pre-delay (0–256 ms), `size` the room
size, `pitch` the shimmer interval (beyond ±0.7 st the feedback is fully pitch-shifted), `density` the
decay, `texture` the damping (below the middle low-pass, above it high-pass), `spread` the diffusion,
`feedback` the modulation rate, `reverb` the modulation depth, `mix` dry/wet. `freeze` holds the tail
(no input, no decay). `trigger` and `quality` do nothing in this mode.

**Trigger.** A rising edge on `trigger` fires one grain (Granular), restarts the window (Stretch,
Looping delay) or re-captures the spectrum (Spectral). The gate level also reaches the spectral
mode's glitch effect.

**Mode and quality switches.** There is no crossfade, as on the original: a switch gives one
silent 1 ms block. A switch to or from Spectral, or any quality change, also clears the buffer and
releases freeze until the next block re-asserts it. Entering Shimmer starts it with an empty tail;
leaving it returns to the other modes' buffer as it was.

**Timing.** The core runs at 32 kHz in 32-frame blocks; parameters and gates are read once per core
block (1 ms). Host-rate conversion adds latency, which the module declares: 32 frames at 32 kHz,
176 at 44.1 kHz, 191 at 48 kHz, 382 at 96 kHz (about 4 ms).

**State:** a version word only. Loading state, like reset, clears the buffer.

Demos in `demos/`: `granular_shimmer`, `small_grains`, `spectral_smear`, `shimmer` (VCO plucks, then the tail).
