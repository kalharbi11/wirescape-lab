<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Envelope Follower

Module ID: `essentials.envelope_follower` (ABI 2, version 1). Category: Dynamics. Proposal 0038 (A260), section 3.7.

**Status: scaffold (MIX-0).** The ports and parameters below are the permanent contract. The DSP is a stub (bus outputs equal the inputs, CV and gate outputs are 0) until MIX-7.

Mono input `in`. `envelope` is the amplitude after `gain`, clamped to 0 to 1; `gate` is 1 while the envelope is above `threshold`. `mode`: 0 Peak, 1 RMS. No audio output.

| Port | Direction | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `in` | input | audio | sum | 0 |
| `envelope` | output | cv_uni | poly | |
| `gate` | output | gate | poly | |

Parameters (continuous ones are modulatable and automatable; stepped ones use step 1):

| Parameter | Name | Range | Default | Unit | Taper | Notes |
|---|---|---|---|---|---|---|
| `attack` | Attack | 0.1 to 500 | 5 | ms | log |  |
| `release` | Release | 1 to 5000 | 200 | ms | log |  |
| `gain` | Gain | -24 to 24 | 0 | dB | linear |  |
| `threshold` | Threshold | 0 to 1 | 0.1 | - | linear |  |
| `mode` | Mode | 0 to 1 | 0 | - | linear | stepped: 0 Peak, 1 RMS |

Tests to land with MIX-7: a 0.5 amplitude sine settles to 0.5 (Peak) and 0.354 (RMS) within 2%; time constants within 10% of the knobs; gate edges come at the threshold.

No state is saved beyond the parameters.
