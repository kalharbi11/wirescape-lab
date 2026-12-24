<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Multi Filter (`essentials.multi_filter`)

Low-pass, band-pass and high-pass in one filter, with a warm drive in front, a resonance that rings without
running away, and slow movement of its own. Use it per note in a synth voice, or in stereo at the end of an
effect chain.

## Ports
| Port | Kind | Notes |
|---|---|---|
| In `left`, `right` | audio, per voice | With only `left` patched the module works in mono: both outputs carry it, and the right side costs nothing |
| In `pitch` | pitch, per voice | Moves the cutoff with the note, by the amount of Key Track |
| Out `left`, `right` | audio, per voice | No latency. For a mono voice take `left` alone |

## Controls
IDs, order and meaning are permanent. All can be modulated and automated; every knob works per voice.

| ID | Range, default | What it does |
|---|---|---|
| `mode` | 0-2, 0 | 0 Low (keeps what is below the cutoff), 1 Band (keeps what is around it), 2 High (keeps what is above it). Switching fades over about 25 ms and never clicks |
| `cutoff` | 20-20000 Hz, 1000 | The frequency. Follows audio-rate modulation |
| `resonance` | 0-1, 0.2 | 0 is flat, 1 rings like a struck glass (Q 25) and then dies away. Loud notes ring less than quiet ones. The bass doesn't drop |
| `slope` | 0-1, 1 | 0 is 12 dB per octave (open, airy), 1 is 24 dB per octave (darker, more closed) |
| `drive` | 0-1, 0.15 | Soft saturation before the filter, up to 24 dB, level-matched. 0 is bypassed exactly |
| `spread` | 0-2 octaves, 0 | Moves the left cutoff down and the right one up, so a mono sound opens into stereo |
| `drift` | 0-1, 0 | The cutoff wanders slowly by itself, up to about an octave, differently for each note and side |
| `track` | 0-1, 1 | How much `pitch` moves the cutoff: 1 follows the note exactly. Does nothing while `pitch` is unpatched |

Saved state: only the parameters. Drift starts again from the knob position when the patch loads.

## Good to know
- As a plain low cut after the effects: preset **Clear the lows** (High, 12 dB, no resonance, no drive). It is a flat Butterworth curve.
- Band at 12 dB falls 6 dB per octave on each side, at 24 dB it falls 12.
- `drive` 0 with `resonance` 0 is a clean, linear filter.
- CPU, one voice at 48 kHz on the workshop PC: about 0.27 % of a core at 12 dB, 0.34 % at 24 dB, 0.4 and 0.53 % in stereo, the same in
  every mode. The VCF measures 0.18 %. With no input it sleeps. Not measured on the Pi.

## Credits
- Andrew Simper (Cytomic) and Vadim Zavalishin: the state-variable filter this is built on.
- Julian Parker, Vadim Zavalishin and Efflam Le Bivic: the antialiasing of the drive.
- Vadim Filatov's OB-Xd filter, as adapted by the Surge Synth Team in `sst-filters`: the idea that a loud resonance damps itself.

Details: [DESIGN.md](DESIGN.md).
