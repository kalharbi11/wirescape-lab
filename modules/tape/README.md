<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Tape

Module ID: `essentials.tape` (ABI 2, version 1). Category: Effect. Workshop module (not yet in the lab).

A tape machine you play with the sound. It records everything that comes in and normally plays it straight back.
Now and then, on a note, at the end of a phrase, on a clock, or when you hold it, the tape is **pulled back**: it
drags, stops or rewinds, then runs to catch up with you. Around that sit the tape's own warmth and age, and an echo
whose repeats live on the same tape, so they bend and wear out with it. The design and every source are in `DESIGN.md`.

**Playing it.** Put it after a pad, a piano or anything that rings. Press and hold the reels on the card to pull the
tape back by hand, and let go to let it catch up. `How Often` 0 leaves it to your hand, the `pull` input or the clock.

**Pull**
- `often`: pulls a minute on average, 0 to 60. It only counts while something is sounding.
- `pull`: how much is pulled back, in seconds. `vary` makes lengths, shapes and waiting times uneven.
- `motion`: how it is pulled. Low drags, the middle stops, high rewinds (and plays backwards while it does).
- `weight`: how heavy the reels are. Light ones snap, heavy ones sag; a heavy tape can't make a very short pull.
- `catch_up`: how eagerly it comes back, from waiting a while and drifting home to running straight back.
- `tuning`: Free lets speeds glide anywhere. Octaves and Fifths keep the steady part of each move on a tuned speed.
- `react`: up, pulls wait for a new note and louder notes pull further. Down, they wait for the phrase to die away,
  so the tape rewinds into your pauses. In the middle they come whenever they like.
- `snag`: the chance that the tape catches instead, and repeats a small piece a few times, a little slower each time.
- `hold`: pulls back for as long as it is on (up to 8 s behind).

**Tape**
- `drive`: level onto the tape (0 to 24 dB, level-matched). `age`: darker, thinner lows, a small low bump.
- `wear`: dull spots and creases that pass by. With high Repeats they are recorded again, and the loop falls apart.
- `wow` / `flutter`: slow and fast unevenness of speed, always there.

**Echo**
- `time`, `repeats` (over 1 builds up and settles into the tape), `echo` (level), `smear` (turns repeats into a haze).

**Out**: `spread` (how differently the two sides wander and wear), `output`, `mix`.

| Port | Direction | Hint | Poly | Notes |
|---|---|---|---|---|
| `left` | input | audio | sum | |
| `right` | input | audio | sum | unpatched: reads `left` |
| `pull` | input | gate | first | pulls back while high |
| `clock` | input | trigger | first | patched: automatic pulls start on its edges |
| `left`, `right` | output | audio | poly | |
| `pulled` | output | gate | poly | high from the start of a pull until it has caught up |
| `speed` | output | cv_bi | poly | tape speed minus 1, limited to -1..1 (0 = normal, -1 = stopped or rewinding) |

| Parameter | Name | Range | Default | Unit | Taper |
|---|---|---|---|---|---|
| `often` | How Often | 0 to 60 | 8 | /min | exp |
| `pull` | Pull | 0.03 to 4 | 0.5 | s | log |
| `motion` | Motion | 0 to 1 | 0.5 | - | linear |
| `weight` | Weight | 0 to 1 | 0.4 | - | linear |
| `catch_up` | Catch Up | 0 to 1 | 0.5 | - | linear |
| `tuning` | Tuning | 0 to 2 (Free, Octaves, Fifths) | 0 | - | linear, stepped |
| `snag` | Snag | 0 to 1 | 0.15 | - | linear |
| `vary` | Vary | 0 to 1 | 0.5 | - | linear |
| `react` | React | -1 to 1 | 0.5 | - | linear |
| `hold` | Hold | 0 to 1 (Off, On) | 0 | - | linear, stepped |
| `drive` | Drive | 0 to 24 | 4 | dB | linear |
| `age` | Age | 0 to 1 | 0.25 | - | linear |
| `wear` | Wear | 0 to 1 | 0.2 | - | linear |
| `wow` | Wow | 0 to 1 | 0.3 | - | linear |
| `flutter` | Flutter | 0 to 1 | 0.2 | - | linear |
| `time` | Echo Time | 0.04 to 4 | 0.6 | s | log |
| `repeats` | Repeats | 0 to 1.1 | 0.4 | - | linear |
| `smear` | Smear | 0 to 1 | 0.4 | - | linear |
| `echo` | Echo | 0 to 1 | 0.3 | - | linear |
| `spread` | Spread | 0 to 1 | 0.5 | - | linear |
| `output` | Output | -24 to 12 | 0 | dB | linear |
| `mix` | Mix | 0 to 1 | 1 | - | linear |

Presets (`presets.json`): Lazy reels, Rewind the phrase, Every note leans, Heavy hands, Falling apart, Caught in the machine, Fifths in the dark, Under water, Just warm.

Readouts: `behind` (s), `tape_speed`, `worn`, `level` (dB), `reel`. The card draws them as two reels and a trace.

**Delay.** The play head rests a few milliseconds behind the record head (about 2.5 ms, more with Wow up) and is not
reported as latency, because it moves. With Mix between 0 and 1 the dry and tape sounds therefore comb slightly, like
two machines running together; keep Mix at 1 for the plain tape sound.
**Saved state:** the settings only. A loaded patch starts with blank tape.
**CPU:** about 4 to 5% of one core per instance at 48 kHz on the workshop PC. Not measured on the Pi.

Tests (`tests.cpp`): descriptor, level match, pull length and catch-up, rewind and tuned speeds, hold, average timing,
clock starts, waiting for notes and for phrase ends, echo time and loop stability, wear, block-size independence, reset,
state, extreme and non-finite input, no allocation in `process`. Demos: `demos/*.json`. Measurements and the listening
pack: `app/local/tape/` (workshop only).

## Credits
- The idea is the owner's own tape effect, from a sketch of theirs. Its pull, stutter and wear are the starting point here.
- The saturation follows **ChowTape** (AnalogTapeModel) by **Jatin Chowdhury**, GPL-3.0: the hysteresis model and its
  constants, and the outline of the wow, flutter and spacing-loss models. Rewritten for this module.
- **Airwindows ToTape9** by **Chris Johnson**, MIT: read for comparison, no code used.
