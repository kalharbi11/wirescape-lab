<!-- SPDX-License-Identifier: GPL-3.0-only -->
# VCO

`essentials.vco`, version 3. An analog-style oscillator, polyphonic (one voice per channel, up to 16):
sine, triangle, saw, square with PWM, an Even wave rich in even harmonics, and a sub oscillator, with
hard sync, through-zero linear FM and exponential FM. Anti-aliased with polyBLEP/polyBLAMP, no latency.

Version 2 patches load and sound the same: at the new controls' defaults, Audio is the old sine bit for bit.

| Input | Meaning |
|---|---|
| `pitch` | 1 V/oct, 0 = C4 at Frequency 220 (Frequency becomes a tuning ratio Frequency/220). Wins over notes |
| `fm` | additive Hz (version 2), result clamped at 0 Hz |
| `notes` | note events: NOTE_ON sets the pitch, NOTE_OFF keeps it, CHOKE returns to Frequency |
| `sync` | hard sync on a rising crossing through 0 |
| `lin_fm` | through-zero linear FM: Hz x (1 + input x Lin FM). Below 0 Hz the wave runs backwards |
| `exp_fm` | exponential FM: input x Exp FM octaves |

| Output | |
|---|---|
| `audio` | the wave Wave picks, plus Sub x the sub wave |
| `sine`, `triangle`, `saw`, `square`, `even`, `sub` | each wave on its own |

| Parameter | Range | Default | |
|---|---|---|---|
| `frequency` | 0.01..20000 Hz | 220 | as in version 2 |
| `octave` | -4..+4 | 0 | stepped |
| `fine` | -100..100 cents | 0 | |
| `wave` | Sine, Triangle, Saw, Square, Even | Sine | what Audio carries |
| `pulse_width` | 5..95 % | 50 | square only |
| `sub` | 0..1 | 0 | sub level into Audio |
| `sub_octave` | -1 oct, -2 oct | -1 oct | |
| `lin_fm_depth` | 0..2 | 0.5 | index of `lin_fm` |
| `exp_fm_depth` | 0..4 oct | 1 | depth of `exp_fm` |
| `drift` | 0..1 | 0 | slow analog pitch wander, up to +-15 cents |

Every continuous parameter takes a cable per voice (CV in for every knob); the stepped ones can be sequenced.

Layout: kernel `dsp/analog_vco.h` (standard C++ only, Core 2 kernel shape), adapter `dsp.h`, tests `tests.cpp`.
Details and sources: [DESIGN.md](DESIGN.md).

## Credits
- The Even wave and the wave set follow **Befaco Even VCO** (VCV port, `VCVRack/Befaco`, GPL-3.0-or-later code).
- Wave alignment and the sync method follow **VCV Fundamental VCO** (`VCVRack/Fundamental`, GPL-3.0-or-later code).
- polyBLEP: Valimaki and Huovilainen (2007). polyBLAMP: Esqueda, Valimaki and Bilbao (2016).
No panel art or graphics from either project are used.
