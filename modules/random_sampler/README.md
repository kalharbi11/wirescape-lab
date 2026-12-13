<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Random Sampler
Random gates and voltages: three clocked gate streams, three quantised random voltages, a slow random CV and Déjà vu loops.

Module ID: `ports.random_sampler` (ABI 2, version 1, category Random / control). A DSP port of
Mutable Instruments Marbles by Emilie Gillet (MIT); the Wirescape adapter is GPL-3.0-only. See
`DESIGN.md`.

## Ports
| Port | Dir | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `t_clock` | in | gate | first voice | internal clock (set by `rate`, `t_range`) |
| `xy_clock` | in | gate | first voice | X1, X2, X3 follow T1, T2, T3; Y follows T2 divided by `y_divider` |
| `reset` | in | trigger | first voice | no reset |
| `x_ext` | in | pitch (1.0 per octave, 0 = C4) | first voice | 0 V. Read only when `external` is 1 |
| `t1`, `t2`, `t3` | out | gate, exactly 0 or 1 | one channel | — |
| `x1`, `x2`, `x3` | out | pitch: 1 V = 1.0, so 0 V = C4 | one channel | — |
| `y` | out | bipolar CV: volts / 5 (±5 V → ±1) | one channel | — |

**Clocks.** A connected `t_clock` replaces the internal clock; `rate` then picks a multiplication or
division of it (the middle is ×1, ±60 st spans /4..×4 at `t_range` ×1). A connected `xy_clock` clocks
X1, X2, X3 and Y from outside (the original's self-patching detection is not ported: connected means
external). Inputs are gates: high above 0.5, low below 0.25.

**Reset.** A rising edge on `reset` restarts the T section (its Déjà vu loop restarts at its first
step), and the X section too when X follows the T clocks (`xy_clock` unconnected).

**Outputs.** The firmware's voltage order is X1, X2, X3, Y (`x_y_generator.cc` channels 0-3; the
output loop at `marbles.cc:395-405` writes them to DAC channels 1, 2, 3 and 0). T2 is the master
clock (high for the first half of each step); T1 and T3 are the random gates. X voltages are
clamped to ±5 V like the original's DAC.

## Parameters
| Parameter | Range | Default | Meaning |
|---|---|---|---|
| `rate` | −60..+60 st | 0 | Internal clock rate (0 = 2 Hz at ×1), or the multiplier of `t_clock` |
| `t_bias` | 0..1 | 0.5 | Which of T1 and T3 is likelier (per model) |
| `t_jitter` | 0..1 | 0 | Timing randomness of the clock |
| `deja_vu` | 0..1 | 0 | 0 new random values; 0.5 (a dead band 0.47..0.53) loops exactly; above, random jumps within the loop |
| `length` | 0..1 | 0.5 | Loop length, 1..16 steps (firmware table) |
| `x_spread` | 0..1 | 0.5 | Spread of the X distribution |
| `x_bias` | 0..1 | 0.5 | Centre of the X distribution |
| `x_steps` | 0..1 | 0.5 | Below 0.5 smooth (slewed), above 0.5 quantised to `x_scale`, more strongly towards 1 |
| `t_deja_vu` | 0..2, stepped | 0 | Déjà vu for T: 0 off, 1 on, 2 locked (loops whatever `deja_vu` is) |
| `x_deja_vu` | 0..2, stepped | 0 | The same for X |
| `t_model` | 0..5, stepped | 0 | 0 complementary Bernoulli, 1 clusters, 2 drums, 3 independent Bernoulli, 4 divider, 5 three states |
| `t_range` | 0..2, stepped | 1 | 0 ×0.25, 1 ×1, 2 ×4 |
| `x_mode` | 0..2, stepped | 0 | How spread/bias/steps apply across X1-X3: 0 identical, 1 bump, 2 tilt |
| `x_range` | 0..2, stepped | 2 | 0 0..+2 V, 1 0..+5 V, 2 ±5 V |
| `x_scale` | 0..5, stepped | 0 | 0 major, 1 minor, 2 pentatonic, 3 pelog, 4 raag Bhairav, 5 raag Shri |
| `external` | 0/1, stepped | 0 | 1: X takes its values from `x_ext` instead of random draws (sampled at each step, then quantised; with Déjà vu the loop becomes a shift register; with an external X clock, X2 and X3 replay X1 delayed) |
| `pw_mean` | 0..1 | 0.5 | Gate length of T1/T3 |
| `pw_random` | 0..1 | 0 | Gate length randomness |
| `y_spread`, `y_bias` | 0..1 | 0.5 | Y distribution |
| `y_steps` | 0..1 | 0 | Y smoothing / quantisation, as `x_steps` |
| `y_divider` | 0..1 | 0.5 | Y clock: T2 divided by 64, 48, 32, 24, 16, 12, 8, 6, 4, 3, 2, 1 (12 equal zones; 0.5 = /8) |
| `y_range` | 0..2, stepped | 2 | As `x_range`, for Y |

Every parameter is modulatable and automatable (none re-lays memory); none is per voice. The core
reads the parameters' effective values once per 5-frame core block (156 µs).

## Timing
The core runs at 32 kHz in 5-frame blocks at any host rate: host frames map to core frames with
integer counters, inputs are read at the host frame at or before each core frame, and outputs are
held. Latency: one core block (5 core frames, `latency_frames()` in host frames) for X and Y; the
gates add the firmware's 2-frame gate delay, so a gate rises just after its new voltage.

## State
A version word (1). Loading state restarts the generators from the instance seed; a locked Déjà vu
loop is not saved.

## Credits
Port of Mutable Instruments Marbles, © 2015 Emilie Gillet, MIT licence (`LICENSE-MIT.txt`).
