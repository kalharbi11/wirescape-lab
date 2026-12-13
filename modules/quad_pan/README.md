<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Quad Pan

Module ID: `essentials.quad_pan` (ABI 2, version 1; ID and category provisional until the owner approves).
A constant-power 2-D panner. It sends one polyphonic input to four corner outputs, for a four-speaker room.

| Port | Dir | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `audio` | in | audio | 1–16 voices | silence |
| `fl` | out | audio | 1–16 voices | Front L |
| `fr` | out | audio | 1–16 voices | Front R |
| `rl` | out | audio | 1–16 voices | Rear L |
| `rr` | out | audio | 1–16 voices | Rear R |

| Parameter | Range | Default | Meaning |
|---|---|---|---|
| `x` | −1 to 1 | 0 | Left/Right: −1 = left, +1 = right. Per voice, modulatable at audio rate |
| `y` | −1 to 1 | 0 | Front/Back: −1 = front, +1 = back. Per voice, modulatable at audio rate |

**Law.** `tx = (x+1)·π/4` and `ty = (y+1)·π/4`. The gains are:
- FL = cos tx · cos ty
- FR = sin tx · cos ty
- RL = cos tx · sin ty
- RR = sin tx · sin ty

FL² + FR² + RL² + RR² = 1 everywhere. A corner plays from one speaker only. The centre gives each speaker 0.5 (−6 dB).

**How to use it.**
- Patch each output to an Output module, and route each Output to its own bus channel (FL→0, FR→1, RL→2, RR→3).
- Move `x` and `y` with modulation cables from Macros, OSC In rows, LFOs or envelopes. Both always have a
  node on the card's left rail (`panel.json` `modPorts`): drag an LFO's `control` output onto it.
- A bipolar LFO (−1..1) with the knob at 0 and the cable amount at 0.5 sweeps the full width (amounts span the whole −1..1 range).
- A sensor value from 0 to 1 on an OSC In row, with the `y` base at −1 and the cable amount at 1, sweeps front to back.
- The Output input sums voices, so each voice can sit in its own place.

Hearing all four corners live needs a multichannel device output (see `DESIGN.md` "Limitations").
