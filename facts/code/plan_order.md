<!-- SPDX-License-Identifier: GPL-3.0-only -->
# S1: plan-order hashes of the bundled patches (0013 section 8)

Component execution order as module IDs; hash = SHA-256 of the compact JSON ID list.
Collector: `python bench/plan_order/plan_order.py` (one platform per run, raw data in
`plan_order/<platform>.json`). This file is regenerated from every platform file present.

| Platform | Status | Note |
|---|---|---|
| linux-x64 | measured | `plan_order/linux-x64.json`; commit 2f1f93c, Intel(R) Xeon(R) 6975P-C, Linux-7.0.0-1018-aws-x86_64-with-glibc2.39, 2026-12-04 |
| linux-arm64 | unmeasured | not run; no `plan_order/linux-arm64.json` |
| windows-x64 | unmeasured | not run; no `plan_order/windows-x64.json` |

## Per patch

| Patch | linux-x64 | equal |
|---|---|---|
| basics-01-first-tone.json | `f5baf0e4336fd53b4c82b453ece859868475160d36f22e9551a0e9b10ac9cc00` | one platform |
| basics-02-fm-filter-lfo.json | `8605fa9972cc75bf68ed422885a54c5fee5491cadc10ab1e7d37608547d54615` | one platform |
| basics-03-echo-and-reverb.json | `e7dfc785d98b2f40d7a754f5dd4848866b1c5edd3b1079e5b167fc53eb29101a` | one platform |
| basics-04-sequencer-and-quantizer.json | `0a9f83de4a933753333f0d31fa68efa3fe7f60bbfd5fef0b1a86a9dca35c3c30` | one platform |
| basics-05-random-melody.json | `d5817cd287628b73ba437297f5045dd01c4aee76a7aa742d72291afb3050843c` | one platform |
| basics-06-chaos-keys.json | `b2ddd6543011e658aaebc223b42021e89fa9a18bd1f2207f6cb68e73ca5688b3` | one platform |
| basics-07-macro-keys.json | `70d9ba0cf8ff3c802655ef621b6333276794d4c50ba54553ca089a472e8e34e2` | one platform |
| basics-08-clocked-groove.json | `0da51317c9383cdd62e2f92f949468181a68369a5d4fc1027afcaa7282d31805` | one platform |
| chaos-01-ember-veil-pad.json | `1e0176345239c209343c0b5e91b580e7dbcbbb1aa832aa13889df2943d2c4579` | one platform |
| chaos-02-wireglass-lead.json | `517548c52f7ad39a5a69a1d9daadb3610c6765d3368d01b3ae98c9792aeb0787` | one platform |
| chaos-03-orbiting-iron-fx.json | `0955dcd4a3b0e30e111fbdb7502868e1b46c458672f9ec6d0528a2fe7357063b` | one platform |
| chaos-04-radio-static-fx.json | `44c8b7caf73c664e9ce4252c4ed3dcf89da140f48253df31e62aa1de138a5173` | one platform |
| chaos-05-moonlit-drift-pad.json | `b2ddd6543011e658aaebc223b42021e89fa9a18bd1f2207f6cb68e73ca5688b3` | one platform |
| osc-out-01.json | `b2ddd6543011e658aaebc223b42021e89fa9a18bd1f2207f6cb68e73ca5688b3` | one platform |
| quad-vca-01-lpg-plucks.json | `f5baf0e4336fd53b4c82b453ece859868475160d36f22e9551a0e9b10ac9cc00` | one platform |
| quad-vca-02-four-gate-mix.json | `cc9cd81c3110bc37d6c9bfd30bce0267b6cbfc3ffef7fb9abdc8615e42d10575` | one platform |
| scene-01-hollow-chapel.json | `9f45e68ebed96a3e4fc98e2ac7a20073efed01af6919a4c77b171f3bae11d970` | one platform |
| scene-02-breathing-walls.json | `c31dc1d57ed21e01f7cafc5b421bb4b468e632ef44577738571e62167416011e` | one platform |
| scene-03-black-ice-choir.json | `4aabadb30ec838704457595f68da6fce993df841ebce01a3fc343205e2a1345d` | one platform |
| scene-04-vowel-apparitions.json | `f546df2b6eb189b15ef1f227cc6af72d62a499c8c4d4b770b838c43e77c21805` | one platform |
| scene-05-glass-cathedrals.json | `9e8f9b28e1d4c9d157c839e51070ca4e1a42eae0d2ed7dc9b5ec6beab1ef30bc` | one platform |
| scene-06-dust-reactor.json | `f105475da5d909f134e00afe6398d28e72fc88c509b19613422ac6b6c51f8443` | one platform |
| scene-07-witching-hour.json | `58c60ca1bfcca28b95b7f28a9e670bc05184a479db921b3876cc42b3d0138552` | one platform |
| scene-08-neon-elegy.json | `c3a23a466117fc9a567dc3f129e135a20e062d88b2286465860547ae1658c03e` | one platform |

## Source

- linux-x64: the `offline-facts-ubuntu-24.04` artifact of
  [`offline-facts.yml` run 47451607067](https://github.com/kalharbi11/wirescape-lab/actions/runs/47451607067)
  on `main` at `2f1f93c`. The JSON is the artifact's file, byte for byte; the tables above are the
  artifact's `plan_order.md`, unedited. The log line is `wrote facts/code/plan_order/linux-x64.json`.
- windows-x64: unmeasured. The MSVC compile of the S1c probe accessor is still unverified (#1268 handoff).
- linux-arm64: unmeasured. The collector writes only the Linux x64 leg today.
- The collector regenerates the sections above this one. Keep this section when you regenerate.
