<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Arithmetic design

LOGIC-0 (A274, proposal 0039) fixed the descriptor: ID `essentials.arithmetic`, every port and parameter, in
order. IDs are permanent. LOGIC-4 made the DSP real and changed only `dsp.h`, `core.h`, `tests.cpp`,
`README.md`, `DESIGN.md` and `demos/`.

- **Maths:** `core.h` (`ArithmeticCore::frame`) computes one sample of `sum`, `difference` and `product` in
  `float`, with no `double`, no libm call, no `ws::` type and no SDK header. `dsp.h` only reads the ports, calls
  `frame` and writes the outputs.
- **Stateless:** there is no per-voice state, so nothing is sized by `WS2_MAX_CHANNELS` and nothing is
  allocated. `prepare` and `reset` do nothing. The only saved state is a version word (`save_state`).
- **Rules:** a non-finite input reads as 0; the outputs are clamped to +-16; an unconnected `b` is the unpatched
  value 0 for `sum` and `difference`, and 1 for `product`.
- **Not applicable:** there are no gate inputs, so the 0.5 threshold, gate edges and 0/1 gate outputs do not
  arise. The maths has no time, so the sample rate does not affect it and tests run at one rate.
- **Tests** (`tests.cpp`): descriptor (kept from LOGIC-0); exact results against double-precision reference
  maths (exact for `float` operands, one rounding); the clamp; the unconnected-`b` product; non-finite reads;
  process at 1, 2, 8 and 16 channels; a mono input on a multi-channel block; reset; the version-word state; and
  no allocation inside `process`.
