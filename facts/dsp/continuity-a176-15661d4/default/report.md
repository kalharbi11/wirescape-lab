<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Edit continuity (T0.13b)

Lab commit `15661d427868c962428c12748b0fc0209bc1d5f4`; cloud container, null sink, devices off; Linux x86_64, AMD EPYC 9V45 96-Core Processor; 2026-12-01T20:45Z UTC; 48000 Hz, 256 frames; 3 repeats, worst shown.
Method: proposals/0005 sections 4–5, R7 and A50; bench/continuity/DESIGN.md. Edit position from the marks file only; "bracket" is `b1 + 1 − b0` blocks. `—` means not measured; the JSON gives the reason and every repeat. No thresholds.

| edit | witness | ch | reply | bracket | silence_ms | dip_db | time_slip_ms | jump_ratio | disturbed_ms | restarted |
|---|---|---|---|---|---|---|---|---|---|---|
| addModule unconnected | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| addModule unconnected | slip_tone | 1 | ok | 4 | — | — | 1.14e-08 | — | — | — |
| addModule unconnected | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| addModule unconnected | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| addModule unconnected | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| removeModule unconnected | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| removeModule unconnected | slip_tone | 1 | ok | 4 | — | — | 1.57e-08 | — | — | — |
| removeModule unconnected | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| removeModule unconnected | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| removeModule unconnected | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| removeModule connected | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| removeModule connected | slip_tone | 1 | ok | 4 | — | — | 1.57e-08 | — | — | — |
| removeModule connected | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| removeModule connected | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| removeModule connected | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| removeModule connected | subject | 5 | ok | 4 | — | — | — | — | — | — |
| connect signal | tone | 0 | ok | 6 | 0.0208 | 0 | — | 1 | 0 | — |
| connect signal | slip_tone | 1 | ok | 6 | — | — | -1.91e-08 | — | — | — |
| connect signal | tail | 2 | ok | 6 | 47.1 | -109 | — | 0.811 | 0 | — |
| connect signal | held_note | 3 | ok | 6 | 0.0208 | -0.621 | — | 1 | 0 | — |
| connect signal | clock | 4 | ok | 6 | — | — | 0 | 1 | 0 | — |
| connect signal | subject | 8 | ok | 6 | — | — | — | — | — | — |
| disconnect signal | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| disconnect signal | slip_tone | 1 | ok | 4 | — | — | -1.91e-08 | — | — | — |
| disconnect signal | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| disconnect signal | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| disconnect signal | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| disconnect signal | subject | 5 | ok | 4 | — | — | — | — | — | — |
| connect event | tone | 0 | ok | 5 | 0.0208 | 0 | — | 1 | 0 | — |
| connect event | slip_tone | 1 | ok | 5 | — | — | 1.14e-08 | — | — | — |
| connect event | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| connect event | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| connect event | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| connect event | subject | 6 | ok | 5 | — | — | — | — | — | False |
| disconnect event | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| disconnect event | slip_tone | 1 | ok | 4 | — | — | 1.57e-08 | — | — | — |
| disconnect event | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| disconnect event | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| disconnect event | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| disconnect event | subject | 7 | ok | 4 | — | — | — | — | — | — |
| connect modulation | tone | 0 | ok | 5 | 0.0208 | 0 | — | 1 | 0 | — |
| connect modulation | slip_tone | 1 | ok | 5 | — | — | -1.07e-08 | — | — | — |
| connect modulation | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| connect modulation | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| connect modulation | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| connect modulation | subject | 6 | ok | 5 | — | — | — | — | — | — |
| disconnect modulation | tone | 0 | ok | 5 | 0.0208 | 0 | — | 1 | 0 | — |
| disconnect modulation | slip_tone | 1 | ok | 5 | — | — | 1.14e-08 | — | — | — |
| disconnect modulation | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| disconnect modulation | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| disconnect modulation | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| disconnect modulation | subject | 5 | ok | 5 | — | — | — | — | — | — |
| setModAmount | tone | 0 | ok | 1 | 0.0208 | 0 | — | 1 | 0 | — |
| setModAmount | slip_tone | 1 | ok | 1 | — | — | 8.45e-09 | — | — | — |
| setModAmount | tail | 2 | ok | 1 | 47.1 | -109 | — | 0.811 | 0 | — |
| setModAmount | held_note | 3 | ok | 1 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setModAmount | clock | 4 | ok | 1 | — | — | 0 | 1 | 0 | — |
| setModAmount | subject | 5 | ok | 1 | — | — | — | — | — | — |
| ccMap.set | tone | 0 | ok | 1 | 0.0208 | 0 | — | 1 | 0 | — |
| ccMap.set | slip_tone | 1 | ok | 1 | — | — | 8.45e-09 | — | — | — |
| ccMap.set | tail | 2 | ok | 1 | 47.1 | -109 | — | 0.811 | 0 | — |
| ccMap.set | held_note | 3 | ok | 1 | 0.0208 | -0.621 | — | 1 | 0 | — |
| ccMap.set | clock | 4 | ok | 1 | — | — | 0 | 1 | 0 | — |
| loadGraph identical | tone | 0 | ok | 8 | 6.04 | -inf | — | 1 | 1.03e+03 | — |
| loadGraph identical | slip_tone | 1 | ok | 8 | — | — | -36 | — | — | — |
| loadGraph identical | tail | 2 | ok | 8 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph identical | held_note | 3 | ok | 8 | 1.02e+03 | -148 | — | 1 | 1.03e+03 | — |
| loadGraph identical | clock | 4 | ok | 8 | — | — | 74.7 | 1 | 1.01e+03 | — |
| loadGraph identical | subject | 5 | ok | 8 | — | — | — | — | — | True |
| loadGraph Groove steps | tone | 0 | ok | 8 | 6.04 | -inf | — | 1 | 25.9 | — |
| loadGraph Groove steps | slip_tone | 1 | ok | 8 | — | — | -36 | — | — | — |
| loadGraph Groove steps | tail | 2 | ok | 8 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph Groove steps | held_note | 3 | ok | 8 | 1.02e+03 | -149 | — | 1 | 1.03e+03 | — |
| loadGraph Groove steps | clock | 4 | ok | 8 | — | — | 80 | 1 | 1.01e+03 | — |
| loadGraph Groove steps | subject | 7 | ok | 8 | — | — | — | — | — | True |
| loadGraph Groove length | tone | 0 | ok | 7 | 6.04 | -inf | — | 1 | 25.9 | — |
| loadGraph Groove length | slip_tone | 1 | ok | 7 | — | — | -36 | — | — | — |
| loadGraph Groove length | tail | 2 | ok | 7 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph Groove length | held_note | 3 | ok | 7 | 1.02e+03 | -147 | — | 1 | 1.03e+03 | — |
| loadGraph Groove length | clock | 4 | ok | 7 | — | — | 64 | 1 | 1.01e+03 | — |
| loadGraph Groove length | subject | 7 | ok | 7 | — | — | — | — | — | True |
| loadGraph voice count | tone | 0 | ok | 7 | 6.04 | -inf | — | 1 | 1.03e+03 | — |
| loadGraph voice count | slip_tone | 1 | ok | 7 | — | — | -41.3 | — | — | — |
| loadGraph voice count | tail | 2 | ok | 7 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph voice count | held_note | 3 | ok | 7 | 1.02e+03 | -150 | — | 1 | 1.03e+03 | — |
| loadGraph voice count | clock | 4 | ok | 7 | — | — | 74.7 | 1 | 1.03e+03 | — |
| loadGraph voice count | subject | 3 | ok | 7 | — | — | — | — | — | — |
| loadGraph OSC In row | tone | 0 | ok | 7 | 6.04 | -inf | — | 1 | 1.03e+03 | — |
| loadGraph OSC In row | slip_tone | 1 | ok | 7 | — | — | -36 | — | — | — |
| loadGraph OSC In row | tail | 2 | ok | 7 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph OSC In row | held_note | 3 | ok | 7 | 1.02e+03 | -148 | — | 1 | 1.03e+03 | — |
| loadGraph OSC In row | clock | 4 | ok | 7 | — | — | 69.3 | 1 | 1.01e+03 | — |
| loadGraph one parameter | tone | 0 | ok | 8 | 6.04 | -inf | — | 1 | 1.03e+03 | — |
| loadGraph one parameter | slip_tone | 1 | ok | 8 | — | — | -36 | — | — | — |
| loadGraph one parameter | tail | 2 | ok | 8 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph one parameter | held_note | 3 | ok | 8 | 1.02e+03 | -147 | — | 1 | 1.03e+03 | — |
| loadGraph one parameter | clock | 4 | ok | 8 | — | — | 74.7 | 1 | 1.01e+03 | — |
| loadGraph one parameter | subject | 5 | ok | 8 | — | — | — | — | — | — |
| loadGraph deleted module | tone | 0 | ok | 8 | 6.04 | -inf | — | 1 | 1.03e+03 | — |
| loadGraph deleted module | slip_tone | 1 | ok | 8 | — | — | -36 | — | — | — |
| loadGraph deleted module | tail | 2 | ok | 8 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph deleted module | held_note | 3 | ok | 8 | 1.02e+03 | -148 | — | 1 | 1.03e+03 | — |
| loadGraph deleted module | clock | 4 | ok | 8 | — | — | 69.3 | 1 | 1.01e+03 | — |
| loadGraph restored module | tone | 0 | ok | 7 | 6.04 | -160 | — | 1 | 25.9 | — |
| loadGraph restored module | slip_tone | 1 | ok | 7 | — | — | -36 | — | — | — |
| loadGraph restored module | tail | 2 | ok | 7 | 256 | -inf | — | 0.941 | 1.03e+03 | — |
| loadGraph restored module | held_note | 3 | ok | 7 | 1.02e+03 | -147 | — | 1 | 1.03e+03 | — |
| loadGraph restored module | clock | 4 | ok | 7 | — | — | 64 | 1 | 1.01e+03 | — |
| setBufferFrames | tone | 0 | ok | 3 | 0.0208 | 0 | — | 1 | 0 | — |
| setBufferFrames | slip_tone | 1 | ok | 3 | — | — | -1.61e-08 | — | — | — |
| setBufferFrames | tail | 2 | ok | 3 | 47.1 | -109 | — | 0.811 | 0 | — |
| setBufferFrames | held_note | 3 | ok | 3 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setBufferFrames | clock | 4 | ok | 3 | — | — | 0 | 1 | 0 | — |
| panic | tone | 0 | ok | 1 | 0.0208 | -1.09 | — | 7.08 | 1.01e+03 | — |
| panic | slip_tone | 1 | ok | 1 | — | — | 42.7 | — | — | — |
| panic | tail | 2 | ok | 1 | 250 | -inf | — | 0.941 | 1.01e+03 | — |
| panic | held_note | 3 | ok | 1 | 1.01e+03 | -147 | — | 17.3 | 1.01e+03 | — |
| panic | clock | 4 | ok | 1 | — | — | 42.7 | 1.1 | 1.01e+03 | — |
| panic | subject | 3 | ok | 1 | — | — | — | — | — | — |
| applyGraph identical | tone | 0 | ok | 5 | 0.0208 | 1.93e-15 | — | 1 | 0 | — |
| applyGraph identical | slip_tone | 1 | ok | 5 | — | — | 1.14e-08 | — | — | — |
| applyGraph identical | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph identical | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph identical | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| applyGraph identical | subject | 5 | ok | 5 | — | — | — | — | — | False |
| applyGraph Groove steps | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph Groove steps | slip_tone | 1 | ok | 4 | — | — | -1.29e-08 | — | — | — |
| applyGraph Groove steps | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph Groove steps | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph Groove steps | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| applyGraph Groove steps | subject | 7 | ok | 4 | — | — | — | — | — | — |
| applyGraph Groove length | tone | 0 | ok | 5 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph Groove length | slip_tone | 1 | ok | 5 | — | — | 1.57e-08 | — | — | — |
| applyGraph Groove length | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph Groove length | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph Groove length | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| applyGraph Groove length | subject | 7 | ok | 5 | — | — | — | — | — | — |
| applyGraph voice count | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph voice count | slip_tone | 1 | ok | 4 | — | — | 1.57e-08 | — | — | — |
| applyGraph voice count | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph voice count | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph voice count | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| applyGraph voice count | subject | 3 | ok | 4 | — | — | — | — | — | False |
| applyGraph OSC In row | tone | 0 | ok | 5 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph OSC In row | slip_tone | 1 | ok | 5 | — | — | 1.57e-08 | — | — | — |
| applyGraph OSC In row | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph OSC In row | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph OSC In row | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| applyGraph one parameter | tone | 0 | ok | 5 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph one parameter | slip_tone | 1 | ok | 5 | — | — | -1.07e-08 | — | — | — |
| applyGraph one parameter | tail | 2 | ok | 5 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph one parameter | held_note | 3 | ok | 5 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph one parameter | clock | 4 | ok | 5 | — | — | 0 | 1 | 0 | — |
| applyGraph one parameter | subject | 5 | ok | 5 | — | — | — | — | — | — |
| applyGraph deleted module | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph deleted module | slip_tone | 1 | ok | 4 | — | — | 1.57e-08 | — | — | — |
| applyGraph deleted module | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph deleted module | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph deleted module | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| applyGraph restored module | tone | 0 | ok | 4 | 0.0208 | 0 | — | 1 | 0 | — |
| applyGraph restored module | slip_tone | 1 | ok | 4 | — | — | 1.57e-08 | — | — | — |
| applyGraph restored module | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 0 | — |
| applyGraph restored module | held_note | 3 | ok | 4 | 0.0208 | -0.621 | — | 1 | 0 | — |
| applyGraph restored module | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| setData Groove pattern | tone | 0 | invalid | 1 | 0.0208 | 0 | — | 1 | 0 | — |
| setData Groove pattern | slip_tone | 1 | invalid | 1 | — | — | -1.61e-08 | — | — | — |
| setData Groove pattern | tail | 2 | invalid | 1 | 47.1 | -109 | — | 0.811 | 0 | — |
| setData Groove pattern | held_note | 3 | invalid | 1 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setData Groove pattern | clock | 4 | invalid | 1 | — | — | 0 | 1 | 0 | — |
| setData Groove pattern | subject | 7 | invalid | 1 | — | — | — | — | — | — |
| setData OSC In routes | tone | 0 | invalid | 1 | 0.0208 | 0 | — | 1 | 0 | — |
| setData OSC In routes | slip_tone | 1 | invalid | 1 | — | — | -1.61e-08 | — | — | — |
| setData OSC In routes | tail | 2 | invalid | 1 | 47.1 | -109 | — | 0.811 | 0 | — |
| setData OSC In routes | held_note | 3 | invalid | 1 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setData OSC In routes | clock | 4 | invalid | 1 | — | — | 0 | 1 | 0 | — |
| setData CC to CV mapping | tone | 0 | invalid | 1 | 0.0208 | 0 | — | 1 | 0 | — |
| setData CC to CV mapping | slip_tone | 1 | invalid | 1 | — | — | -1.61e-08 | — | — | — |
| setData CC to CV mapping | tail | 2 | invalid | 1 | 47.1 | -109 | — | 0.811 | 0 | — |
| setData CC to CV mapping | held_note | 3 | invalid | 1 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setData CC to CV mapping | clock | 4 | invalid | 1 | — | — | 0 | 1 | 0 | — |
| setTransport bpm | tone | 0 | ok | 1 | 0.0208 | 0 | — | 1 | 0 | — |
| setTransport bpm | slip_tone | 1 | ok | 1 | — | — | 8.45e-09 | — | — | — |
| setTransport bpm | tail | 2 | ok | 1 | 47.1 | -109 | — | 0.811 | 0 | — |
| setTransport bpm | held_note | 3 | ok | 1 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setTransport bpm | clock | 4 | ok | 1 | — | — | 0 | 1 | 0 | — |
| latency compensation limit | tone | 0 | ok | 6 | 0.0208 | 0 | — | 1 | 0 | — |
| latency compensation limit | slip_tone | 1 | ok | 6 | — | — | -1.72e-08 | — | — | — |
| latency compensation limit | tail | 2 | ok | 6 | 47.1 | -109 | — | 0.811 | 0 | — |
| latency compensation limit | held_note | 3 | ok | 6 | 0.0208 | -0.621 | — | 1 | 0 | — |
| latency compensation limit | clock | 4 | ok | 6 | — | — | 0 | 1 | 0 | — |

## Aligned no-edit comparison by repeat

| edit | witness | repeat | report only | identical | first mismatch (samples) | silence_ms | dip_db | time_slip_ms | jump_ratio |
|---|---|---|---|---|---|---|---|---|---|
| addModule unconnected | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | slip_tone | 1 |  | True | — | — | — | 0 | — |
| addModule unconnected | slip_tone | 2 |  | True | — | — | — | 0 | — |
| addModule unconnected | slip_tone | 3 |  | True | — | — | — | 0 | — |
| addModule unconnected | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| addModule unconnected | clock | 1 |  | True | — | — | — | 0 | 1 |
| addModule unconnected | clock | 2 |  | True | — | — | — | 0 | 1 |
| addModule unconnected | clock | 3 |  | True | — | — | — | 0 | 1 |
| removeModule unconnected | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | slip_tone | 1 |  | True | — | — | — | 0 | — |
| removeModule unconnected | slip_tone | 2 |  | True | — | — | — | 0 | — |
| removeModule unconnected | slip_tone | 3 |  | True | — | — | — | 0 | — |
| removeModule unconnected | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| removeModule unconnected | clock | 1 |  | True | — | — | — | 0 | 1 |
| removeModule unconnected | clock | 2 |  | True | — | — | — | 0 | 1 |
| removeModule unconnected | clock | 3 |  | True | — | — | — | 0 | 1 |
| removeModule connected | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | slip_tone | 1 |  | True | — | — | — | 0 | — |
| removeModule connected | slip_tone | 2 |  | True | — | — | — | 0 | — |
| removeModule connected | slip_tone | 3 |  | True | — | — | — | 0 | — |
| removeModule connected | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| removeModule connected | clock | 1 |  | True | — | — | — | 0 | 1 |
| removeModule connected | clock | 2 |  | True | — | — | — | 0 | 1 |
| removeModule connected | clock | 3 |  | True | — | — | — | 0 | 1 |
| connect signal | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| connect signal | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| connect signal | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| connect signal | slip_tone | 1 |  | True | — | — | — | 0 | — |
| connect signal | slip_tone | 2 |  | True | — | — | — | 0 | — |
| connect signal | slip_tone | 3 |  | True | — | — | — | 0 | — |
| connect signal | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| connect signal | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| connect signal | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| connect signal | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| connect signal | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| connect signal | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| connect signal | clock | 1 |  | True | — | — | — | 0 | 1 |
| connect signal | clock | 2 |  | True | — | — | — | 0 | 1 |
| connect signal | clock | 3 |  | True | — | — | — | 0 | 1 |
| disconnect signal | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | slip_tone | 1 |  | True | — | — | — | 0 | — |
| disconnect signal | slip_tone | 2 |  | True | — | — | — | 0 | — |
| disconnect signal | slip_tone | 3 |  | True | — | — | — | 0 | — |
| disconnect signal | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect signal | clock | 1 |  | True | — | — | — | 0 | 1 |
| disconnect signal | clock | 2 |  | True | — | — | — | 0 | 1 |
| disconnect signal | clock | 3 |  | True | — | — | — | 0 | 1 |
| connect event | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| connect event | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| connect event | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| connect event | slip_tone | 1 |  | True | — | — | — | 0 | — |
| connect event | slip_tone | 2 |  | True | — | — | — | 0 | — |
| connect event | slip_tone | 3 |  | True | — | — | — | 0 | — |
| connect event | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| connect event | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| connect event | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| connect event | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| connect event | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| connect event | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| connect event | clock | 1 |  | True | — | — | — | 0 | 1 |
| connect event | clock | 2 |  | True | — | — | — | 0 | 1 |
| connect event | clock | 3 |  | True | — | — | — | 0 | 1 |
| disconnect event | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | slip_tone | 1 |  | True | — | — | — | 0 | — |
| disconnect event | slip_tone | 2 |  | True | — | — | — | 0 | — |
| disconnect event | slip_tone | 3 |  | True | — | — | — | 0 | — |
| disconnect event | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect event | clock | 1 |  | True | — | — | — | 0 | 1 |
| disconnect event | clock | 2 |  | True | — | — | — | 0 | 1 |
| disconnect event | clock | 3 |  | True | — | — | — | 0 | 1 |
| connect modulation | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | slip_tone | 1 |  | True | — | — | — | 0 | — |
| connect modulation | slip_tone | 2 |  | True | — | — | — | 0 | — |
| connect modulation | slip_tone | 3 |  | True | — | — | — | 0 | — |
| connect modulation | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| connect modulation | clock | 1 |  | True | — | — | — | 0 | 1 |
| connect modulation | clock | 2 |  | True | — | — | — | 0 | 1 |
| connect modulation | clock | 3 |  | True | — | — | — | 0 | 1 |
| disconnect modulation | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | slip_tone | 1 |  | True | — | — | — | 0 | — |
| disconnect modulation | slip_tone | 2 |  | True | — | — | — | 0 | — |
| disconnect modulation | slip_tone | 3 |  | True | — | — | — | 0 | — |
| disconnect modulation | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| disconnect modulation | clock | 1 |  | True | — | — | — | 0 | 1 |
| disconnect modulation | clock | 2 |  | True | — | — | — | 0 | 1 |
| disconnect modulation | clock | 3 |  | True | — | — | — | 0 | 1 |
| setModAmount | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setModAmount | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setModAmount | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setModAmount | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setModAmount | clock | 1 |  | True | — | — | — | 0 | 1 |
| setModAmount | clock | 2 |  | True | — | — | — | 0 | 1 |
| setModAmount | clock | 3 |  | True | — | — | — | 0 | 1 |
| ccMap.set | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | slip_tone | 1 |  | True | — | — | — | 0 | — |
| ccMap.set | slip_tone | 2 |  | True | — | — | — | 0 | — |
| ccMap.set | slip_tone | 3 |  | True | — | — | — | 0 | — |
| ccMap.set | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| ccMap.set | clock | 1 |  | True | — | — | — | 0 | 1 |
| ccMap.set | clock | 2 |  | True | — | — | — | 0 | 1 |
| ccMap.set | clock | 3 |  | True | — | — | — | 0 | 1 |
| loadGraph identical | tone | 1 |  | False | 256 | 0.479 | -inf | — | 1 |
| loadGraph identical | tone | 2 |  | False | 768 | 0.479 | -164 | — | 1 |
| loadGraph identical | tone | 3 |  | False | 512 | 0.479 | -inf | — | 1 |
| loadGraph identical | slip_tone | 1 |  | False | 256 | — | — | -36 | — |
| loadGraph identical | slip_tone | 2 |  | False | 768 | — | — | -30.7 | — |
| loadGraph identical | slip_tone | 3 |  | False | 512 | — | — | -25.3 | — |
| loadGraph identical | tail | 1 |  | False | 256 | 96.5 | -inf | — | 1 |
| loadGraph identical | tail | 2 |  | False | 768 | 91.2 | -inf | — | 1 |
| loadGraph identical | tail | 3 |  | False | 512 | 85.9 | -inf | — | 1 |
| loadGraph identical | held_note | 1 |  | False | 256 | 12.5 | -137 | — | 1 |
| loadGraph identical | held_note | 2 |  | False | 768 | 12.5 | -137 | — | 1 |
| loadGraph identical | held_note | 3 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph identical | clock | 1 |  | False | 1025 | — | — | -186 | 1 |
| loadGraph identical | clock | 2 |  | False | 1537 | — | — | -181 | 1 |
| loadGraph identical | clock | 3 |  | False | 1281 | — | — | -175 | 1 |
| loadGraph Groove steps | tone | 1 |  | False | 256 | 0.479 | -inf | — | 1 |
| loadGraph Groove steps | tone | 2 |  | False | 768 | 0.479 | -inf | — | 1 |
| loadGraph Groove steps | tone | 3 |  | False | 256 | 0.479 | -inf | — | 1 |
| loadGraph Groove steps | slip_tone | 1 |  | False | 256 | — | — | -36 | — |
| loadGraph Groove steps | slip_tone | 2 |  | False | 768 | — | — | -36 | — |
| loadGraph Groove steps | slip_tone | 3 |  | False | 256 | — | — | -20 | — |
| loadGraph Groove steps | tail | 1 |  | False | 256 | 96.5 | -inf | — | 1 |
| loadGraph Groove steps | tail | 2 |  | False | 768 | 96.5 | -inf | — | 1 |
| loadGraph Groove steps | tail | 3 |  | False | 256 | 80.5 | -inf | — | 1 |
| loadGraph Groove steps | held_note | 1 |  | False | 256 | 12.5 | -137 | — | 1 |
| loadGraph Groove steps | held_note | 2 |  | False | 768 | 12.5 | -137 | — | 1 |
| loadGraph Groove steps | held_note | 3 |  | False | 256 | 12.5 | -137 | — | 1 |
| loadGraph Groove steps | clock | 1 |  | False | 1025 | — | — | -186 | 1 |
| loadGraph Groove steps | clock | 2 |  | False | 1537 | — | — | -186 | 1 |
| loadGraph Groove steps | clock | 3 |  | False | 1025 | — | — | -170 | 1 |
| loadGraph Groove length | tone | 1 |  | False | 256 | 0.479 | -inf | — | 1 |
| loadGraph Groove length | tone | 2 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph Groove length | tone | 3 |  | False | 256 | 0.479 | -inf | — | 1 |
| loadGraph Groove length | slip_tone | 1 |  | False | 256 | — | — | -36 | — |
| loadGraph Groove length | slip_tone | 2 |  | False | 512 | — | — | -36 | — |
| loadGraph Groove length | slip_tone | 3 |  | False | 256 | — | — | -36 | — |
| loadGraph Groove length | tail | 1 |  | False | 256 | 96.5 | -inf | — | 1 |
| loadGraph Groove length | tail | 2 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph Groove length | tail | 3 |  | False | 256 | 96.5 | -inf | — | 1 |
| loadGraph Groove length | held_note | 1 |  | False | 256 | 12.5 | -137 | — | 1 |
| loadGraph Groove length | held_note | 2 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph Groove length | held_note | 3 |  | False | 256 | 12.5 | -137 | — | 1 |
| loadGraph Groove length | clock | 1 |  | False | 1025 | — | — | -186 | 1 |
| loadGraph Groove length | clock | 2 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph Groove length | clock | 3 |  | False | 1025 | — | — | -186 | 1 |
| loadGraph voice count | tone | 1 |  | False | 512 | 0.479 | -inf | — | 1 |
| loadGraph voice count | tone | 2 |  | False | 512 | 0.479 | -inf | — | 1 |
| loadGraph voice count | tone | 3 |  | False | 512 | 0.479 | -inf | — | 1 |
| loadGraph voice count | slip_tone | 1 |  | False | 512 | — | — | -25.3 | — |
| loadGraph voice count | slip_tone | 2 |  | False | 512 | — | — | -41.3 | — |
| loadGraph voice count | slip_tone | 3 |  | False | 512 | — | — | -30.7 | — |
| loadGraph voice count | tail | 1 |  | False | 512 | 85.9 | -inf | — | 1 |
| loadGraph voice count | tail | 2 |  | False | 512 | 102 | -inf | — | 1 |
| loadGraph voice count | tail | 3 |  | False | 512 | 91.2 | -inf | — | 1 |
| loadGraph voice count | held_note | 1 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph voice count | held_note | 2 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph voice count | held_note | 3 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph voice count | clock | 1 |  | False | 1281 | — | — | -175 | 1 |
| loadGraph voice count | clock | 2 |  | False | 512 | — | — | -191 | 1 |
| loadGraph voice count | clock | 3 |  | False | 1281 | — | — | -181 | 1 |
| loadGraph OSC In row | tone | 1 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph OSC In row | tone | 2 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph OSC In row | tone | 3 |  | False | 512 | 0.479 | -inf | — | 1 |
| loadGraph OSC In row | slip_tone | 1 |  | False | 512 | — | — | -36 | — |
| loadGraph OSC In row | slip_tone | 2 |  | False | 512 | — | — | -36 | — |
| loadGraph OSC In row | slip_tone | 3 |  | False | 512 | — | — | -30.7 | — |
| loadGraph OSC In row | tail | 1 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph OSC In row | tail | 2 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph OSC In row | tail | 3 |  | False | 512 | 91.2 | -inf | — | 1 |
| loadGraph OSC In row | held_note | 1 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph OSC In row | held_note | 2 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph OSC In row | held_note | 3 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph OSC In row | clock | 1 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph OSC In row | clock | 2 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph OSC In row | clock | 3 |  | False | 1281 | — | — | -181 | 1 |
| loadGraph one parameter | tone | 1 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph one parameter | tone | 2 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph one parameter | tone | 3 |  | False | 768 | 0.479 | -inf | — | 1 |
| loadGraph one parameter | slip_tone | 1 |  | False | 512 | — | — | -36 | — |
| loadGraph one parameter | slip_tone | 2 |  | False | 512 | — | — | -36 | — |
| loadGraph one parameter | slip_tone | 3 |  | False | 768 | — | — | -25.3 | — |
| loadGraph one parameter | tail | 1 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph one parameter | tail | 2 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph one parameter | tail | 3 |  | False | 768 | 85.9 | -inf | — | 1 |
| loadGraph one parameter | held_note | 1 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph one parameter | held_note | 2 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph one parameter | held_note | 3 |  | False | 768 | 12.5 | -137 | — | 1 |
| loadGraph one parameter | clock | 1 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph one parameter | clock | 2 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph one parameter | clock | 3 |  | False | 1537 | — | — | -175 | 1 |
| loadGraph deleted module | tone | 1 |  | False | 768 | 0.479 | -164 | — | 1 |
| loadGraph deleted module | tone | 2 |  | False | 768 | 0.479 | -164 | — | 1 |
| loadGraph deleted module | tone | 3 |  | False | 256 | 0.479 | -inf | — | 1 |
| loadGraph deleted module | slip_tone | 1 |  | False | 768 | — | — | -30.7 | — |
| loadGraph deleted module | slip_tone | 2 |  | False | 768 | — | — | -30.7 | — |
| loadGraph deleted module | slip_tone | 3 |  | False | 256 | — | — | -36 | — |
| loadGraph deleted module | tail | 1 |  | False | 768 | 91.2 | -inf | — | 1 |
| loadGraph deleted module | tail | 2 |  | False | 768 | 91.2 | -inf | — | 1 |
| loadGraph deleted module | tail | 3 |  | False | 256 | 96.5 | -inf | — | 1 |
| loadGraph deleted module | held_note | 1 |  | False | 768 | 12.5 | -137 | — | 1 |
| loadGraph deleted module | held_note | 2 |  | False | 768 | 12.5 | -137 | — | 1 |
| loadGraph deleted module | held_note | 3 |  | False | 256 | 12.5 | -137 | — | 1 |
| loadGraph deleted module | clock | 1 |  | False | 1537 | — | — | -181 | 1 |
| loadGraph deleted module | clock | 2 |  | False | 1537 | — | — | -181 | 1 |
| loadGraph deleted module | clock | 3 |  | False | 1025 | — | — | -186 | 1 |
| loadGraph restored module | tone | 1 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph restored module | tone | 2 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph restored module | tone | 3 |  | False | 512 | 0.479 | -160 | — | 1 |
| loadGraph restored module | slip_tone | 1 |  | False | 512 | — | — | -36 | — |
| loadGraph restored module | slip_tone | 2 |  | False | 512 | — | — | -36 | — |
| loadGraph restored module | slip_tone | 3 |  | False | 512 | — | — | -36 | — |
| loadGraph restored module | tail | 1 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph restored module | tail | 2 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph restored module | tail | 3 |  | False | 512 | 96.5 | -inf | — | 1 |
| loadGraph restored module | held_note | 1 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph restored module | held_note | 2 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph restored module | held_note | 3 |  | False | 512 | 12.5 | -137 | — | 1 |
| loadGraph restored module | clock | 1 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph restored module | clock | 2 |  | False | 1281 | — | — | -186 | 1 |
| loadGraph restored module | clock | 3 |  | False | 1281 | — | — | -186 | 1 |
| setBufferFrames | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setBufferFrames | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setBufferFrames | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setBufferFrames | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames | clock | 1 |  | True | — | — | — | 0 | 1 |
| setBufferFrames | clock | 2 |  | True | — | — | — | 0 | 1 |
| setBufferFrames | clock | 3 |  | True | — | — | — | 0 | 1 |
| panic | tone | 1 |  | False | 0 | 0 | 0 | — | 1 |
| panic | tone | 2 |  | False | 0 | 0.0208 | -0.382 | — | 7.08 |
| panic | tone | 3 |  | False | 0 | 0.0208 | -1.09 | — | 6.08 |
| panic | slip_tone | 1 |  | False | 0 | — | — | 32 | — |
| panic | slip_tone | 2 |  | False | 0 | — | — | 37.3 | — |
| panic | slip_tone | 3 |  | False | 0 | — | — | 42.7 | — |
| panic | tail | 1 |  | False | 0 | 110 | -inf | — | 1 |
| panic | tail | 2 |  | False | 0 | 110 | -inf | — | 1 |
| panic | tail | 3 |  | False | 0 | 110 | -inf | — | 1 |
| panic | held_note | 1 |  | False | 0 | 12.5 | -137 | — | 7.48 |
| panic | held_note | 2 |  | False | 0 | 12.5 | -137 | — | 8.6 |
| panic | held_note | 3 |  | False | 0 | 12.5 | -137 | — | 17.3 |
| panic | clock | 1 |  | False | 0 | — | — | 32 | 1.1 |
| panic | clock | 2 |  | False | 0 | — | — | 37.3 | 1.1 |
| panic | clock | 3 |  | False | 0 | — | — | 42.7 | 1.1 |
| applyGraph identical | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph identical | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph identical | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph identical | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph identical | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph identical | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph identical | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph Groove steps | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph Groove steps | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph Groove steps | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph Groove steps | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove steps | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph Groove steps | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph Groove steps | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph Groove length | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph Groove length | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph Groove length | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph Groove length | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph Groove length | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph Groove length | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph Groove length | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph voice count | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph voice count | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph voice count | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph voice count | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph voice count | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph voice count | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph voice count | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph OSC In row | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph OSC In row | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph OSC In row | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph OSC In row | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph OSC In row | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph OSC In row | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph OSC In row | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph one parameter | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph one parameter | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph one parameter | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph one parameter | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph one parameter | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph one parameter | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph one parameter | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph deleted module | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph deleted module | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph deleted module | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph deleted module | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph deleted module | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph deleted module | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph deleted module | clock | 3 |  | True | — | — | — | 0 | 1 |
| applyGraph restored module | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | slip_tone | 1 |  | True | — | — | — | 0 | — |
| applyGraph restored module | slip_tone | 2 |  | True | — | — | — | 0 | — |
| applyGraph restored module | slip_tone | 3 |  | True | — | — | — | 0 | — |
| applyGraph restored module | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| applyGraph restored module | clock | 1 |  | True | — | — | — | 0 | 1 |
| applyGraph restored module | clock | 2 |  | True | — | — | — | 0 | 1 |
| applyGraph restored module | clock | 3 |  | True | — | — | — | 0 | 1 |
| setData Groove pattern | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setData Groove pattern | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setData Groove pattern | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setData Groove pattern | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setData Groove pattern | clock | 1 |  | True | — | — | — | 0 | 1 |
| setData Groove pattern | clock | 2 |  | True | — | — | — | 0 | 1 |
| setData Groove pattern | clock | 3 |  | True | — | — | — | 0 | 1 |
| setData OSC In routes | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setData OSC In routes | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setData OSC In routes | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setData OSC In routes | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setData OSC In routes | clock | 1 |  | True | — | — | — | 0 | 1 |
| setData OSC In routes | clock | 2 |  | True | — | — | — | 0 | 1 |
| setData OSC In routes | clock | 3 |  | True | — | — | — | 0 | 1 |
| setData CC to CV mapping | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setData CC to CV mapping | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setData CC to CV mapping | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setData CC to CV mapping | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setData CC to CV mapping | clock | 1 |  | True | — | — | — | 0 | 1 |
| setData CC to CV mapping | clock | 2 |  | True | — | — | — | 0 | 1 |
| setData CC to CV mapping | clock | 3 |  | True | — | — | — | 0 | 1 |
| setTransport bpm | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setTransport bpm | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setTransport bpm | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setTransport bpm | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setTransport bpm | clock | 1 |  | True | — | — | — | 0 | 1 |
| setTransport bpm | clock | 2 |  | True | — | — | — | 0 | 1 |
| setTransport bpm | clock | 3 |  | True | — | — | — | 0 | 1 |
| latency compensation limit | tone | 1 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | tone | 2 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | tone | 3 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | slip_tone | 1 | yes | True | — | — | — | 0 | — |
| latency compensation limit | slip_tone | 2 | yes | True | — | — | — | 0 | — |
| latency compensation limit | slip_tone | 3 | yes | True | — | — | — | 0 | — |
| latency compensation limit | tail | 1 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | tail | 2 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | tail | 3 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | held_note | 1 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | held_note | 2 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | held_note | 3 | yes | True | — | 0 | 0 | — | 1 |
| latency compensation limit | clock | 1 | yes | True | — | — | — | 0 | 1 |
| latency compensation limit | clock | 2 | yes | True | — | — | — | 0 | 1 |
| latency compensation limit | clock | 3 | yes | True | — | — | — | 0 | 1 |

## Not measured (not supported today)

