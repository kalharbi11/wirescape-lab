<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Gate

Module ID: `essentials.gate` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.4.

The ports and parameters below are the permanent contract (MIX-0). The DSP landed in MIX-4.

Noise gate and downward expander: open at `threshold`, closed at `threshold` - 6 dB (fixed hysteresis), with attack, hold and release. `range` is the attenuation when closed: 80 dB is a gate, a small range is a gentle downward expander. When `sidechain` is patched the detector reads it, otherwise it reads the louder of `left` and `right`, so both channels share one gain. The `gate` output is 1 while the gate is open (hold included) and 0 otherwise.

Behaviour:
- **Latency: none.** The gate has no look-ahead, so a very fast attack can clip a sharp transient's first few samples; raise `attack` or use a sidechain that is fed earlier.
- **Detector.** Peak level, instant attack, a fixed 20 ms release, so a low sine does not chatter at its zero crossings.
- **Open and close.** The gate opens when the detector reaches `threshold`. It closes when the detector has stayed below `threshold` - 6 dB for `hold`. While the level is between the two the gate keeps its state.
- **Gain.** Moves in dB: toward 0 dB (open) with the `attack` time constant, toward `-range` dB (closed) with the `release` time constant. Times are 63% time constants.
- **Identity.** With `range` 0, or with the gate open and settled, the outputs are bit-identical to the inputs. The gate starts closed.
- **Smoothing.** `threshold` and `range` are smoothed over 5 ms, so knob moves and automation do not zipper.
- **Safety.** Non-finite audio input counts as 0; a non-finite parameter reads as its minimum.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `left` | input | audio | sum | 0 |
| `right` | input | audio | sum | 0, normalled: an unpatched `right` reads `left` |
| `sidechain` | input | audio | sum | 0 |
| `left` | output | audio | poly | |
| `right` | output | audio | poly | |
| `gate` | output | gate | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `threshold` | Threshold | -80 to 0 | -50 | dB | linear |  |
| `range` | Range | 0 to 80 | 80 | dB | linear |  |
| `attack` | Attack | 0.1 to 50 | 1 | ms | log |  |
| `hold` | Hold | 0 to 500 | 20 | ms | linear | Counts from when the level falls under the close level |
| `release` | Release | 5 to 2000 | 100 | ms | log |  |

No state is saved beyond the parameters.
