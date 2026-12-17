<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Lush Reverb

Module ID: `essentials.lush_reverb` (ABI 2, version 1). Category: Effect. Workshop module (not yet in the lab).

A huge, smooth, slowly moving stereo reverb for ambient music. The engine is a port of **CloudSeed** by Valdemar
Erlingsson / Ghost Note Audio (MIT). At the "Dark Plate" preset it gives the original's sound; the knobs then go further.

- `space` picks the program underneath: 0 Plate, 1 Mirror (huge and dense), 2 Fields (four long lines, open), 3 Plane
  (thin, shimmering), 4 Drift (strong slow chorusing), 5 Hall (distinct echoes first). It sets how many echoes there are,
  how they are spread and how they move. Size, decay and tone stay where your knobs are, so use a preset to hear a
  space as it was designed.
- `size` is the length of the echo lines. `decay` is the time to fall by 60 dB; at 300 s it hardly falls at all.
- `smear` at 0 is the space as designed. Turned up, it blurs the attack until notes melt into each other. Turned down, it
  takes the blur away until separate echoes are left.
- `bloom` makes the sound swell in instead of starting at once, over up to 3 seconds. With `smear` up it turns a pluck into
  a cloud. 0 is off.
- `motion` and `rate` scale how deep and how fast everything drifts. 1 is the space as designed, 0 stands still.
- `predelay` up to a second. `low_cut` and `high_cut` filter what goes in; at 20 Hz and 20 kHz they are off.
- `low_damp` and `high_damp` (around `damp_freq`) take lows and highs away on every pass, so the tail darkens or thins out
  as it fades. 0 dB is off.
- `freeze` holds the tail for as long as you like. New notes don't get in, so you can play dry on top. While it holds,
  Space, Size, Smear, Decay and the damping wait; Motion, Width, Level and Mix still work.
- `width` (0 mono, 1 as designed, 2 wide), `level` (wet only), `mix` (equal power; 0 is the untouched input).

Size, Pre-delay and the diffusion change by crossfading, not by pitch sweeps. A very loud loop is held back gently, so
endless settings stay bounded; the wet signal never passes 2.0. No latency. An unpatched `right` input reads `left`.

| Port | Direction | Hint | Poly | Notes |
|---|---|---|---|---|
| `left`, `right` | input | audio | sum | unpatched `right` reads `left` |
| `left`, `right` | output | audio | poly | |

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `space` | Space | 0 to 5 | 0 | - | linear | stepped, not modulatable |
| `size` | Size | 20 to 1000 | 96 | ms | log | |
| `decay` | Decay | 0.1 to 300 | 4.8 | s | log | |
| `smear` | Smear | -1 to 1 | 0 | - | linear | |
| `bloom` | Bloom | 0 to 1 | 0 | - | linear | |
| `motion` | Motion | 0 to 4 | 1 | x | linear | |
| `rate` | Rate | 0.1 to 4 | 1 | x | log | |
| `predelay` | Pre-delay | 0 to 1000 | 0 | ms | linear | |
| `low_cut` | Low Cut | 20 to 1000 | 340 | Hz | log | 20 = off |
| `high_cut` | High Cut | 400 to 20000 | 20000 | Hz | log | 20000 = off |
| `low_damp` | Low Damp | -20 to 0 | 0 | dB | linear | per pass |
| `high_damp` | High Damp | -20 to 0 | -4.6 | dB | linear | per pass |
| `damp_freq` | Damp Freq | 400 to 20000 | 4500 | Hz | log | |
| `width` | Width | 0 to 2 | 1 | - | linear | |
| `freeze` | Freeze | 0 to 1 | 0 | - | linear | stepped, modulatable |
| `level` | Level | -24 to 12 | 0 | dB | linear | |
| `mix` | Mix | 0 to 1 | 0.35 | - | linear | |

**CPU:** about 5% of one core of the owner's PC at 48 kHz, 9 to 11% with Mirror or with Smear and Bloom up; twice that
at 96 kHz (`lush_reverb_render bench`, 2026-12-16, with other work running). Memory: about 13 MB at 48 kHz.

## Credits
- The reverb algorithm and the Dark Plate program: **CloudSeedCore**, copyright 2024 Ghost Note Audio, MIT,
  https://github.com/GhostNoteAudio/CloudSeedCore.
- The other five spaces and their presets: factory programs of **CloudSeed**, copyright 2018 Valdemar Erlingsson, MIT,
  https://github.com/ValdemarOrn/CloudSeed. Looking Glass is "Through the Looking Glass", Open Fields "Rubi-Ka Fields",
  Thin Air "Hyperplane", Slow Drift "Chorus Delay" and Wide Hall "The 90s Are Back", translated to the current algorithm.
- This module isn't made or endorsed by Ghost Note Audio. Their plugin: https://ghostnoteaudio.uk/products/cloudseed.

Licence texts: `LICENSE-MIT.txt`. Everything else here is GPL-3.0-only.
