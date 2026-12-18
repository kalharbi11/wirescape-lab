<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Channel Mixer: design

Our own design; no outside code. The laws are textbook ones.

- **Pan, mono:** constant power, `√2·cos θ` and `√2·sin θ`. 0 dB on both sides at the centre, so patching a source through the
  mixer doesn't change its level; +3 dB at the edges, so a moving source stays equally loud.
- **Pan, stereo:** the same curve capped at 0 dB (balance): the near side never gets louder and nothing crosses over.
- **Level:** dB with a fader taper (`WS2_EXP`, curve -1.5), 0 dB at 82% of the travel. Modulation adds in travel, so a macro fades
  like a hand on a fader. The last part eases to true zero at -60 dB.
- **Level input** multiplies after the fader, like a VCA, and is clamped to 0..1 so the fader sets the top.
- **Smoothing:** level, pan and master targets are read every 16 frames, smoothed (4 ms) and ramped per frame; the level input is
  smoothed per frame (1 ms). Steps become short glides, output is bit-identical for any block size. No latency.
- **Copied mono cables:** when any cable into a module is polyphonic, the host hands every `WS2_POLY` input that many voices,
  copying mono ones. Adding the copies would make a mono source louder by the voice count, so rows that are all identical count as one.
- **`channels` as a parameter**, not `ui` data: parameters are saved, undone, copied and kept in presets already; `ui.portsShown` isn't undoable
  from the card.
- **Packed readouts:** the ABI allows 8 readouts; 18 meters and 8 fader positions fit as whole numbers below 2^24, exact in a float.
- 24 inputs of the ABI's 32. Left out: mute, solo, sends.
