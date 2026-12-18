<!-- SPDX-License-Identifier: GPL-3.0-only -->
DSP is in dsp.h, wrapper registration in module.cpp. No Qt/OS/allocating containers or allocation in processing. Fixed16-channel state is prepared once. SDK owns validation; engine owns base smoothing/normalized modulation/taper. Double phase/IIR state is retained where documented for precision/reference matching. No fast tan approximation is used. Voice groups are four-wide; VCA uses SDK SIMD, while transcendental/IIR scalar math is retained pending measured equivalent SIMD implementations.

## Behavior

The callback multiplies audio * CV * the supplied plain gain row, including a varying gain row, in that order. CONSTANT is valid only when all three sources are constant; missing CV is unity. ABI2 uses the host D7 smoothing pipeline and does not add ABI1's internal plain-unit gain ramp to each callback row. A direct callback parameter step therefore applies immediately; the host supplies smoothed rows for live base changes.

CV 2: with `cv2` unpatched the callback takes the original code path unchanged. With it patched, the level is `max(0, CV1 + amount*CV2)` (Add) or `max(0, CV1*(1 - amount + amount*CV2))` (Multiply), then Gain. An unpatched CV 1 counts as 0 in Add and 1 in Multiply. The clamp stops a bipolar LFO from inverting the sound. Three linear 5 ms glides (CV 2 in use, Multiply, CV 1 unpatched) keep live patching free of steps; they are not saved and start at their targets.

## Provenance

Source: `native/modules/vca/module.cpp` and the ABI2 port at main `f23ea96`. License: GPL-3.0-only. Original Wirescape code, GPL-3.0-only, no upstream source. There is no ABI1 DESIGN.md; no external source or pinned upstream revision is invented here.
