<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Modal Resonator
Modal and sympathetic-string resonator with its own 1-, 2- or 4-voice polyphony, played by strums and pitch, excited by its input or an internal exciter.

Module ID: `ports.modal_resonator` (ABI 2, version 1, category Instrument). A DSP port of Mutable
Instruments Rings by Emilie Gillet (MIT); the Wirescape adapter is GPL-3.0-only. See `DESIGN.md`.

| Port | Dir | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `in` | in | audio | sums all voices | internal exciter (see Normalling) |
| `strum` | in | gate | first voice | strums come from `pitch` or `in` (see Normalling) |
| `pitch` | in | pitch (1.0/oct, 0 = C4) | first voice | no note: the tonic is `frequency` alone, unquantised |
| `fm` | in | CV, bipolar | first voice | 0 |
| `left` "Odd" | out | audio | one channel (stereo pair with `right`) | — |
| `right` "Even" | out | audio | one channel | — |

| Parameter | Range | Default | Meaning |
|---|---|---|---|
| `model` | 0–6, stepped | 0 | 0 Modal, 1 Sympathetic strings, 2 String, 3 FM voice, 4 Quantized strings, 5 String and reverb, 6 Chord synth. Modulatable |
| `polyphony` | 0–2, stepped | 2 | 1, 2 or 4 voices. Not modulatable: a change reconfigures the resonators |
| `frequency` | 0–60 st | 30 | Coarse tuning: the tonic is 12 + `frequency` semitones (MIDI). Quantised to semitones (±0.3 hysteresis) while `pitch` is patched |
| `structure` | 0–1 | 0.25 | Inharmonicity (Modal), string spread (Sympathetic), stiffness (String), FM ratio, and the chord in models 4 and 6 (11 chords). Clamped to 0.9995 |
| `brightness` | 0–1 | 0.5 | Excitation and resonator brightness |
| `damping` | 0–1 | 0.7 | Decay time; above 0.95 strings ring forever. In model 6, the envelope shape |
| `position` | 0–1 | 0.75 | Excitation point (comb), FM feedback, reverb stereo in model 5 |
| `fm_amount` | −1 to 1 | 0 | Attenuverter on `fm`: the `fm` input × 48 semitones × this, clamped to ±48 st |

Continuous parameters are modulatable and automatable; none is per voice. Parameters and inputs are
read once per core block (24 frames at 48 kHz, 0.5 ms), at the block's last input frame.

**Pitch.** With `pitch` patched, the voice plays MIDI `12 + frequency + 12 × pitch + 18`: `pitch` 0
at the default `frequency` 30 is C4. The pitch input is limited to −2.42..+2.83 octaves (note
−11..52 semitones), which keeps every upstream table lookup in range; use `frequency` for the rest.

**Normalling (strums).** A strum starts a new note on the next voice (round robin).
- `strum` patched: a strum at each rising edge (Schmitt 0.5 / 0.25), nothing else strums.
- `strum` unpatched, `pitch` patched: a strum whenever `pitch` moves by more than 0.4 semitone.
- `strum` and `pitch` unpatched, `in` patched: a strum at each onset (transient) of `in`.
- Nothing patched: no strums (the module stays silent).
- Strums closer than 10 ms (40 ms for onsets) merge. Model 6 has no onset strums.
- `in` unpatched: the internal exciter plays (an impulse, a pluck or the FM envelope, per model) on
  each strum. `in` patched: the input excites the active voice, through a soft noise gate.

**Outputs.** With 1 voice, `left` and `right` carry two pickups (odd and even harmonics). With 2 or 4
voices, odd voices go to `left` and even voices to `right`. Output is clamped to ±1.

**Model 6 (Chord synth)** is a string-machine voice playing the chord `structure` selects; `damping`
shapes the envelope. Switching into or out of it restarts the part entered (they share one reverb
buffer), so its tail and reverb start empty.

**Timing.** The core runs at 48 kHz in 24-frame blocks. At 48 kHz the latency is 24 frames (0.5 ms);
other rates add a rate converter: 111 frames at 32 kHz, 117 at 44.1 kHz, 239 at 96 kHz (about
2.5–3.5 ms). The module declares it.

**State:** a version word only. Loading state, like reset, restarts the resonators.

Demos in `demos/`: `plucked_strings` (model 1, internal exciter, strums with notes) and
`modal_bells` (model 0, VCO/ADSR plucks into `in`).

Credits: the DSP is Mutable Instruments Rings (Emilie Gillet, MIT), see `LICENSE-MIT.txt`.
