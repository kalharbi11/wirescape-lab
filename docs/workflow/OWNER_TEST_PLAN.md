<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Owner test plan: the one list (Windows and Pi)

Architect, 2026-12-03 (A234). Replaces the run-82 plan. **This is the only list of tests the owner
does.** Everything not listed here is either covered by CI or dropped (see "Removed"). Rules for a local
agent and the report template stay in [OWNER_LOCAL_TESTS](OWNER_LOCAL_TESTS.md). Nothing here blocks lab
work. A test not yet run is **pending owner validation**, never passed.

Kinds: **CLI** = a local agent or you run commands, no devices, you can walk away. **Hands** = you at the
machine with audio or MIDI on. Report each sitting as one comment on
[#590](https://github.com/kalharbi11/wirescape-lab/issues/590) naming the row IDs.

**SHA.** Use one SHA per machine per day and write it in the report. Windows rows: `main` head on the
day. Pi rows: the OB1 candidate SHA, which an Architect run writes here when you plan the Pi day
(until then: `main` head, recorded). Do not move to a newer `main` mid-day.

## Total hands-on time
Windows: **about 20 min** (W3 listening). Pi: **one sitting of about 40 min** (P2). Everything else is CLI.

## Windows (laptop)
| ID | Kind | What | Commands (checkout root) | Pass when | Needed for |
|---|---|---|---|---|---|
| W1 | CLI (you supply a folder) | OB-a2 folder check | Copy your real patches into a new folder (copies, never the originals). Then `python tools/dev.py build --headless`, `npm ci --prefix apps/studio`, `python tools/patch_roundtrip.py --renderer build\native\Release\wirescape_render.exe --dir <that folder>` (Linux: `build/native/wirescape_render`) | zero document or render-hash differences not explained by `facts/sound/ob_d_patches.md` | **OB1 acceptance 3** (required for the tag) |
| W2 | CLI | Build the listening package | After [#1321](https://github.com/kalharbi11/wirescape-lab/issues/1321) (LP-2) merges: two worktrees, before = OB0 `a440d7175659402474290e34a1d63b4404dcaa72`, after = the day's SHA; headless build in each; `python tools/listening/make_ob_d.py --before-root <before> --after-root <after> --out <folder outside the repo>`. The exact runbook is in the script's docstring | package and `differences.md` written; paste `differences.md` into the report | input to W3 |
| W3 | **Hands** (headphones, ~20 min) | OB-d / M7 blind listening | Open the package folder; for each numbered pair play X and Y and answer its cue in `cues.md`. Do not open `key.json` until you are done; attach it with your answers | you report a preference or "no difference" per item; any change you dislike becomes a revert task | **OB1 tag**; M7 owner's ear |
| W4 | CLI, optional (~45 min unattended) | Owner-hardware CPU record | `py -3.12 tools\owner_record.py --tier standard`; upload the zip | exit 0 | advisory facts for OB-f / M7 (L3) |

## Raspberry Pi 5 (at the OB1 candidate)
| ID | Kind | What | Commands / steps | Pass when | Needed for |
|---|---|---|---|---|---|
| P1 | CLI | Build and device-off record | `sh tools/pi/update-and-build.sh <sha>`, then from the desktop session `python3 tools/owner_record.py --tier standard --app-smoke`; upload the zip | exit 0; no failed step | build for P2; MM-f Pi rows; H-f1/H-f2 |
| P2 | **Hands** (~40 min, one sitting, same SHA, patch and day) | Acceptance session | **a.** Agent, after you say go: `python3 tools/pi/acceptance_session.py --dry-run --buffer <your buffer>`, then the same with `--device <audio device> --confirm-audio` (100 scripted edits). **b.** Launch Studio, load `apps/studio/patches/basics-08-clocked-groove.json` (the patch a. runs: same SHA, patch and day, OB r2.11, A88), play it from the USB MIDI keyboard and make at least 100 hand edits (knobs, module moves, add and remove cables), listening at each. **c.** Hold a note, change the buffer size twice, and release the key during the second change | a: 0 xruns, both CN cost rows in the report; 6a and 6b recorded against the same candidate SHA, patch and day. b: no stutter, no xrun shown in Studio, no click on a structural edit. c: at most one click per change and the note stops | **OB1 acceptance 4** (6a, 6b); **M4 item 4**; M4 A83 and E7 L1 |
| P3 | CLI, optional | GUTTR Pi benchmark | the runbook P5 command as fixed by P-01 #872 (verify the command at the SHA) | `guttur_benchmark` row written | facts index only |
| P4 | CLI, optional (overnight) | Long record | `python3 tools/owner_record.py --tier long`; upload the zip | exit 0; max temperature and throttle flags reported | recorded, not required |

Optional in P2, only if you have 5 spare minutes: Groove STOP (press once: stops at the bar; twice within
400 ms: stops now) and move each macro on a Macro page. A misbehaviour is reported as a regression row; not
doing it fails nothing.

## Done when
W1 and W3 are reported (OB1 acceptance 3 and the OB-d ear), and P2 is reported at the OB1 candidate
(acceptance 4, M4 item 4). P1 is the build P2 needs. W2 is mechanical. The optional rows only add facts.

## Removed (and why)
| Item | Why it is off your list |
|---|---|
| Native ctest, foundation, lab, report, Studio Playwright, Desktop, typecheck, golden renders, setup smoke, OSC loopback, device dry-run, edit soak | Hosted CI runs them on Windows, Linux and ARM on every change. Your laptop run at `b84c824` found four checkout problems, not product defects; they go to [#1322](https://github.com/kalharbi11/wirescape-lab/issues/1322) (WIN-1), fixed in the repo, not in your git config |
| Full `owner_record --tier standard` on Windows as required | Advisory only; kept as optional W4 |
| WINDOWS_EVAL T2–T7, L2 (30 min playback), Groove and Macro on Windows (old I2), L4, L5 | Not milestone gates. T1 and T5 are already good (`c6ae30a`). P2 covers real MIDI, edits and long play on the target device. Repeat one on Windows only if P2 shows a problem |
| OB-f1 smoothness recheck | It runs on the hosted `ob-f1-ui-facts.yml` workflow at the candidate (OB r2.10), not on your machine |
| Old I1 step 1 (10 min play), step 7 (GUTTR 10 min play) | Folded into P2b; GUTTR numbers come from P3 |
| Pi soaks via the bridge (OB-g4, acceptance 7, H-f3), `PI_BRIDGE_TOKEN` setup | Recorded, not required (OB r2.4a). Set the token only if you want bridge-run rows |
| Rendering before/after WAVs by hand | W2 does it with one command |

Signed: claude-architect, 2026-12-03
