<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Envelope Follower

Module ID: `essentials.envelope_follower` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.7.

**Status: DSP landed (MIX-7).** The ports and parameters below are the permanent contract, unchanged since the MIX-0 scaffold.

Mono input `in`. No audio output. `envelope` is the amplitude after `gain`, clamped to 0 to 1; `gate` is 1 while the envelope is above `threshold`. `mode`: 0 Peak, 1 RMS.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `in` | input | audio | sum | 0 |
| `envelope` | output | cv_uni | poly | |
| `gate` | output | gate | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `attack` | Attack | 0.1 to 500 | 5 | ms | log | time constant to 63 % on a rise |
| `release` | Release | 1 to 5000 | 200 | ms | log | time constant to 37 % on a fall |
| `gain` | Gain | -24 to 24 | 0 | dB | linear | applied before the 0 to 1 clamp |
| `threshold` | Threshold | 0 to 1 | 0.1 | - | linear | gate opens above it, compared with `envelope` |
| `mode` | Mode | 0 to 1 | 0 | - | linear | stepped: 0 Peak, 1 RMS; changes crossfade over about 10 ms |

## Behaviour

- **Peak** follows |x| with an instant attack and the release time constant, then smooths its rise with the attack time constant. A sine settles to its amplitude.
- **RMS** averages x² over a fixed 5 ms window, then follows it the same way. A 0.5 amplitude sine settles to about 0.354.
- **Gate** is strict: it is 1 when `envelope` is greater than `threshold` and 0 otherwise.
- **Non-finite input** is read as silence. Non-finite knob values fall back to their defaults.
- **Output** is always finite and within 0 to 1.

## Latency

None. The output is aligned with the input and the module adds no delay.

## State

Nothing is saved beyond the parameters. `reset()` clears the detector state.

## Demo

`demos/default.json`: a 220 Hz tone and an ADSR note drive a Quad VCA. The follower tracks the tone's level and sets the VCA's first channel; the ADSR sets the second, and the VCA mix goes to the output.
