<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Edit continuity (T0.13b)

Lab commit `15661d427868c962428c12748b0fc0209bc1d5f4`; cloud container, null sink, devices off; Linux x86_64, Intel(R) Xeon(R) 6973P-C; 2026-12-01T20:44Z UTC; 48000 Hz, 256 frames; 3 repeats, worst shown.
Method: proposals/0005 sections 4–5, R7 and A50; bench/continuity/DESIGN.md. Edit position from the marks file only; "bracket" is `b1 + 1 − b0` blocks. `—` means not measured; the JSON gives the reason and every repeat. No thresholds.

| edit | witness | ch | reply | bracket | silence_ms | dip_db | time_slip_ms | jump_ratio | disturbed_ms | restarted |
|---|---|---|---|---|---|---|---|---|---|---|
| setBufferFrames smaller | tone | 0 | ok | 2 | 0.0208 | 1.93e-15 | — | 1 | 0 | — |
| setBufferFrames smaller | slip_tone | 1 | ok | 2 | — | — | 8.18e-09 | — | — | — |
| setBufferFrames smaller | tail | 2 | ok | 2 | 47.1 | -109 | — | 0.811 | 0 | — |
| setBufferFrames smaller | held_note | 3 | ok | 2 | 0.0208 | -0.621 | — | 1 | 0 | — |
| setBufferFrames smaller | clock | 4 | ok | 2 | — | — | 0 | 1 | 0 | — |
| setBufferFrames larger | tone | 0 | ok | 4 | 0.0208 | -24.7 | — | 7.06 | 9.98 | — |
| setBufferFrames larger | slip_tone | 1 | ok | 4 | — | — | 1.63e-08 | — | — | — |
| setBufferFrames larger | tail | 2 | ok | 4 | 47.1 | -109 | — | 0.811 | 9.98 | — |
| setBufferFrames larger | held_note | 3 | ok | 4 | 0.0208 | -28.3 | — | 14.1 | 9.98 | — |
| setBufferFrames larger | clock | 4 | ok | 4 | — | — | 0 | 1 | 0 | — |
| setBufferFrames larger | slew | 9 | ok | 4 | 0 | -23.9 | — | 1.94e+05 | 9.98 | — |

## Aligned no-edit comparison by repeat

| edit | witness | repeat | report only | identical | first mismatch (samples) | silence_ms | dip_db | time_slip_ms | jump_ratio |
|---|---|---|---|---|---|---|---|---|---|
| setBufferFrames smaller | tone | 1 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | tone | 2 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | tone | 3 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | slip_tone | 1 |  | True | — | — | — | 0 | — |
| setBufferFrames smaller | slip_tone | 2 |  | True | — | — | — | 0 | — |
| setBufferFrames smaller | slip_tone | 3 |  | True | — | — | — | 0 | — |
| setBufferFrames smaller | tail | 1 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | tail | 2 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | tail | 3 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | held_note | 1 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | held_note | 2 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | held_note | 3 |  | True | — | 0 | 0 | — | 1 |
| setBufferFrames smaller | clock | 1 |  | True | — | — | — | 0 | 1 |
| setBufferFrames smaller | clock | 2 |  | True | — | — | — | 0 | 1 |
| setBufferFrames smaller | clock | 3 |  | True | — | — | — | 0 | 1 |
| setBufferFrames larger | tone | 1 |  | False | 0 | 0 | -23.8 | — | 7.06 |
| setBufferFrames larger | tone | 2 |  | False | 512 | 0 | -24.7 | — | 1 |
| setBufferFrames larger | tone | 3 |  | False | 256 | 0 | -24.7 | — | 1 |
| setBufferFrames larger | slip_tone | 1 |  | False | 0 | — | — | 0 | — |
| setBufferFrames larger | slip_tone | 2 |  | False | 512 | — | — | 0 | — |
| setBufferFrames larger | slip_tone | 3 |  | False | 256 | — | — | 0 | — |
| setBufferFrames larger | tail | 1 |  | False | 0 | 0.0208 | -24.3 | — | 1 |
| setBufferFrames larger | tail | 2 |  | False | 512 | 0 | -25.7 | — | 1 |
| setBufferFrames larger | tail | 3 |  | False | 256 | 0 | -25.7 | — | 1 |
| setBufferFrames larger | held_note | 1 |  | False | 0 | 0 | -23.5 | — | 4.57 |
| setBufferFrames larger | held_note | 2 |  | False | 512 | 0 | -28.3 | — | 14.1 |
| setBufferFrames larger | held_note | 3 |  | False | 256 | 0 | -28.3 | — | 14.1 |
| setBufferFrames larger | clock | 1 |  | True | — | — | — | 0 | 1 |
| setBufferFrames larger | clock | 2 |  | True | — | — | — | 0 | 1 |
| setBufferFrames larger | clock | 3 |  | True | — | — | — | 0 | 1 |
| setBufferFrames larger | slew | 1 |  | False | 0 | 0 | -24.6 | — | 1.94e+05 |
| setBufferFrames larger | slew | 2 |  | False | 512 | 0 | -24.6 | — | 1.94e+05 |
| setBufferFrames larger | slew | 3 |  | False | 256 | 0 | -24.6 | — | 1.94e+05 |

## A62 buffer reply and witness activity

Fresh modules are the actual host-reported uncarried instances. An absent field is not an empty rebuild list. See JSON for all geometry and exact witness ranges.

| edit | repeat | freshModules |
|---|---|---|
| setBufferFrames smaller | 1 | absent |
| setBufferFrames smaller | 2 | absent |
| setBufferFrames smaller | 3 | absent |
| setBufferFrames larger | 1 | [] |
| setBufferFrames larger | 2 | [] |
| setBufferFrames larger | 3 | [] |

| edit | witness | repeat | pre sounding samples | post sounding samples | control pre | control post |
|---|---|---|---|---|---|---|
| setBufferFrames smaller | tail | 1 | 20302 | 39341 | 20302 | 39341 |
| setBufferFrames smaller | tail | 2 | 20302 | 39341 | 20302 | 39341 |
| setBufferFrames smaller | tail | 3 | 20302 | 39341 | 20302 | 39341 |
| setBufferFrames smaller | held_note | 1 | 23960 | 47920 | 23960 | 47920 |
| setBufferFrames smaller | held_note | 2 | 23960 | 47920 | 23960 | 47920 |
| setBufferFrames smaller | held_note | 3 | 23960 | 47920 | 23960 | 47920 |
| setBufferFrames larger | tail | 1 | 20302 | 39341 | 20302 | 39341 |
| setBufferFrames larger | tail | 2 | 20302 | 39340 | 20302 | 39340 |
| setBufferFrames larger | tail | 3 | 20302 | 39340 | 20302 | 39340 |
| setBufferFrames larger | held_note | 1 | 23960 | 47920 | 23960 | 47920 |
| setBufferFrames larger | held_note | 2 | 23960 | 47920 | 23960 | 47920 |
| setBufferFrames larger | held_note | 3 | 23960 | 47920 | 23960 | 47920 |
| setBufferFrames larger | slew | 1 | 24000 | 48000 | 24000 | 48000 |
| setBufferFrames larger | slew | 2 | 24000 | 48000 | 24000 | 48000 |
| setBufferFrames larger | slew | 3 | 24000 | 48000 | 24000 | 48000 |

## Not measured (not supported today)

