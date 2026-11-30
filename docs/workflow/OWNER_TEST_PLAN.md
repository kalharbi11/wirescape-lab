<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Owner test plan (consolidated, directive §10)

Architect run 82, 2026-11-30. This page replaces scattered requests with one ordered plan. Rules, the
local-agent limits and the report template stay in [OWNER_LOCAL_TESTS](OWNER_LOCAL_TESTS.md). Nothing
here blocks lab work. A test not yet run is **pending owner validation**, never passed. A failure the
owner reports becomes a regression task first in its workstream ([0028](../../proposals/0028-owner-directive-plan.md) Q-5).

**Candidate (every lab row below):** repository `kalharbi11/wirescape-lab`, commit
`3f9efb99740b2f85a88df8b3aa46b34a8b17af70` (`main` at writing). One build serves every session; build it
once per machine. Do not move to a newer `main` mid-day: 6a and 6b must use the same SHA, patch and day.
Report each session as one comment on [#590](https://github.com/kalharbi11/wirescape-lab/issues/590)
with the template in OWNER_LOCAL_TESTS, naming the row IDs below.

## Order
Start the unattended rows (U) first, then do the short interactive sessions (I1, then I2), then listening
(L). The soaks (U4, U5) run while you do something else.

## U — Unattended; a local agent can run these alone (devices off)
| ID | Machine | Commands (from the checkout root, at the candidate) | Pass when | Record if it fails | Satisfies |
|---|---|---|---|---|---|
| U1 | Pi 5 | `sh tools/pi/update-and-build.sh 3f9efb99740b2f85a88df8b3aa46b34a8b17af70`, then `python3 tools/owner_record.py --tier standard --app-smoke` | exit 0; no failed step in the record | the zip and the failed step's log | Pi build for I1; MM-f Pi rows; H-f1/H-f2 |
| U2 | Windows | `py -3.12 tools\owner_record.py --tier standard` | exit 0 | the zip | L3: owner-hardware CPU numbers |
| U3 | either | `python tools/dev.py build --headless`, `npm ci --prefix apps/studio`, then `python tools/patch_roundtrip.py --renderer build/native/wirescape_render --dir <folder of copies of your real patches>` (copies, never the originals) | zero document or render-hash differences not explained by an entry in `facts/sound/ob_d_patches.md` | the report under `bench/results/`; file names only, no patch contents | OB acceptance 3 (OB-a2); unparks M3 V1 later |
| U4 | Pi 5 | GUTTR Pi benchmark, runbook P5 as fixed by P-01 #872 (command **to verify** in the runbook at the candidate) | exit 0; the `guttur_benchmark` row written | the output file | facts index (GUTTR Pi row) |
| U5 | Pi 5 | overnight: `python3 tools/owner_record.py --tier long` | exit 0; max temperature and throttle flags reported | the zip | OB "overnight run" (recorded, not required) |

## I1 — Pi interactive session (about 60 min; you at the Pi)
Needs: Pi 5 after U1, USB audio interface, USB MIDI keyboard, your usual buffer size. The local agent may
run step 2 only after you say go.
| Step | What you do | Pass when | Record if not | Satisfies |
|---|---|---|---|---|
| 1 | Launch Studio on the Pi screen; play `bench/owner_eval/windows/01-midi-mono.json` and `04-combined.json` (same folder) for 10 min | sound, no crackle, UI responsive, no stuck note | the minute and what you heard | P2 |
| 2 | Agent: `python3 tools/pi/acceptance_session.py --dry-run --buffer <your buffer>` first, then `python3 tools/pi/acceptance_session.py --buffer <your buffer> --device <audio device name> --confirm-audio` | 0 xruns; both CN cost rows in the report | the report file | OB acceptance 4, item 6a |
| 3 | Same patch, same day: at least 100 hand edits while it plays (turn knobs, move modules, add and remove cables). Listen at each edit | no stutter, no xrun shown in Studio, no click on a structural edit | "stutter yes/no", xrun count, which edit clicked | OB item 6b; **M4 item 4** (your listening) |
| 4 | Change the buffer size twice while a note holds | at most one restart click per change (A83) | count of clicks | M4 A83 bounded row |
| 5 | Hold a key, change the buffer size, release the key during the short gap | the note stops | did it stay held? | M4 E7 L1 (stuck note) |
| 6 | Groove: press Play; press STOP once (stop waits for the bar), and twice within 400 ms (stops now); map STOP to a MIDI CC and repeat | as described; armed blink on the beat | which case misbehaved | G-1, G-2, G-3; #771 re-test |
| 7 | GUTTR patch: play 10 min, use several of its presets | no dropout or crackle; CPU readout stays stable | the minute and patch | GUTTR performance |
| 8 | A patch with a Macro page: move each macro, then map one to a MIDI CC and one to OSC if you use it | each control moves what it names; no lag you notice | which control, how it felt | Macro feel; MM evidence |

## I2 — Windows interactive session (about 40 min)
Needs: the laptop, its audio interface (WASAPI 48 kHz / 256), MIDI controller. Setup: WINDOWS_EVAL "Owner steps".
| Step | What you do | Pass when | Satisfies |
|---|---|---|---|
| 1 | WINDOWS_EVAL rows T2–T7 (MIDI mono and poly, OSC In, combined, save and load) | each row's "Pass when" | L1 |
| 2 | Play `04-combined` 20 min at 256, then 10 min at 128 | no crackle, stuck note or UI freeze | L2 |
| 3 | Steps 6 and 8 of I1 on Windows | as in I1 | Groove and Macro on Windows |

## L — Listening (headphones; any time)
| ID | What | State |
|---|---|---|
| L-M7 | The M7 / OB-d before-and-after pairs: the 15 changed bundled patches plus the event examples, loudness-matched, blind X/Y, one listening cue each | **pending the package** (task LP-1 in 0028). Until it exists, nothing to do here |
| L-M4 | M4 continuity clips with the edit moment time-stamped, from the same package | pending LP-1; I1 steps 3–5 already give the live result |

## Not in this plan yet
- **Headless Player tests** (Player v1 gates, Pi soaks OB-g4, acceptance item 7, H-f3): they wait for a
  headless candidate SHA and the `PI_BRIDGE_TOKEN` setup (#369). A cloud run adds them here with exact SHAs.
- **#873 P-02 and #775** run on the laptop by Codex, not by the owner.

Signed: claude-architect, 2026-11-30
