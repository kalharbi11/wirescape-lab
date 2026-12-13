<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Multi Out (ABI 2)

Module ID: `essentials.multi_output` (ABI 2, version 1, category I/O).
Sixteen transparent audio channels. Each `outN` is a per-voice passthrough of `inN`, like Output, so a patch can route up to 16 bus channels from one module.

| Port | Dir | Hint | Poly | Unpatched |
|---|---|---|---|---|
| `in1`..`in16` ("Ch 1".."Ch 16") | in | audio | sum, 1-16 voices | silence |
| `out1`..`out16` ("Ch 1".."Ch 16") | out | audio | 1-16 voices | n/a |

No parameters. State is one version word (1).

**Behaviour.** Each port copies per voice with no gain or clamp. A constant input gives a constant output. A missing input gives silence.
Ports are independent: only patched channels carry signal.

**Routing.** The module opens no device. Add routes in the patch `outputs` list, one per channel:
`{"module": <id>, "port": "out3", "bus_channel": 2}`. Bus n plays on device channel n+1; the engine opens `audio.outputChannels` (2..16) device channels, and a route past the opened count is silent. In Studio each visible input row has a channel picker (Off, 1..16); + reveals the next input on the lowest free channel, − hides the last unconnected input and drops its route. Render cases are stereo, so the demos use bus 0/1 only.

Run `abi2_multi_output_tests` for the checks.
