<!-- SPDX-License-Identifier: GPL-3.0-only -->
# envelopes

Commit: 982d9a62106cd6362dda7e6ff032ac1d07388456; date ET: 2026-12-01
Machine: Intel(R) Xeon(R) 6975P-C; OS: Linux-7.0.0-1018-aws-x86_64-with-glibc2.39; compiler: c++; configuration: Release
Sample rates: 44100, 48000, 96000 Hz; block frames: 64, 128, 256
Row count: 2

| Index | module | status | attack_set_s | release_set_s | attack_measured_s | release_measured_s | attack_error_ms | release_error_ms | level_reference_fs | rise_set_s | fall_set_s | rise_measured_s | fall_measured_s | rise_error_ms | fall_error_ms | reference_peak_fs | rise_fraction | fall_fraction |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | essentials.adsr | measured | 0.05 | 0.1 | 0.045 | 0.09 | -5 | -10 | 1 | — | — | — | — | — | — | — | — | — |
| 2 | essentials.function_envelope | measured | — | — | — | — | — | — | — | 0.05 | 0.1 | 0.049479167 | 0.098979167 | -0.52083333 | -1.0208333 | 1 | 0.99 | 0.01 |
