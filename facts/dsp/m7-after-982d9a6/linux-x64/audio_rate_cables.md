<!-- SPDX-License-Identifier: GPL-3.0-only -->
# audio_rate_cables

Commit: 982d9a62106cd6362dda7e6ff032ac1d07388456; date ET: 2026-12-01
Machine: Intel(R) Xeon(R) 6975P-C; OS: Linux-7.0.0-1018-aws-x86_64-with-glibc2.39; compiler: c++; configuration: Release
Sample rates: 44100, 48000, 96000 Hz; block frames: 64, 128, 256
Row count: 54

| Index | module | status | reason | sample_rate_hz | source_frequency_hz | highpass_rms_fs | finite_samples | nonfinite_samples | peak_fs | rms_fs | dc_fs |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | essentials.chaos_lite | measured | — | 44100 | 3520 | 0.0096957546 | 22050 | 0 | 0.089617789 | 0.038470284 | -0.00017148175 |
| 2 | essentials.chaos_lite | measured | — | 48000 | 3520 | 0.0096407301 | 24000 | 0 | 0.09057533 | 0.038170996 | -0.00015947658 |
| 3 | essentials.chaos_lite | measured | — | 96000 | 3520 | 0.01000549 | 48000 | 0 | 0.094694696 | 0.036851824 | -0.00015568821 |
| 4 | essentials.ladder | measured | — | 44100 | 3520 | 0.0035124503 | 22050 | 0 | 0.065050058 | 0.0046299911 | 0.00017641562 |
| 5 | essentials.ladder | measured | — | 48000 | 3520 | 0.0035513895 | 24000 | 0 | 0.065319903 | 0.0046692014 | 0.00017702183 |
| 6 | essentials.ladder | measured | — | 96000 | 3520 | 0.0037116452 | 48000 | 0 | 0.066329151 | 0.0048311784 | 0.00017950897 |
| 7 | essentials.mixer | measured | — | 44100 | 3520 | 0.33728275 | 22050 | 0 | 0.49999988 | 0.35355339 | 0 |
| 8 | essentials.mixer | measured | — | 48000 | 3520 | 0.33714414 | 24000 | 0 | 0.49989033 | 0.35355339 | 8.8817842e-18 |
| 9 | essentials.mixer | measured | — | 96000 | 3520 | 0.33658 | 48000 | 0 | 0.5 | 0.35355339 | 1.2138438e-17 |
| 10 | essentials.noise | not_applicable | no CV/pitch/audio input for a cable | 44100 | 3520 | — | — | — | — | — | — |
| 11 | essentials.noise | not_applicable | no CV/pitch/audio input for a cable | 48000 | 3520 | — | — | — | — | — | — |
| 12 | essentials.noise | not_applicable | no CV/pitch/audio input for a cable | 96000 | 3520 | — | — | — | — | — | — |
| 13 | essentials.output | measured | — | 44100 | 3520 | 0.6745655 | 22050 | 0 | 0.99999976 | 0.70710678 | 0 |
| 14 | essentials.output | measured | — | 48000 | 3520 | 0.67428827 | 24000 | 0 | 0.99978065 | 0.70710678 | 1.7763568e-17 |
| 15 | essentials.output | measured | — | 96000 | 3520 | 0.67316001 | 48000 | 0 | 1 | 0.70710678 | 2.4276877e-17 |
| 16 | essentials.quad_vca | measured | — | 44100 | 3520 | 0.26174786 | 22050 | 0 | 0.99519861 | 0.35355339 | 4.9045399e-10 |
| 17 | essentials.quad_vca | measured | — | 48000 | 3520 | 0.26168276 | 24000 | 0 | 0.99509382 | 0.35355339 | -2.4572936e-17 |
| 18 | essentials.quad_vca | measured | — | 96000 | 3520 | 0.26128 | 48000 | 0 | 0.99518472 | 0.35355339 | -3.1974423e-17 |
| 19 | essentials.resonator | measured | — | 44100 | 3520 | 0.013197337 | 22050 | 0 | 1.2068874 | 0.43373836 | 0.0011998341 |
| 20 | essentials.resonator | measured | — | 48000 | 3520 | 0.013114143 | 24000 | 0 | 1.1750352 | 0.43081504 | 0.0011847966 |
| 21 | essentials.resonator | measured | — | 96000 | 3520 | 0.012632541 | 48000 | 0 | 0.88903034 | 0.4013481 | 0.00096110994 |
| 22 | essentials.vca | measured | — | 44100 | 3520 | 0.47632594 | 22050 | 0 | 0.99519861 | 0.5 | 9.8090798e-10 |
| 23 | essentials.vca | measured | — | 48000 | 3520 | 0.47613088 | 24000 | 0 | 0.99509382 | 0.5 | -3.8783791e-17 |
| 24 | essentials.vca | measured | — | 96000 | 3520 | 0.47533534 | 48000 | 0 | 0.99518472 | 0.5 | -4.9700984e-17 |
| 25 | essentials.vcf | measured | — | 44100 | 3520 | 0.048591893 | 22050 | 0 | 0.17753252 | 0.051054704 | 0.0001896543 |
| 26 | essentials.vcf | measured | — | 48000 | 3520 | 0.048851653 | 24000 | 0 | 0.1781735 | 0.05134799 | 0.00019021484 |
| 27 | essentials.vcf | measured | — | 96000 | 3520 | 0.049904729 | 48000 | 0 | 0.18112467 | 0.052539754 | 0.00019223351 |
| 28 | essentials.vco | measured | — | 44100 | 3520 | 0.030433819 | 22050 | 0 | 1 | 0.70709898 | 0.0043167209 |
| 29 | essentials.vco | measured | — | 48000 | 3520 | 0.030401867 | 24000 | 0 | 1 | 0.70709898 | 0.0043170313 |
| 30 | essentials.vco | measured | — | 96000 | 3520 | 0.030274257 | 48000 | 0 | 1 | 0.70709897 | 0.0043187526 |
| 31 | example.ringmod2 | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 44100 | 3520 | — | — | — | — | — | — |
| 32 | example.ringmod2 | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 48000 | 3520 | — | — | — | — | — | — |
| 33 | example.ringmod2 | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 96000 | 3520 | — | — | — | — | — | — |
| 34 | fx.delay | measured | — | 44100 | 3520 | 0.57516163 | 22050 | 0 | 0.85263997 | 0.60290763 | 0 |
| 35 | fx.delay | measured | — | 48000 | 3520 | 0.57492525 | 24000 | 0 | 0.85245311 | 0.60290763 | 1.428487e-17 |
| 36 | fx.delay | measured | — | 96000 | 3520 | 0.57396325 | 48000 | 0 | 0.85264015 | 0.60290763 | 2.1316282e-17 |
| 37 | fx.reverb | measured | — | 44100 | 3520 | 0.55228515 | 22050 | 0 | 0.86320746 | 0.57891721 | 1.5120434e-05 |
| 38 | fx.reverb | measured | — | 48000 | 3520 | 0.55295729 | 24000 | 0 | 0.84869051 | 0.57985832 | 3.6613036e-05 |
| 39 | fx.reverb | measured | — | 96000 | 3520 | 0.55490937 | 48000 | 0 | 0.85830003 | 0.58287837 | 3.6613168e-05 |
| 40 | guttr | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 44100 | 3520 | — | — | — | — | — | — |
| 41 | guttr | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 48000 | 3520 | — | — | — | — | — | — |
| 42 | guttr | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 96000 | 3520 | — | — | — | — | — | — |
| 43 | ports.macro_oscillator | unsupported_rate | Macro Oscillator requires 48000 Hz | 44100 | 3520 | — | — | — | — | — | — |
| 44 | ports.macro_oscillator | measured | — | 48000 | 3520 | 0.035081522 | 24000 | 0 | 0.39547729 | 0.35967807 | 0.0023202006 |
| 45 | ports.macro_oscillator | unsupported_rate | Macro Oscillator requires 48000 Hz | 96000 | 3520 | — | — | — | — | — | — |
| 46 | sound.blend | measured | — | 44100 | 3520 | 0.47698983 | 22050 | 0 | 0.70710659 | 0.49999999 | 0 |
| 47 | sound.blend | measured | — | 48000 | 3520 | 0.4767938 | 24000 | 0 | 0.70695168 | 0.49999999 | 1.1842379e-17 |
| 48 | sound.blend | measured | — | 96000 | 3520 | 0.475996 | 48000 | 0 | 0.70710677 | 0.49999999 | 1.7541524e-17 |
| 49 | sound.spectral | measured | — | 44100 | 3520 | 0.00023943528 | 22050 | 0 | 0.0028128938 | 0.00025310137 | 1.0978129e-06 |
| 50 | sound.spectral | measured | — | 48000 | 3520 | 0.00023919071 | 24000 | 0 | 0.0027379631 | 0.00025275878 | 9.7996073e-07 |
| 51 | sound.spectral | measured | — | 96000 | 3520 | 0.00023887484 | 48000 | 0 | 0.00347172 | 0.00025285899 | 9.7939146e-07 |
| 52 | test.readouts | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 44100 | 3520 | — | — | — | — | — | — |
| 53 | test.readouts | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 48000 | 3520 | — | — | — | — | — | — |
| 54 | test.readouts | unsupported_runtime_module | descriptor is not registered in built-in runtime catalogue | 96000 | 3520 | — | — | — | — | — | — |
