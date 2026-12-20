<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Sequencer design

**Source:** original code, written for the workshop item `sequencer` (2026-12-20). No outside code or
design. The function list comes from the workshop's own Groove module; the timing model matches the
workshop Drum Machine's (absolute step index from the beat), so the two stay in phase.

## Layers (core2-ready)
- `dsp/sequencer.h`: the kernel. C++17 + std only. Input per frame: one beat position; per block: the
  pattern pointer and the controls (run, advancing, swing, on, mute). Output: pitch/gate/velocity rows
  per chord voice, mod rows, channel counts and the playhead. No SDK, no allocation, no I/O.
- `sequencer_wire.h`: Pattern In wire format v1, encoder and receiver, std only.
- `dsp.h`: the adapter. Declares IDs, the data slot table and readouts; runs the shared beat clock
  (clock cable or host transport) and the reset edges; feeds Pattern In events to the receiver; picks the
  saved or input pattern; maps outputs; saves state.

## Decisions
- **One pattern, one path.** The slot is the pattern. No construction config, no draft/apply. The kernel
  reads the slot every block, so a `setData` plays on the next step. Out-of-range values (direct callers,
  a wire edit) are clamped at play time, so no custom validator is needed beyond the field table.
- **Absolute timing.** Step j = floor(beat x steps-per-beat), corrected for swing, so speed, length and
  run changes never drift tracks apart. Backward or large forward jumps (locate, reset) resync without
  playing the skipped steps. A speed change resyncs the same way.
- **Stopped means stopped.** Without a clock cable the host transport's play flag decides; with a cable,
  a clock that has held for two periods counts as stopped. Gates release; the playhead holds.
- **Gate timing in step units.** A note's release is a position (start + gate % of its step), so gate
  lengths follow tempo, clock and swing exactly. A following tie makes the release infinite until the
  tie step recomputes it, so live edits to ties take effect on the next step.
- **Retrigger.** A note that starts while the gate output is high holds its gate low for 1 ms
  (pitch moves at once), so envelopes retrigger on legato and 100 % gates.
- **Chords as channels.** The poly channel count is the track's largest chord, recomputed per block, so
  it changes only when the pattern changes, not per step.
- **Pattern In.** Message events with a small versioned header. A whole pattern is staged in a second
  buffer and swapped in on `kEnd`, so a half-received pattern never plays. All storage is fixed in the
  module; the render thread never allocates. ~25 KB of the module is the two input buffers.
- **Per-track swing from Pattern In** (2026-12-20, for the Pattern Generator): op `kSwing` in wire v1 carries a
  swing per track; the kernel takes `Controls::swing_offset[4]` added to the knob. Additive: old senders never send
  it, old receivers reject it as an unknown op. State v2 saves it; v1 still loads.

## Not here (other modules do it)
Scales and quantising (Quantizer; the pane has a scale helper), random sequences (Random, Random Sampler),
clock division (Clock Div/Mult), Euclidean lanes (Rhythm Lanes), voice allocation (Notes to CV),
note events (CV to Notes converts pitch/gate if a NOTES port is needed).
