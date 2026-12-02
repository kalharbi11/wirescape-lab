<!-- SPDX-License-Identifier: GPL-3.0-only -->
# parameter_steps

Commit: 982d9a62106cd6362dda7e6ff032ac1d07388456; date ET: 2026-12-01
Machine: Intel(R) Xeon(R) 6975P-C; OS: Linux-7.0.0-1018-aws-x86_64-with-glibc2.39; compiler: c++; configuration: Release
Sample rates: 44100, 48000, 96000 Hz; block frames: 64, 128, 256
Row count: 33

| Index | module | parameter | status | reason | sample_rate_hz | min | max | highpass_peak_fs | highpass_rms_fs | window_ms | highpass_hz |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | essentials.adsr | attack | measured | — | 48000 | 0.0001 | 30 | 0 | 0 | 50 | 2000 |
| 2 | essentials.chaos_lite | shape_a | measured | — | 48000 | 0 | 2 | 0.11446559 | 0.011676268 | 50 | 2000 |
| 3 | essentials.chord | enable1 | unsupported_probe | no audio or CV output available for renderer | 48000 | 0 | 1 | — | — | — | — |
| 4 | essentials.clock | bpm | measured | — | 48000 | 20 | 300 | 3.3306691e-16 | 2.8305244e-16 | 50 | 2000 |
| 5 | essentials.function_envelope | rise | measured | — | 48000 | 0.0001 | 30 | 0 | 0 | 50 | 2000 |
| 6 | essentials.ladder | cutoff | measured | — | 48000 | 20 | 20000 | 0.035001942 | 0.0067920146 | 50 | 2000 |
| 7 | essentials.lfo | rate | measured | — | 48000 | 0.01 | 20 | 0.00016432533 | 6.7892617e-05 | 50 | 2000 |
| 8 | essentials.mixer | level_a | measured | — | 48000 | 0 | 2 | 0.029503779 | 0.010179362 | 50 | 2000 |
| 9 | essentials.noise | level | measured | — | 48000 | 0 | 1 | 1.3161 | 0.32768155 | 50 | 2000 |
| 10 | essentials.notes_to_cv | voices | measured | — | 48000 | 1 | 16 | 0 | 0 | 50 | 2000 |
| 11 | essentials.output | — | not_applicable | no parameter metadata | 48000 | — | — | — | — | — | — |
| 12 | essentials.quad_vca | level1 | measured | — | 48000 | 0 | 1 | 0.011967581 | 0.0056496149 | 50 | 2000 |
| 13 | essentials.quantizer | scale | measured | — | 48000 | 0 | 13 | 0 | 0 | 50 | 2000 |
| 14 | essentials.resonator | tune | measured | — | 48000 | -24 | 24 | 0.22671368 | 0.031619793 | 50 | 2000 |
| 15 | essentials.scale_offset | scale | measured | — | 48000 | -2 | 2 | 0 | 0 | 50 | 2000 |
| 16 | essentials.slew | rise | measured | — | 48000 | 0 | 10 | 0 | 0 | 50 | 2000 |
| 17 | essentials.vca | gain | measured | — | 48000 | 0 | 2 | 0.023935163 | 0.01129923 | 50 | 2000 |
| 18 | essentials.vcf | cutoff | measured | — | 48000 | 20 | 20000 | 0.022709512 | 0.006375677 | 50 | 2000 |
| 19 | essentials.vco | frequency | measured | — | 48000 | 0.01 | 20000 | 1.0290295 | 0.49422197 | 50 | 2000 |
| 20 | example.random_source | voices | measured | — | 48000 | 1 | 16 | 0 | 0 | 50 | 2000 |
| 21 | example.step_sequencer | run | measured | — | 48000 | 0 | 1 | 0 | 0 | 50 | 2000 |
| 22 | fx.delay | time | measured | — | 48000 | 0.001 | 2 | 0.011960621 | 0.0074003456 | 50 | 2000 |
| 23 | fx.reverb | size | measured | — | 48000 | 0 | 1 | 0.010409188 | 0.0063405831 | 50 | 2000 |
| 24 | host.keyboard | voices | measured | — | 48000 | 1 | 16 | 0 | 0 | 50 | 2000 |
| 25 | midi.cc_to_cv | — | not_applicable | no parameter metadata | 48000 | — | — | — | — | — | — |
| 26 | midi.in | channel_filter | unsupported_probe | no audio or CV output available for renderer | 48000 | 0 | 16 | — | — | — | — |
| 27 | midi.to_cv | voice_count | measured | — | 48000 | 1 | 16 | 0 | 0 | 50 | 2000 |
| 28 | monitor | — | not_applicable | no parameter metadata | 48000 | — | — | — | — | — | — |
| 29 | osc.in | — | not_applicable | no parameter metadata | 48000 | — | — | — | — | — | — |
| 30 | ports.macro_oscillator | model | measured | — | 48000 | 0 | 23 | 0.28056417 | 0.030149864 | 50 | 2000 |
| 31 | sequencing.groove | run | measured | — | 48000 | 0 | 1 | 0 | 0 | 50 | 2000 |
| 32 | sound.blend | balance | measured | — | 48000 | 0 | 1 | 0.012049794 | 0.0063640564 | 50 | 2000 |
| 33 | sound.spectral | morph | measured | — | 48000 | 0 | 1 | 0.011965025 | 0.0079721537 | 50 | 2000 |
