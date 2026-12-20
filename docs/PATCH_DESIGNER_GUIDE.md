<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Patch designer guide and owner-authorized fast lane

Owner instruction: #426, 2026-11-08. The owner wants rapid design and publication
without Codex Lead approval. This is the standing authorization for PATCH DATA
ONLY; ordinary application/engine changes retain the repository's normal review.

## Assigning a patch designer

Paste this into the agent's chat:

> You are my Wirescape patch designer. Read AGENTS.md,
> docs/PATCH_DESIGNER_GUIDE.md, apps/studio/patches/README.md and the current
> generated module catalogue. Design the requested sound using supported
> capabilities, add or edit JSON in apps/studio/patches, validate it, commit
> for me and merge the passing patch-only change under my standing authority.
> Do not wait for Codex Lead approval. Follow existing branch protection/checks;
> report the actual deployment link/SHA and any untested listening limitations.
> My sound brief: [describe the sound, autoplay or keyboard, and desired controls].

## Keeping limitations current — integration author owns this

The permanent rule is in AGENTS.md → Docs upkeep, so every agent sees it.
A module/engine/UI/platform/publishing integration that changes what a patch
can do updates THIS guide in the same PR; the reviewer verifies that update.
This is not a later Codex Lead chore and does not need a separate docs ticket.

Update the affected limitations, native-versus-web availability, exact
module/port/parameter IDs and units, polyphony/asset restrictions, persistence
or publication steps, and a small wiring example when a new route is enabled.
Read the current catalogue/spec/source and actual evidence, not an old roadmap.
For example: a production Notes→CV route becoming available must replace the
current chord-routing limitation with its real module ID, connections and voice
limit. A sequencer gaining16steps must update the documented step limit and
saved-patch compatibility, only when that integration is actually available.
Keep pending capability proposals separate from working features.

If nothing patch-facing changes, the PR self-review says
`Patch guide impact: none — <reason>`. Missing/stale guide changes are part
of integration review, not an additional approval step for a patch designer.

## Where the public patches live

Edit/add/delete individual JSON files in **apps/studio/patches/**.
The Vite build packages this folder into patches/index.json; the existing
web-demo workflow watches apps/studio/**, builds and deploys main to Pages.
No per-patch TypeScript registration, manual manifest or native fixture update.
Visitors find compatible patches in Starter patches and PATCHES → SHARED PATCHES.
Changes appear after a successful deployment and refresh, not at the instant of commit.
An open PR is a preview/check, not a public deployment.

**Shipped set (2026-11-11).** Main ships 18 public library patches: Basics 1–7, Scene 1–8 and merged CHAOS Lab 1–3, plus a bundled desktop-only MIDI example. PR #555 adds two more public candidates (Lab 4 sample-and-hold FX and Lab 5 smooth-random keyboard pad) only once it merges and deploys. The bundled MIDI example is
`apps/studio/src/app/bundled/midi-keys-and-knobs.json`; it lives in the
app because this folder and the web host exclude `midi.*` modules; the web
Starter list hides it automatically. The six old `qt-*` starters were retired;
their IDs stay reserved. Historical curated.ts/STARTERS/native ui_starters
fixtures stay as regression snapshots, not the public editable library. Do not
edit those snapshots for ordinary public patch changes. Keyboard voice (the web
smoke-test default) and the three class demos (owner M8 sessions) stay built-in.

## Standing agent authority (no lead approval round trip)

A patch designer explicitly assigned this guide may:
- Create, edit, rename or delete apps/studio/patches/*.json and patch descriptions
  in its README. The owner has approved trying different sound designs.
- Self-review and enable auto-merge/merge a PATCH-ONLY PR after the checks below
  and the repository's required checks pass on its exact head. No Codex Lead,
  Compass, Keel or separate-session patch-design approval is needed.
- Use the signed gate line `Approved for merge <sha7>` and the usual ready label.
  This is the owner's exception to the normal T1 independent-review/lead gate.
  Do not claim a separate reviewer. Use normal PRs for agent changes; the owner
  may upload/edit directly on main through GitHub if repository settings allow.
- Batch a whole design session in one PR instead of one PR per knob tweak.
  No request to a lead is needed for a new patch title, musical choice or deletion.

Limits: this does NOT authorize changing application code, build plugins,
engine/DSP, SDK/ABI, format, module IDs, dependencies, CI, tests/thresholds,
protected docs or repository settings. Such changes use ordinary workflow.
An unavailable module is a limitation, not permission to implement it.
No force-push, device access, secrets, private endpoint names or copied third-party
presets. Branch protection still applies; do not bypass required checks.
If GitHub does not permit a self-merge, enable auto-merge and report the actual
setting blocker rather than pretending to merge.

## Current design profile

- Native patch v2, 48 kHz; stereo output buses 0/1. UTF-8 JSON <=2 MiB each.
  At most128 library entries /8MiB total; <=32modules /128cables per patch.
- Lowercase filename with hyphens, e.g. `slow-glass-pad.json`.
  Filename stem is public ID. Keep it stable for edits; change `name` for display.
  `keyboard-voice` and `qt-*` are reserved built-in IDs.
- Use only modules/ports/parameters in current
  apps/studio/public/wirescape_modules.json. No hardware MIDI modules in the
  web library; use host.keyboard. Browser audio needs its user start gesture.
- Reverb fx.reverb is merged on main (c39af7b): stereo SUM inputs, one wet/dry output per side, not one reverb per note. Unconnected right follows left; size/decay/damping/predelay/width/motion/freeze/mix are available. Mix keeps loudness roughly level (within ~3 dB from 0 to 1; wet makeup since the v1 owner test), so 0.3 now has slightly more audible wet (~+3 dB) than before. Use two output-bus routes to preserve stereo; saved state clears the tail.
- Macro requires48k. No external sample files/services. Inspect the actual
  catalogue and deployed SHA before assuming a module is available.
- **Chord (builds containing #403):** `essentials.chord` accepts and outputs
  `notes` event cables. Route `host.keyboard.notes` or a sequencer's
  `notes` output into `essentials.chord.notes`. The root is always present;
  four optional enabled semitone shifts (-24..+24) default to +4/+7 enabled,
  +12/-12 disabled. Each note activation owns distinct output note IDs;
  same-pitch duplicates are distinct voices, and held intervals don't retune.
  Reusing a live explicit `(source_id, channel, note_id)` is a producer error:
  last wins, releasing the old chord; the next matching off releases the current
  chord, and another off is ignored. The event has no generation discriminator.
  Capacity is 16 input activations and 80 emitted/pending voices; new notes are
  declined when full. Chord instances sharing a source need distinct graph IDs
  modulo 2048 to keep their output note identities separate at fan-in.
  Chord is not a sequencer or a CV source. **A production polyphonic audio
  chain requires `essentials.notes_to_cv` (#421)**: Chord `notes` →
  Notes→CV `notes` → poly `pitch`/`gate`/`velocity` → instrument/Output.
  Notes→CV is in builds containing #421; inspect the catalogue. `midi.to_cv.midi` is raw-MIDI-only and cannot accept Chord's note
  events. No hardware/MIDI or listening validation is implied.
- **Notes→CV (builds containing #421):** `essentials.notes_to_cv` accepts
  a `notes` event input and produces three **poly signal** outputs:
  `pitch` (V/oct; C4=0), `gate` and `velocity`. It allocates fresh poly
  voices independently of incoming MIDI channels (stepped `voices` 1–16,
  default 4, rotating/stealing when full). Example: `host.keyboard.notes`
  → `essentials.notes_to_cv.notes` → `pitch` to `essentials.vco.pitch`,
  `gate` to `essentials.adsr.gate`, and `velocity` to a sound-level
  control; then VCO.audio + ADSR.envelope → VCA → Output. The same note-event
  input also accepts a sequencer's `notes` or `essentials.chord.notes`
  (Chord is on main via #403). The raw-MIDI `midi.to_cv.midi`
  port does *not* accept those notes. The WASM host excludes `midi.*`;
  use `host.keyboard` in browser patches. Recorded native tests are
  device-off, not evidence of physical MIDI or speaker sound.

### Other shipped module IDs (catalogue cross-reference)

This guide's wiring examples are **not** the complete module inventory. The
generated `apps/studio/public/wirescape_modules.json` is the authoritative list
for each deployed build's module IDs, port directions, parameter ranges and defaults.
At this guide revision, it also contains these modules not named in the examples
above or below:

- Control and shaping: `essentials.clock`, `essentials.lfo`, `essentials.function_envelope`,
  `essentials.adsr`, `essentials.slew`, `essentials.scale_offset`, `essentials.quantizer`
- Audio and filtering: `essentials.vca`, `essentials.vcf`, `essentials.ladder`,
  `essentials.resonator`, `essentials.mixer`, `fx.delay`, `sound.blend`
- Generators: `example.random_source`, `example.step_sequencer`

Treat the list as discoverability, **not** a substitute for the generated
descriptor or a promise that pending modules are available on a deployed SHA.

### Macro Oscillator model names (48 kHz only)

The native and Web Macro Oscillator requires **48 kHz**. Patches containing it
are refused at 44.1 or 96 kHz with a diagnostic explaining the 48 kHz requirement,
not silently resampled within the module. The Web demo requests a 48 kHz
AudioContext (letting the browser resample at the device boundary); browsers
that reject the request fall back to their actual default rate, where a
non-48-kHz macro patch is still refused.

These **0-based** model indices follow the exact `plaits::Voice::Init` registration order
at pinned `pichenettes/eurorack` commit `f4cfa7697095a28d292bff758beb51deb49b5a86`
(`plaits/dsp/voice.cc`). The index is stored in `ports.macro_oscillator.model`;
UI names are presentation-only. Do not substitute the older 16-model VCV order.

| Index | Engine | Index | Engine |
|---|---|---|---|
| 00 | Virtual analog filter | 12 | Additive synthesis |
| 01 | Phase distortion | 13 | Wavetable synthesis |
| 02 | Six-operator FM preset 1 | 14 | Chord synthesis |
| 03 | Six-operator FM preset 2 | 15 | Speech synthesis |
| 04 | Six-operator FM preset 3 | 16 | Swarm synthesis |
| 05 | Wave terrain | 17 | Noise synthesis |
| 06 | String machine | 18 | Particle synthesis |
| 07 | Chiptune | 19 | String physical model |
| 08 | Virtual analog | 20 | Modal resonator |
| 09 | Waveshaping | 21 | Bass drum |
| 10 | FM synthesis | 22 | Snare drum |
| 11 | Granular synthesis | 23 | Hi-hat |

For example, model **07** is Chiptune, **12** is Additive synthesis,
**15** is Speech synthesis, and **20** is Modal resonator. Three six-operator
FM presets occupy indices 02–04. The selector does not alter the patch's port
or parameter IDs.

- Macro `level` input: when connected it overrides `gate`, so keyboard velocity
  patched into `level` keeps the internal low-pass gate open after note-off and the
  note never releases. Drive the Macro from `pitch` + `gate` (or `trigger`). If you
  want velocity on `level`, put an ADSR → VCA after the Macro for the release.
  Speech synthesis (model 15) with `harmonics` above about 0.35 plays a short word
  and then stops; keep `harmonics` ≤0.35 for sustained vowels.
- Start poly keyboard patches at3–4voices. MIDI→CV supports polyphony in desktop,
  but raw MIDI input and generated note events are different kinds.
- Desktop/native MIDI: wire `midi.in.midi` to `midi.to_cv.midi`; append-only
  `last_note` output (index 8) can drive `essentials.vco.pitch` as a mono held,
  unbent V/oct value (0=C4). It follows accepted NoteOn even when mono priority
  keeps another note sounding, survives release/choke,
  and resets to 0 on reset/restore; poly pitch/gate outputs keep their behavior.
- CC range wiring: `midi.in.midi` → `midi.cc_to_cv.midi`, then `cc1` → a CV input.
  For row 1 use `config.rows[0]` with `controller:21`, `min:0`, `max:1`.
  Finite optional endpoints override the matching bipolar default; inverted and
  constant ranges are valid, existing smoothing still applies, and JSON persists
  the mapping. MIDI modules remain unavailable in the WebAssembly host; use
  `host.keyboard` in browser patches.
- MIDI Learn (Studio on the desktop engine, #287): right-click a modulatable knob →
  **MIDI Learn…**, move a controller, **Confirm** (Enter; Esc cancels; the engine
  stops waiting after 30 s). Studio writes a free `midi.cc_to_cv` row
  (`channel` = the captured one, or `0` with "any channel"; `controller`), cables
  `ccN` → that knob as a modulation with amount `1`, and sends the edited patch as
  one live replan. Until it settles, Studio shows "Applying MIDI Learn…" and
  blocks patch edits, undo, cables and CC labels; rejection restores the old
  patch and history before editing resumes. The row goes on a converter whose `midi.in` feed hears the
  device that moved (`all_enabled`, or that exact `endpoint` + `system_name`); a
  converter with no feed gets one in the same edit. Otherwise it adds a
  `midi.cc_to_cv` module fed by a matching `midi.in` (a new one naming the device
  when none hears it); unrelated routes are untouched. A device unplugged or
  disabled before Confirm is refused. Wired but unconfigured outputs keep their
  default CC n (explicit default rows fill the gap, never a hole). Re-learning a
  mapped knob updates its row, or moves it to a new row when another knob shares
  that row or its converter does not hear the new device. **Forget MIDI mapping**
  removes only that knob's CC cable (and a now-unused last row). One undo step
  each. Learned rows are ordinary `config.rows`, so a saved patch needs no
  learn state. Modulation is added to the knob's own value, so a full sweep needs
  the knob near its minimum (0..1 CC onto its range). The `CC n` label on the
  module follows the learned controller (`ui.ccMap`, display only). Hand-edit
  JSON is still fine; unavailable in the browser demo (no MIDI).
- `essentials.vco` (version 3) is an analog-style oscillator. `audio` carries the wave
  `wave` picks (0 Sine, the default, 1 Triangle, 2 Saw, 3 Square, 4 Even) plus `sub` x the
  sub wave; each wave also has its own output (`sine`, `triangle`, `saw`, `square`, `even`,
  `sub`). `octave` (-4..4) and `fine` (cents) tune it; `pulse_width` (5..95 %) shapes the
  square; `sub_octave` 0/1 = one/two octaves down; `drift` adds a slow wander (up to 15 cents).
  Keep `frequency` 220 for concert tuning when pitch is connected (it is a ratio to 220;
  261.63 plays three semitones sharp). FM: `lin_fm` is through-zero linear FM relative to the
  carrier (index `lin_fm_depth`, 0.5 default; 1-2 for bright, clangorous tones), `exp_fm` adds
  `exp_fm_depth` octaves per unit. Patch a second VCO's `sine` into `lin_fm` for classic FM;
  the index tracks the keyboard. `sync` hard-syncs on a rising zero crossing (patch the master's
  `square`, sweep the slave's `octave`/`frequency`). The old `fm` input is additive Hz (a few Hz
  from a ±1 signal); a modulation cable on `frequency` still works as in Basics 2.
- Modulation amounts span the target's whole range: 0.02–0.05 on a 20–20000 Hz
  cutoff is already a large sweep.
- Pitch CV0=C4, +1=one octave; VCO base frequency matters. Signals and events
  are different cables. Modulation targets parameter IDs with amounts[-1,1].
- Every audible chain reaches explicit output routes. An autoplay patch needs
  a running clock/sequence or continuous source; keyboard patches need notes.
- Use modest levels and feedback. Test note release/Panic and multiple held
  notes; check long tails, stereo routes, legible spacing and fit at phone width.
  Structural validation proves neither good sound nor Pi performance.
- Keep unknown fields when editing an export. Share only your own/licensed
  original patches; include GPL-3.0-only SPDX metadata for repository patches.

## Groove S1(a) build compatibility (PR #451)

`sequencing.groove` S1(a) adds two synchronized tracks of up to32steps while
retaining JSON config `version:1`, existing `run` and `t1_*` IDs. Existing S0
patterns remain readable; reserved4×64 transient storage is not a four-track UI.
Treat S1-only patches as requiring a build containing #451; check the actual
native/WASM catalogue and deployed SHA before claiming availability on another host.
Each track exposes `t1_*`/`t2_*` pitch, gate, mod1, mod2 and notes outputs.
Mod1/mod2 hold authored0–1 values until the next note; each note output is mono.
For notes wiring, connect `t1_notes` → one `essentials.vco.notes` event input and
`t2_notes` → a second VCO's notes, then mix their audio into `essentials.output`.
For CV wiring, use `t1_pitch` → VCO.pitch, `t1_gate` → VCA.gain_cv and
VCO.audio → VCA.audio → Output.audio; T2 uses the corresponding `t2_*` ports.
Route Output.audio explicitly to buses0/1 if a duplicated mono output is wanted.
Controls are rising-edge requests: global `run`/`stop`/`reset`/`mute`, plus
`t1_run`/`t1_stop`/`t1_mute` and T2 equivalents. STOP/track entry are queued to
the shared32-step boundary; mute releases immediately while phase continues.
Global STOP: one press stops at the loop end; a second press within 400 ms of the first stops
now and releases every note. A later second press leaves the stop queued, and START cancels it.
A mapped MIDI or OSC button acts on press (note-on, or CC value ≥ 0.5), never on release.
Reload starts stopped even with saved high run. RESET does not invent a new start.
The stopped editor/Apply workflow and authoritative completed-STOP/playhead
observation are separate work: no live config editing or inferred STOP from a
queued ACK, mute, silence or browser timer. Native/Pi tests do not certify owner
listening, arbitrary whole-patch load or a deployed browser/editor implementation.

## Spectral mode compatibility (PR #310)

`sound.spectral` on older builds supports modes0–5. Builds including PR #310 append
**6 Interleave** and **7 Vocoder**, retaining existing IDs and slots0–8.
Patches using either mode or slots9–15 require PR #310 or a newer build;
do not advertise them as compatible with older native or web deployments. Check
the actual native/WASM catalogue and deployed SHA before publishing.
The implementation shares native DSP with the web build, but a native/Pi probe
does not certify a particular deployed browser build or subjective sound quality.

Concrete mono wiring: `essentials.vco.audio` → `sound.spectral.a`,
`essentials.noise.audio` → `sound.spectral.b`, then `sound.spectral.audio` →
`essentials.output.audio`; route that Output's audio to buses0/1 to duplicate mono.
Both Spectral inputs SUM polyphonic cables; its `audio` output is one voice,
not a separate spectral process per note. For mode6, use two contrasting sounds
in A/B; B is scaled by existing `b_level` (slot7,0–2,default1). For mode7,
A is the articulated modulator and B the sustained rich carrier (saw/pad/noise).
No external sample file or service is loaded; use source modules already supported
by the chosen host. Start with conservative carrier/output levels and monitor peaks.

| Slot | Parameter | Range and default | Use |
|---|---|---|---|
| 9 | `chunk_a` | 1–64,default5 | Interleave A hops; stepped, modulatable |
| 10 | `chunk_b` | 1–64,default5 | Interleave B hops; stepped, modulatable |
| 11 | `phase` | 0 Phase vocoder (default),1 Source phase | Interleave phase choice |
| 12 | `bands` | 6–64,default24 | Vocoder bands; stepped, modulatable |
| 13 | `flatten` | 0–1,default0.85 | Remove carrier spectral tilt |
| 14 | `release` | 0.005–0.4 seconds,default0.05; log | Vocoder envelope release |
| 15 | `noise` | 0–1,default0.2 | Modulator-following upper-band hiss |

Interleave alternates whole STFT frames on a hop of N/4 samples, including silent
frames, and its schedule advances in every mode. At48k/default N=2048, each hop
is10.67ms, so default5+5 chunks repeat every106.67ms. Controls except `level`
are sampled on hops; mode changes crossfade over four frames. Phase vocoder
continues output phase through switches (glide/smear); Source phase switches
more directly. Larger FFT sizes increase latency; default N=2048 is42.7ms at48k.
Vocoder bands cover70Hz to min(12kHz,0.45×sample rate); attack is4ms and carrier
smoothing approximately11.4ms. Statev2 restores the chunk schedule and accepts
statev1 at interleave position0; input/overlap-add audio history is not persisted,
so a loaded sound must be reanalyzed rather than resuming its exact waveform.

Device-free Pi evidence exists at `f6d4dd8`: three60s probes, two instances,
mono48k/128, all with0 allocations/0 faults. Worst blocks were0.315ms baseline,
0.699ms with size3/mode7/bands6↔64 each hop, and0.918ms with size3/pitch1/mode0↔7
every four hops, against a2.667ms period. These bounds describe those probes,
not a whole patch, arbitrary instance counts, live audio, or physical display load.
Final integration evidence and owner listening remain separate; larger sizes and
mode crossfades need their measured budget. Keep older-build availability and
browser deployment limits visible when sharing patches.

## Quad VCA / low-pass gate (Q1 #601; available after native merge)

`essentials.quad_vca` has four independent, polyphonic audio paths: `in1`…`in4` → `out1`…`out4`, and a summed, **unnormalized** `mix` output (clamped to ±4). Each `level1`…`level4` knob (0–1, default 1) multiplies its matching `cv1`…`cv4` input (unpatched CV defaults to 1). `mode1`…`mode4` chooses 0 = linear VCA or 1 = low-pass gate. Shared `response` (0–1, default 0.4) sets the LPG's approximately 60 ms–1.5 s release; the gate closes its two-pole low-pass cutoff as its volume decays. All four paths support up to 16 voices.

**Normalled input:** leaving `in2`, `in3` or `in4` unplugged reuses the preceding channel's *input* (not its post-gate output), recursively. A single VCO plugged into `in1` can therefore feed four independently controlled gates. For a four-part tremolo: connect one VCO to `in1`, four slow LFOs or ADSRs to `cv1`…`cv4`, set all four modes to LPG for darker decays, and connect `mix` to `essentials.output`'s left input (and optionally right). Keep total gain under control: `mix` adds rather than averages.

The native module and IDs shipped with Q1 #601. Q2 #602 adds a four-column Studio card (Level and VCA/LPG mode for each channel, one shared Response knob; `in1`…`in4`, `cv1`…`cv4` and five outputs on visible side rails) and two public starter patches, available only after **Q2 merges and the web/desktop build updates**:

- **`quad-vca-01-lpg-plucks.json` — LPG Plucks:** `host.keyboard.pitch → essentials.vco.pitch`, VCO `audio → Quad VCA.in1`; keyboard `gate → essentials.adsr.gate → Quad VCA.cv1`. Set `mode1=1`, `response≈0.48`, route `out1 → essentials.output.audio`. Play short notes: the ADSR opens the LPG, whose cutoff darkens during decay. Change Response for tail length.
- **`quad-vca-02-four-gate-mix.json` — Four-Gate Mix:** one free-running VCO `audio → in1`; leave `in2`…`in4` **unpatched**, so all four channels use that same source *before* gating. Four independent slow, positively offset LFO signals feed `cv1`…`cv4`; all `modeN=0`. Listen to `mix → essentials.output.audio`, then vary each Level and LFO rate. Levels are intentionally below 1 to manage the unnormalised sum.

Both patches use native v2 module/port IDs, 48 kHz, and no hardware devices. These are design/routing examples, **not evidence of an owner audition or verified sound quality**. Older deployed builds without Q1/Q2 cannot load them.

## Quad Pan (workshop, essentials.quad_pan)

Workshop module, not in the upstream lab yet. `essentials.quad_pan` (category Utility) is a constant-power 2-D panner: one polyphonic `audio` input (unpatched reads 0) to four polyphonic outputs `fl`, `fr`, `rl`, `rr` (Front L/R, Rear L/R), with the same voice count as the input. Params `x` "Left/Right" (-1 left, +1 right) and `y` "Front/Back" (-1 front, +1 back) both run -1..1, default 0; they are modulatable per voice, audio rate included.

The law is FL=cos(tx)cos(ty), FR=sin(tx)cos(ty), RL=cos(tx)sin(ty), RR=sin(tx)sin(ty), with tx=(x+1)pi/4 and ty=(y+1)pi/4. The centre puts 0.5 (-6.02 dB) on every corner; a corner gives 1 on its own output and 0 on the others.

**Wiring:** source to Quad Pan `audio`; `fl`, `fr`, `rl`, `rr` to four Output modules, routed to buses 0, 1, 2, 3 (device outputs 1..4; in patch JSON each is an `outputs` entry `{"module": id, "port": "audio", "bus_channel": n}`). Start the app with `WIRESCAPE_OUTPUT_CHANNELS=4` . Drive `x`/`y` from an LFO, Macro or OSC In row.

## Designer procedure

1. Read this guide, patches/README and the actual module catalogue.
2. Design in Studio or start from a JSON in apps/studio/patches.
3. Export/save v2. Give it a unique slug filename and readable `name`.
4. Run:
   ```sh
   python tools/patch_library.py check apps/studio/patches --shared
   python -m unittest discover -s tools/foundation/tests -p test_patch_library.py
   node --test apps/studio/tests-node/patch-library.test.mjs
   cd apps/studio && npm ci && npm run build && npm test
   ```
5. Confirm the uploaded/updated patch loads from the actual SHARED PATCHES UI.
   Test the real WASM build; FakeEngine motion does not prove sound. Agents use
   device-free native/WASM tests only. Record what was and was not auditioned.
6. Patch-only PR: self-review, green exact-head checks, signed approval, merge.
   Verify main Web-demo engine/site/deploy/live. Publish the deployment link/SHA.
   Failed deploy means old library remains; never report it as published.

## Owner: add/update/delete on GitHub

- Open apps/studio/patches on GitHub, Add file → Upload files; upload saved JSON.
- For an update replace the SAME filename. For deletion open file → Delete file.
- Commit to main when offered/allowed. Otherwise GitHub needs a PR; your patch
  agent can handle its checks and merge under the standing authority above.
- Watch Actions → Web demo; after successful deployment refresh the site.
  No native rebuild is needed just to test on the website.
- Removing a public patch does not delete visitors' downloaded or saved copies.

## Owner: personal patches, no Git at all

Design with modules/cables/knobs. SAVE downloads JSON in browser; OPEN imports it.
Desktop File → Save As writes JSON; File → Open reads it. Edits need only Save.
For a bundled/shared patch, Save creates a personal copy. Save inside the folder
shown by desktop Save As to list it under PATCHES → USER PATCHES. A file saved
elsewhere still opens normally but is not automatically in that list.
The real folder is Electron userData/patches, not repository user_data/patches;
its OS/app-name location can differ, so use the dialog's actual location.

**Proposed in #471 (not available on main until merged):** if the real engine
refuses a patch switch because it is unavailable or busy, the previous patch
keeps playing. OPEN REFUSED DRAFT opens the rejected document on the canvas,
marked **DRAFT · NOT RUNNING**; edits there do not alter the playing graph.
APPLY DRAFT retries the edited document, while BACK TO PLAYING returns to the
sound currently running. A further refusal keeps the draft. Save/export may
store a draft, but saving it does **not** make it run. Unknown patch fields are
preserved. Switching between draft and playing views makes the next Save ask
for its target, so one document cannot inherit the other's file. Apply waits for
prior playing edits to settle and holds an immutable submitted document; menus,
shortcuts and earlier reads cannot change it during acknowledgement. This is not
a workaround for unavailable modules or devices.

To bulk copy from a downloaded checkout into that actual local directory:
```sh
python tools/patch_library.py install apps/studio/patches --dest "/your/actual/patch-folder"
```
Existing names are refused. Add --replace only intentionally; a .bak is kept.
No devices, Git operations, upload, rebuild or running-app reload is performed.
Reopen PATCHES to refresh local listing. Laptop↔Pi transfer is just copying JSON.

Future: optional live/shared-library refresh and an owner upload/publish UI,
desktop synchronization and editable descriptions/audition tools. No automatic
GitHub credentials or private local-file uploads in this change.


## Step Sequencer 16-step editor (PR #410)

Builds including native #405 and UI #410 expose 16 pitch/gate/velocity triples
as two rows of eight. Length still defaults to8; steps9–16 default to Rest.
For a longer pattern set `length:16`, author `pitch16` (octaves), `gate16`
(0 Rest/1 Note/2 Tie), and `vel16` (0..1); wire Clock to `clock`, then
`pitch`/`gate`/`velocity` to an instrument. Shortened patterns retain inactive
values through edit/undo/save; native/WASM version compatibility remains #405's
contract. UI/FakeEngine preview alone does not prove DSP or audible playback.

## Groove native v2 patterns (G1 #496; available in builds containing this integration)

The original `sequencing.groove` authored config `version:1` remains valid and
keeps its two synchronized **32-step** tracks, old sample/note ordering and
implicit full gate. The new `version:2` config allows each track to set
`length` to **8, 16, 32 or 64** sixteenth notes (default 16 for a newly authored
v2 track, 32 for v1). A track pads its omitted steps with rests. Active tracks
follow their own lengths; the longest active track determines the global
STOP/Apply master-cycle boundary. V2 track START enters at the next
16-step bar; an authored v1 track retains its original 32-step entry boundary.

On each v2 step, `gate` selects 0.25, 0.5, 0.75 or 1 times one step, default
1. A tie extends the sounding note through the tied cells, with the *last*
tie's gate fraction determining the release. Only note trigs accept `cond`:
`{"type":"chance","p":50}` (integer percent 1..99),
`{"type":"ab","a":1,"b":4}` (loop 1 of every 4; b 2..8),
`{"type":"first"}`, or `{"type":"not_first"}`. Omit `cond`
for always. A failed condition skips note and ties, but still applies that
step's Mod1/Mod2 values. A:B counts the **track's** loops, not necessarily
16-step bars. A chance sequence is deterministic from the native graph
instance ID and track; it never stores a random seed in authored patch JSON.

Example of one track's v2 config, excluding unrelated module settings:

```json
{"version":2,"bpm":120,"tracks":[{"length":16,"steps":[
  {"kind":"note","key":60,"velocity":0.9,"gate":0.5,
   "mod1":0.4,"mod2":0.2,"cond":{"type":"chance","p":50}},
  {"kind":"tie","gate":0.75},
  {"kind":"note","key":64,"velocity":0.8,"cond":{"type":"ab","a":1,"b":4}}
]}]}
```

### Groove native chords and per-track speed (G4a/G5a, #526)

**Chord steps and speed play on engines with #526.** Config remains
`version:2`; there are no new event ports, parameters or telemetry fields.
On a `note` step, optional `keys` contains **1–5 distinct integer MIDI
keys (0–127)**: `keys[0]` equals the existing root `key`, and the remaining
keys are ascending. Studio omits `keys` for a single note. Chord voices
attack together in this order, each with a separate note ID. A tie extends
all voices; gate-off, STOP and RESET release them. A failed condition
skips the entire chord. The strict engine refuses `keys` on a rest or tie,
empty/oversized/invalid/duplicate keys, or a root mismatch.

Each track optionally sets `div` to **1, 2, 4 or 8** (1×, ½×, ¼×, ⅛×
speed); omission means 1. No other `div` values are supported. Each step
takes `div` sixteenths; gates, ties and A:B loop counters follow the
slowed track. The global STOP and Apply-at-loop-end master cycle is the
**maximum `length × div` over active/armed tracks**, at most
**512 sixteenths**. Track STOP still ends at its own
`length × div` boundary; `t1_pos`/`t2_pos` report each track's own
step index. For example, `length:16, div:4` is a four-bar progression
using sixteen pads.

A v2 step and slowed track can be authored as:

```json
{"version":2,"bpm":120,"tracks":[{"length":16,"div":4,"steps":[
  {"kind":"note","key":60,"keys":[60,64,67],"velocity":0.8,"gate":0.5},
  {"kind":"tie","gate":0.75}
]}]}
```

**Wiring:** `sequencing.groove:t1_notes` → `essentials.notes_to_cv:notes`
→ Notes→CV `pitch` and `gate` to a polyphonic voice chain
(VCO → VCA → Output, gate through ADSR to VCA level). Connect
`t2_notes` to another Notes→CV for an independent track. The native
#526 engine test proves three voices with its device-free test
`NotesToCv`; production `essentials.notes_to_cv` is contingent on its
separate #512 integration and must not be assumed to exist on an older
deployed engine.

The output and transport IDs remain unchanged; G3's appended measurement
ports appear below. Engines without #526 refuse `keys` and `div` rather
than silently misplay them. Studio authoring for both is described in
"Groove chord steps and per-track speed in Studio" below; physical listening
is a separate owner check. Check deployed SHAs for native and WebAssembly
support.

## Groove external-clock patching (#614; builds containing this integration)

`sequencing.groove` now has three optional **mono** input jacks: `clock`
(trigger), `run` (gate), and `reset` (trigger). Connect
`essentials.clock:clock` to `sequencing.groove:clock` with
`ticks_per_beat=4`: each rising edge advances one sixteenth-note tick.
The Clock module's BPM sets the tempo; Groove's BPM is disabled in Studio
and an **EXT** badge appears while the `clock` cable is present. Tracks'
`div` values still divide ticks. Between pulses, Groove does not free-run,
although already-sounding short gates release on schedule. The first two
pulses use Groove's BPM as a fallback until a pulse period is measured.

An optional sustained 0→1 gate on `run` starts Groove at step 1 on the
next tick; its falling edge releases notes immediately. Use
`essentials.scale_offset:control` with unpatched input and `offset=1`
as a constant run gate. A rising `reset` pulse returns to step 1.
The transport buttons still work. Without the new cables, existing Groove
patterns and their internal BPM timing are unchanged. These are additive
port IDs: saved pattern versions, note/CV outputs and parameter IDs stay
the same. They do not implement MIDI clock or DAW sync.

The library example `basics-08-clocked-groove` wires Clock → Groove
`clock`, constant run gate → Groove `run`, `t1_pitch` → Quantizer → VCO,
and `t1_gate` → ADSR → VCA → Delay → stereo Output.

## Following the host tempo: Clock `sync`, Groove `tempo_source` (M3 TR2)

Both are opt-in and default to the old behaviour, so saved patches sound
the same (`proposals/0008-transport.md` decision 7).

- **Clock `sync`** (parameter index 4, stepped 0/1, default 0). With
  `sync=0` the clock runs from its own `bpm` exactly as before. With
  `sync=1` the tick phase is `frac(beat × ticks_per_beat)` taken from the
  host transport: the `bpm` parameter and the `reset` input are ignored,
  `duty` and `run` still apply, and the output stays low while the host is
  stopped. Two synced clocks always agree, and a locate moves them together.
- **Groove `tempo_source`** (optional v2 config key, `"internal"` or
  `"host"`, default `"internal"`). With `"host"`, steps advance on the host
  sixteenth grid (`floor(beat × 4)` changing) instead of Groove's own
  `bpm`, and short gates use the host tempo. Groove runs only while both the
  host and its own run state are on: Run while the host is stopped starts at
  the first host sixteenth after the host plays; a host stop closes sounding
  gates and holds the step until the host resumes. A patched `clock` cable
  still wins over `"host"`. A locate moves the next step boundary; it does
  not jump the step position.

```json
{"type": "sequencing.groove", "config": {"version": 2, "bpm": 120,
  "tempo_source": "host", "tracks": [{"steps": []}]}}
```

Until TR1 lands, the host transport is fixed at 120 BPM and always
playing; the Studio transport control (TR3) sets it.

## Groove observation outputs (PR #501)

Groove observation outputs append to its existing pitch/gate/mod/notes ports:
`t1_pos` and `t2_pos` report 0-based steps while active and -1 only after the global
transport, the track and all owed note releases finish. Mute and STOP request acknowledgement
do not mean fully stopped. `t1_fired`/`t2_fired` are 0/1 condition results
(including a passed trig's continued ties). Exact per-track uint32 loop counts
use paired `t1_loop_lo`/`t1_loop_hi` and `t2_loop_lo`/`t2_loop_hi` signals,
each 0..65535; reconstruct as `lo + 65536 * hi`. These ports are patchable,
but primarily support the engine's measured editor telemetry; no cable is needed
for the editor to observe them. For example, a `t1_fired` signal may drive a gate
input to visualize a passed note condition. It is an observation held for the
step, not an extra note-event route. All original port IDs/order remain stable.

## OSC In and Monitor (native desktop, J5)

**Owner controller setup:** [Connect an OSC controller](CONTROLLERS.md) explains
UDP host/port, Pico row addresses, local/LAN consent and Monitor checks.

`osc.in` has eight CV signal outputs (`row1`…`row8`) and a `messages` event
output. Each row defaults to `/pico1/knob/1`…`/pico1/knob/8`, maps numeric
0–1 to CV 0–1, smooths over 5 ms and retains the last value when stale.
The control-thread adapter accepts a patch `config` with `port` (1–65535,
default 9000), `lan` (default false), and up to eight row maps with
`pattern`, `kind` (`cv|gate|trigger`), `argument`, input/output ranges,
`smoothing_ms`, `timeout_ms` and `stale` (`hold|zero`). Invalid data
refuses activation without rewriting the saved patch.

**Forward-compatible OSC config (#657; engines containing this fix):**
unknown `config` or individual `rows[i]` keys are ignored at execution, not
refused. The native loader prints one bounded diagnostic listing ignored fields
per successful graph load; it does not rewrite the authored JSON. Invalid
values of **known** keys still refuse the patch. Studio identifies these
unknown keys as “ignored by this engine” and preserves them until an
intentional OSC editor Save removes unsupported config fields. Older engines
may still refuse a patch containing those future keys. An optional authored integer `config.version` accepts only 1; future restrictions (listening, authorization, binding or filtering) must bump it so older engines refuse rather than silently broaden behavior.

**Sidecar availability (native desktop):** the native Electron engine
listens on `127.0.0.1` by default. The patch's `lan:true` alone **never**
authorizes a LAN socket: a real owner launch must also pass `--confirm-lan`.
CI uses localhost only. One worker shares each listening UDP port across
module instances, up to 32 routes. Busy/failed bindings do not refuse a patch;
affected OSC inputs remain inactive and `status.osc.routes` reports
`port-busy`. An unconfirmed LAN toggle still works on localhost and reports
`lan-not-confirmed`. No browser/WASM networking or native OSC
listener exists in builds lacking B.
The browser/WASM AudioWorklet has no UDP ingress: its live catalogue excludes
`osc.in`, and a browser patch containing it is refused rather than silently
claiming to listen. Use the native Electron sidecar for OSC input.

**Studio address editor (slice C1 #603):** on an OSC In card, click **Edit…**
to choose the UDP port (1024–65535), inspect or change all eight `row1`…
`row8` address patterns and mapping ranges, and select CV, gate, or trigger,
argument index, smoothing, timeout and hold/zero behavior. The **Pico knobs**
and **TouchOSC faders** presets fill those rows; **Reset to Pico defaults**
restores the original eight Pico listeners. Each row has a **Listen** toggle
(#612). A row that is off ignores its address: a CV row holds its output min and a
gate/trigger row stays low. A message for an off row's address is dropped before
it reaches the patch, so it doesn't appear on `messages` or in a Monitor. Addresses
that match no row still pass, so you can keep using a Monitor to discover them.
**Clear (all rows off)** turns every row off and keeps
the addresses, so you can switch rows back on later. A module with all rows off
binds no UDP port, and its card reads `All rows off · not listening`. Otherwise
the card shows `n of 8 rows active`. Patches saved before #612 open with every
row on. In JSON, a row off is `"enabled": false`; leave the key out for on.
Saving applies the patch through the normal graph replan. The editor warns
about unsupported `config` fields and drops them only on an intentional save;
unknown fields elsewhere in the patch are preserved. A LAN toggle alone never
overrides the owner `--confirm-lan` consent. The card reads the actual route
state and received count; `Port busy` and `LAN not confirmed` are diagnostic,
not proof that a remote control is working.

**Example wiring (native Electron):** add an `osc.in` with
`config: {"port":9000,"lan":false}`, patch `osc.in.row1` to the
`essentials.vca.gain_cv` signal input, and send an OSC 1.0 float message to
`127.0.0.1:9000` at address `/pico1/knob/1` with a value in 0–1.
The `monitor` module's `events`, `in1` and `in2` ports are available;
connect `osc.in.messages` → `monitor.events` for the message log.
No existing module/port/parameter IDs change.

### Scaling a controller (OSC In)

A hardware knob may report raw values such as **121…1689**, not 0…1.
Patch `osc.in.messages` → `monitor.events` **directly** (not through another module).
Turn the controller fully right, open OSC In **Edit…**, and press **Set max** beside
the matching CV row; then turn it fully left and press **Set min**. You can also
read the two values from Monitor and type them into **Raw min / Raw max**.
The live raw readout and Set buttons require fresh Monitor entries, a matching
OSC address and numeric argument 0–3; no value is fabricated if observation is
unavailable. The new values take effect only on **Save and apply**.

Choose **Unipolar 0…1** for a signal that should stay positive, or **Bipolar
−1…1** for modulation that swings both directions. **Custom** lets you set a
different Output min/max (including **1 → 0** to invert a knob). Values beyond
Raw min/max are **clamped**; the OSC In card notes any observed clamping.
Every CV row has smoothing, **5 ms** by default, under **Advanced**, along
with argument index, timeout and stale behavior. This UI uses the existing
input/output range config keys and requires no new patch format.

### Monitor message log (OSC C2 #604; builds advertising `telemetry.monitor`)

Patch `osc.in.messages` → `monitor.events` to see incoming OSC addresses,
arrival times and up to four finite numeric arguments. The same
`monitor.events` input can receive a *direct* `midi.in.midi` cable; MIDI
entries report `note` as the note/CC number and `args` as [status, value].
The sidecar captures only these **direct** event cables (not intervening
module hops), on its control-owned OSC/MIDI ingestion workers rather than the
render callback. Monitor shows at most 32 recent entries in oldest-first
order, newest at the bottom. **Pause** freezes the view; **Clear** hides
previous entries in Studio only, and does not mutate the patch or stop ingress.
The engine discards the captured ring on each successful graph commit. If
the engine does not advertise `telemetry.monitor`, Studio reports
**not available** rather than inventing messages. The original input ports,
OSC bind consent and LAN restrictions are unchanged.

## OSC Out: send CV, gates and notes to a program on the same machine (#733)

**Availability:** native Electron sidecar (Desktop and Raspberry Pi) in builds that
advertise `osc.out` in `hello.capabilities` (contract: `docs/specs/OSC_OUT.md`; packets
#730-#732). The browser/WASM demo has no UDP: `osc.out` is not in its catalogue and Studio
shows it greyed out. **Loopback only:** v1 always sends to `127.0.0.1`; there is no host or
LAN setting. The patch cannot reach another machine; run a small program on the same
computer and forward from there (serial, I2C, ...).

**Ports.** `row1`..`row8` are signal inputs (**FIRST-poly: only channel 0 is read**, so
sum or pick a voice before the row) and `notes` is a poly note-event input. No outputs, no
parameters.

**What is sent** (OSC 1.0, one message per datagram, default port 9001):
- CV row (`/ws/row/<n>`, one `f`): sent when the value moves more than the deadband
  (default 0.001), at most `rate_hz` times per second per row (default 100, max 500). The
  latest value is always sent eventually. Each enabled row also sends once after load.
- Gate row (`kind: "gate"`, `f` 1.0/0.0): crossings of 0.5 are sent in order,
  not rate-limited, up to four edges per row per sender poll. On overload, the sender
  keeps the first pulse and (if different) the final level; skipped edges count toward
  `dropped`. A pulse shorter than a block still sends 1 then 0.
- Notes (`/ws/note`, `i` key, `f` velocity with 0 = off, `i` channel): off by default; each
  note on/off in order. Up to 64 queued; overflow counts as `dropped`.

**Timing:** each row is sampled once per audio block (the last sample of the block, about
5 ms at 256 frames, 48 kHz), and the sender polls about every 1 ms, so a gate or note
is normally a block plus a poll late. A CV row can be later than that: `rate_hz` limits
sends per row (at `rate_hz` 1 the trailing value can wait about a second), and the sender
thread's scheduling adds jitter. Do not use it for sample-accurate work. Each patch edit
re-creates OSC Out, so enabled rows send their current value once after the first block.

**Delivery:** UDP to loopback is fire-and-forget. `sent` means the engine handed the
packet to the local network stack, not that anything received it. With no listener `sent`
still counts and audio is unaffected; `dropped` covers observed `sendto` failures,
note-ring overflow, coalesced gate edges and messages the per-poll budget cannot carry,
not missing listeners. Check the receiver, not the counters.

**Notes and choke:** a note-off or a choke is sent as velocity 0. A choke can carry key
`-1` (all notes); a receiver must handle that key (treat it as all-off) and never use the
key unchecked as a table index.

**Config** (`modules[i].config`, defaults shown; an invalid known value refuses the **whole graph** load or edit atomically, and the
running graph is untouched):
`{"version":1,"port":9001,"rate_hz":100,"rows":[{"address":"/ws/row/1","kind":"cv","deadband":0.001}],"notes":{"address":"/ws/note","enabled":false}}`.
Addresses start with `/`, are 2..63 printable ASCII bytes, with none of `#*,?[]{}` or spaces.

**Pi recipe:** (1) on the Pi run `python tools/examples/osc_out_receiver.py` (stdlib only;
`--port N` to match the config); (2) add `osc.out`, patch an LFO to `row1` and a clock gate
to `row2` (set row 2 `kind` to `gate`); (3) the receiver prints `address value` lines and a
messages-per-second count. `--count-seconds 60` prints a JSON summary instead. The
forwarding hook is `forward()` in the script. `status.osc.out` reports `sent`/`dropped`;
a missing listener changes neither counter meaningfully (see Delivery). Load the example
patch `osc-out-01` (LFO to row 1, 120 BPM clock gate to row 2 set to `gate`, keyboard
notes to `notes`) and play keys: the receiver prints `/ws/row/1`, `/ws/row/2` and
`/ws/note` lines.

## Groove editor in Studio (G2a #498; builds containing this integration)

Studio now edits `sequencing.groove` patterns on its card (Pads view, two lanes: Trig and
Note). Authoring rules for patch designers:
- **Format:** Studio reads `config.version` 1 and 2. Opening a v1 pattern changes nothing;
  the *first edit* rewrites it as v2 and gives each v1 track an explicit `"length":32`
  (its old meaning), adding an empty second track (same length) if the pattern had only one. A newly added Groove has
  no `config` until edited; its first edit writes two 16-step tracks of rests at 120 BPM.
  Unknown keys in `config`, tracks or steps are saved back untouched in the document;
  the engine projection omits unrelated extras but forwards the known `keys` and `div`
  fields unchanged (including values an old engine refuses). A newer `version` is shown read-only.
- **What it writes:** `length` 8/16/32/64 (shortening a track trims its saved steps),
  `gate` 0.25/0.5/0.75 (1 is written by omitting `gate`), `cond` from the picker
  (chance 10/25/50/75/90 %, A:B 1:2, 2:2, 1:4, 2:4, 3:4, 4:4, 1:8, first, not first; any
  valid hand-authored chance 1–99 or A:B up to b = 8 is kept), `bpm` 20–300, per-track
  `armed` and `mute`. Rests and ties never carry `key`, `keys`, `velocity` or `cond`.
- **Draft and Apply:** edits are a draft; the engine keeps playing the applied pattern.
  **Apply** is enabled only on a measured, current-generation stop (both tracks report
  step -1) or while audio is not running; it reloads the whole graph, so the Groove (and
  other modules) start stopped, and Play starts from step 1. A refused Apply keeps the
  draft and starts nothing. **Stop & apply** queues the global STOP to the master-cycle
  end and applies once the stop is measured. **Revert** restores the applied pattern.
  Play applies a pending draft first. Transport buttons send momentary rising edges to
  `run`/`stop`/`reset` and `t1_run`/`t1_stop` (`t2_*`); they are not saved.
- **Live view:** the playhead, track positions and the "skipped this pass" dim (a failed
  condition) come only from engine telemetry; on an engine without the playhead
  capability they stay hidden. Chance results are never predicted in the editor.
- **Roll:** Pads/Roll are two projections of the same MIDI-key pattern. Roll
  rows are indexed by MIDI note, including every note of a chord. Clicking an empty
  note cell on a note step adds a voice, up to five notes per step; dragging a note
  moves only that voice. Drag right to tie; double-click, right-click or press
  Backspace on a focused note cell to delete that voice. Under the
  note grid, lollipop lanes edit velocity, gate, Mod 1 and Mod 2. The inspector
  also accepts typed Mod 1/2 percentages. The Roll scrolls within its card,
  rather than widening the web page. Roll note buttons are keyboard-focusable:
  arrow keys move by step or pitch; Enter/Space enters a note, and Backspace
  removes it. Focus a Roll value slider and use arrow keys or Home/End to edit
  its value.
- **Scale and bar tools:** root and Chromatic/Major/Minor/Pentatonic scale selections
  mark the pitch guide and affect subsequent pitch gestures, not saved note data.
  The choice is saved with the patch in `ui.groove["<moduleId>"] = {"root": 0..11,
  "scale": "<name>"}` (one undo step per change); the engine ignores it and the
  module config never holds it.
  Copy snapshots the selected (up to 16-step) bar. Paste and Clear each create a
  single undoable edit; existing unknown step keys are preserved. Each bar of
  16 steps becomes two rows of eight on narrow screens.
- **Keyboard:** focus the Groove first. Space Play/Stop, arrows move the selected
  step or pitch (Shift = octave), A/W/S/E/D/F/T/G/Y/H/U/J/K enter chromatic
  notes at the selected step (hold multiple piano keys to write one chord when
  they are all released; the multi-key cursor advances), Z/X change keyboard octave, hyphen makes a tie,
  Backspace clears a trig, 1/2 select track, Ctrl/Cmd+Z undo (Shift = redo).
- **Looks:** Graphite (default), Oxblood and LED only change the appearance;
  no style choice or scale setting is saved to the module config.
  No live per-step editing during playback.
Example (a 16-step bass, one 50 % trig and one 1:4 trig with a short tie):
`{"version":2,"bpm":120,"tracks":[{"length":16,"steps":[{"kind":"note","key":36,"velocity":0.9},`
`{"kind":"tie","gate":0.5},{"kind":"rest"},{"kind":"note","key":43,"velocity":0.7,"cond":{"type":"chance","p":50}},`
`{"kind":"rest"},{"kind":"rest"},{"kind":"rest"},{"kind":"note","key":48,"velocity":0.8,"cond":{"type":"ab","a":1,"b":4}}]}]}`.
Hardware listening and Pi display checks of the editor are not claimed.

## Groove chord steps and per-track speed in Studio (G4b/G5b, #527)

**Available with native #526.** The stored format, limits, master-cycle rule and a
Groove → Notes→CV wiring are in "Groove native chords and per-track speed" above;
Studio writes exactly that format: `keys` only for 2–5 distinct notes (root first,
the rest ascending), no `keys` for a single note, and `div` 2/4/8 with 1× omitted.
No chord-quality field is stored; names are derived from the notes.

- **Notes Single/Chord** in the inspector. Choosing Chord on one note builds the
  scale chord (or a major triad on Chromatic); the picker lists the scale's triad and
  seventh first, then triads, sevenths and extended chords, greying types that leave
  the scale. ◁ ▷ invert. The Note field is labelled Root on a chord step.
- **Moving a chord:** drag, wheel or ↑↓. A chord equal to the scale stack on its root
  moves within the key (Am → B° → C in A minor); any other chord moves as a block.
  Shift moves by octaves.
- **Pads** show the chord name (slash bass dropped) and a small pitch ladder.
- **Roll:** click an empty cell in a note's column to add a note (up to 5); drag one
  note on its own; double-click, right-click or Backspace removes one note, and the
  last note removes the step's note. All notes share the step's start, gate, ties,
  velocity, mods and condition.
- **Held keys:** hold several piano keys on the computer keyboard; the chord is
  written to the selected step when all are released, then the selection advances.
  Leaving the window mid-chord drops it without writing.
- **Speed `1× ½ ¼ ⅛`** next to Steps, per track; the track tab shows ½×/¼×/⅛×, and the
  loop/position display uses `length × div`. Changing Steps keeps the speed.
- The scale helper stays UI-only (`ui.groove`), as in G2b.

**Four bars in sixteen pads:** Steps **16**, Speed **¼** on T1. Each pad is one beat,
so pads 1–16 span four 4/4 bars. Chords on pads 1, 5, 9 and 13 (C, F, G, C), each
followed by three ties, hold one chord per bar.

## CHAOS sound presets (#489; available after Studio PR merges)

The `essentials.chaos_lite` card's **Presets** dropdown supplies eight
repeatable starting sounds. The first four are from its native README:
**Warm fifth** (smooth pair/fifth), **Bent wire** (delay bending), **Broken
bell** (ring-mod strike), and **Slow weather** (slow body motion). The four
Studio originals are **Basalt drone** (dark sustained comb), **Glass pluck**
(bright short resonant note), **Iron rain** (metallic high partials), and
**Tide choir** (slow stereo tonal movement).

A choice sets **all** descriptor parameters to its values or their defaults,
not merely the named subset, via the existing engine parameter path. Undo
restores the previous parameter state in one step, and save/reload retains
those numeric values without writing preset names or changing cables,
module IDs, or unknown fields. A changed knob shows **Custom**. These are
sound-design candidates, not separately approved/audio-auditioned patches:
verify actual sound against the offline render/WAV evidence before claiming
a preset's audio acceptance, and never infer DSP playback from FakeEngine
control values alone.

## CHAOS atmospheric lab (merged in #531)

Three original scenes use the current `essentials.chaos_lite` v1:
`chaos-01-ember-veil-pad` (keyboard pad, clocked smooth random),
`chaos-02-wireglass-lead` (ring/AM lead with envelope-driven coupling),
and `chaos-03-orbiting-iron-fx` (autoplay curved metallic pulses).
`basics-06-chaos-keys` and `scene-03-black-ice-choir` were also revised.

**Critical CHAOS gate rule:** `essentials.chaos_lite.gate` is an immediate
audio multiplier, not an ADSR generator. To get keyboard release, wire
`host.keyboard.gate` to `essentials.adsr.gate`, then
`adsr.envelope` to the two stereo `essentials.vca.gain_cv` ports.
Leave CHAOS gate **unpatched (default 1)**; if the keyboard gate goes
into CHAOS, a zero at note-off defeats the ADSR release. `fall` works with
the gate unpatched: each new note (a pitch-input step of at least half a
semitone) restarts the drop, the drop is capped at 4 octaves, and turning
`fall` back to 0 returns the pitch at 16 oct/s. Repeating the same note
with an unpatched gate does not restart it; use the gate or external CV
for that. Each patch description names useful performance
parameters; no new CHAOS DSP/control is assumed.

Four native CHAOS LFO waveforms **merged in #533**. The original sine
shape remains the default; triangle, sample-and-hold and smooth random
are additive. The #555 public patch candidates use shapes 2 and 3 without
new modules or port changes. The compatibility/test plan is in
`docs/tasks/done/CHAOS_LFO_SHAPES_532.md`. Eight module presets are available
from merged #522; patch JSON stores parameter values rather than preset
names. Real device listening remains owner-only.

## CHAOS internal LFO waveforms (merged #533)

`essentials.chaos_lite` appends **`lfo_shape`** at parameter slot 26:
0=Sine (default, fully compatible with older patches), 1=Triangle,
2=Sample & hold, 3=Smooth random. S&H and smooth random use their
own per-voice seeded random stream; the existing drift/jitter and
roughness RNG sequence is unaffected. Each cycle picks a new held
value or interpolation target. A 10 ms switch ramp is for shape
changes, not a new long-cycle envelope. No new input/output port,
no second LFO, and no sample looper. `lfo_rate` (0.02–12 Hz),
`lfo_depth` (0–1), `lfo_self` (0–1), and target (A pitch,
body tuning or cutoff) remain unchanged. Studio's eight CHAOS
module presets resolve the new selector to default 0 unless
explicitly specified.

Backward-compatible wiring: keyboard pitch → CHAOS.pitch; keyboard gate
→ ADSR.gate → VCA.gain_cv; CHAOS left/right → one VCA each → outputs
0/1. Leave CHAOS gate unpatched for actual ADSR release. A Lab 1 pad
can replace its external smooth-random CV with internal shape 3
targeting body tuning **only if its other modulation routes are
preserved separately**; the internal LFO has one target, so it is
not a patch-wide modulation matrix. Lab 3's percussive envelope
remains external. **Downgrade warning:** `lfo_shape=0` retains the earlier
sine algorithm, but this build saves internal CHAOS state as **version 2**.
An older CHAOS binary accepts only state version 1 and returns
`WS2_UNSUPPORTED` for version 2. Do not promise that a newer saved
session can be opened with an older binary merely by selecting Sine.
Preserve a backup before downgrading; test the actual host's response
to unsupported module state and, if necessary, reconstruct from
parameter values in a matching older build.

The native state reader supports version-1 imports. When importing version-2
state across sample rates, the 10 ms live-shape fade counter is bounded
to the receiving sample rate; an old build cannot perform this conversion.

Test native WAV, real WASM catalogue, old patch/state migration
and CPU before calling this feature released. The 27th parameter
must appear in generated catalogue and grouped panel. Device/Pi
listening remains an owner step.


## Mixing set (A260, proposal 0038; DSP lands in MIX-1 to MIX-9)

Nine stereo mixing modules, all with `left`/`right` buses (an unpatched `right` input reads `left`, so a mono source gives dual mono). Their IDs, ports and parameters are fixed; until each module's MIX task merges, the module passes its input straight through and its CV and gate outputs read 0.

EQ (Filter) is a three-band equaliser: a low shelf, a peaking mid band with adjustable Q, and a high shelf, then an output gain. A band whose gain is exactly 0 dB is bypassed, so the default settings pass the signal through unchanged. Patch a stereo pair into `left` and `right`, or only `left` for dual mono.

Compressor (Dynamics) is a feed-forward stereo compressor with a soft knee. Both channels share one gain, so the stereo image holds. Patch a signal into `sidechain` to make another source trigger the compression. The `gain_reduction` output is a CV from 0 to 1 for 0 to 24 dB of reduction; patch it into Monitor or into another module.

Limiter (Dynamics) is a look-ahead peak limiter that guarantees no output sample goes above the ceiling. Raise `input_gain` to push the signal into it. Look-ahead is 1 ms, so the output is delayed by about 1 ms and the engine does not compensate for that. `gain_reduction` is a CV output, 0 to 1 for 0 to 24 dB. The card meters the input after Input Gain, the reduction and the output.

VCA (`essentials.vca`) takes two modulators: `gain_cv` (CV 1) and `cv2`, scaled by `cv2_amount` (0 to 1). `combine` 0 adds them, 1 multiplies them; the result is never below 0 and Gain multiplies it. An envelope with a tremolo wants Multiply; two slow LFOs want Add with depths that stay within 0 to 1. With `cv2` unpatched the VCA is `audio * gain_cv * gain` as before.

The VCA's `mode` makes it a vactrol low-pass gate (Buchla 292 model): 0 VCA (default), 1 Vactrol (level only, with the vactrol's lag), 2 Combo (level and brightness), 3 Low-pass (brightness). The level from the CVs and Gain lights the vactrol; `decay` (0.06 to 1.5 s) sets how slowly it lets go. Each rising edge at `strike` lights it for 5 ms, so Gain 0 plus a trigger into `strike` gives plucks. Quad VCA's LPG mode uses the same gate in Combo.

Gate (Dynamics) is a noise gate and downward expander. It opens at `threshold` and closes 6 dB lower, with attack, hold and release; `range` sets how far it turns the signal down when closed (80 dB is a full gate, small values give an expander). Patch `sidechain` to key it from another source. The `gate` output is 1 while it is open and can trigger other modules.

Saturator (Effects) adds harmonics with a 2x oversampled waveshaper. `shape` picks Soft (tanh), Hard (clip) or Warm (asymmetric, with a DC blocker); `drive` sets how hard it is pushed, `tone` tilts the brightness around 1 kHz after the shaper, and `mix` blends in the dry signal.

Stereo Tool (Utility) handles the stereo picture: gain, balance, width (0 is mono, 1 unchanged, 2 doubles the side signal), a mono switch and a polarity invert for each channel. At default settings the signal passes through unchanged.

Envelope Follower (Dynamics) turns the loudness of an audio signal into a control voltage. `envelope` follows the amplitude (Peak or RMS, with its own attack and release) and `gate` goes high while the envelope is above `threshold`. Use it to make a drum loop duck a pad or open a filter.

Mix Filter (Filter) is a high-pass and a low-pass in series for cleaning up a track: cut rumble below `hp_freq` and hiss above `lp_freq`, at 12 or 24 dB per octave. With the high-pass at 20 Hz and the low-pass at 20 kHz both are bypassed, so the defaults pass the signal through unchanged.

Transient Shaper (Dynamics) reshapes the attack and sustain of a sound without a threshold. Raise `attack` to make drums snappier, lower `sustain` to dry out a ringing tail. Each control spans plus or minus 12 dB, and at 0 and 0 the signal passes through unchanged.


## Logic set (A274, proposal 0039; DSP lands in LOGIC-1 to LOGIC-6)

Six small Logic and Math modules (category Logic & Math, except A/B Switch under Utility and Sample & Hold under Random). Their IDs, ports and parameters are fixed; until each module's LOGIC task merges, every output reads 0. All inputs and outputs are polyphonic: each voice is processed on its own. An unpatched input reads 0.

Compare (`essentials.compare`) has CV inputs `a` and `b` and gate outputs `greater` and `less`. `threshold` (-1 to 1) offsets the comparison and `hysteresis` (0 to 0.5) widens the dead band so a noisy signal does not chatter. Patch an LFO into `a` and a fixed level into `b` to turn the LFO into a pulse.

Logic (`essentials.logic`) reads gates `a` and `b` (high above `threshold`, 0.1 to 0.9) and gives `and`, `or`, `xor` and `not_a` gates. Patch two clock dividers into it for a rhythm that only fires when both agree.

Min/Max (`essentials.min_max`) gives the smaller (`min`) and larger (`max`) of two CVs. Use `min` to cap one control by another.

Arithmetic (`essentials.arithmetic`) gives `sum`, `difference` (A - B) and `product` of two CVs. The product is a ring-style multiply, or a way to scale one control with another.

Sample & Hold (`essentials.sample_hold`) copies `in` on a rising edge of `trigger`. Mode `Sample` holds the value until the next trigger; mode `Track` follows `in` while the trigger is high. Patch noise into `in` and a clock into `trigger` for stepped random voltages.

A/B Switch (`essentials.ab_switch`) passes `a` or `b` to `out`. Mode `Gate` picks B while `select` is high; mode `Toggle` swaps on each rising edge of `select`. `fade` (0 to 50 ms) crossfades the change so it does not click.

## Multi Out (workshop, local only)

Multi Out (`essentials.multi_output`, category Output) has 16 audio inputs `in1`...`in16` and 16 outputs `out1`...`out16` (Ch 1 to Ch 16). Each `outN` passes `inN` through unchanged, voice by voice, like Output; an unpatched input is silence. It has no parameters and opens no device. Route each channel you want to hear with a patch `outputs` entry `{"module": <id>, "port": "outN", "bus_channel": N}`. Live output and render cases are 2 channels today, so only bus 0 and 1 are audible; see `modules/multi_output/demos/`.

## Texture Cloud (workshop, local only)

Texture Cloud (`ports.texture_cloud`, category Effects) is a stereo granular effect. Patch audio into `left` (and `right`; unpatched `right` reads `left`) and take `left`/`right` out. `mode` picks Granular (0), Stretch (1), Looping delay (2), Spectral (3) or Shimmer (4). `position`, `size`, `pitch` (semitones), `density` and `texture` shape the grains; `mix`, `spread`, `feedback` and `reverb` shape the output. `freeze` (parameter or gate input) holds the buffer; a rising edge on `trigger` fires a grain or restarts the window. `quality` (not modulatable) trades fidelity for buffer length: Stereo hi-fi, Mono hi-fi, Stereo lo-fi, Mono lo-fi. Shimmer is a pitch-shifting reverb: `position` is a pre-delay up to 256 ms, `size` the room, `pitch` the shimmer interval (try +12 or -12), `density` the decay, `texture` the damping, `spread` the diffusion, `feedback` and `reverb` the modulation rate and depth; `freeze` holds the tail, and `trigger` and `quality` do nothing there. A mode or quality change gives 1 ms of silence. Latency is about 4 ms at 44.1 to 96 kHz. See `modules/texture_cloud/demos/`.

## Random Sampler (workshop, local only)

Random Sampler (`ports.random_sampler`, category Random / control) makes random gates and voltages. With nothing patched it runs on its own clock (`rate`, 0 st = 2 Hz; `t_range` x0.25/x1/x4); patch a gate into `t_clock` to follow it (`rate` then multiplies or divides it). `t1` and `t3` are random gates picked by `t_model` and `t_bias`, `t2` is the clock; `t_jitter` loosens the timing. `x1`..`x3` are random pitches (1.0 per octave): `x_spread` and `x_bias` shape the distribution, `x_steps` above 0.5 quantises to `x_scale`, below 0.5 slews; `x_range` picks +2 V, +5 V or +-5 V. `y` is a slower random CV (+-1) clocked by `t2` divided by `y_divider`. Déjà vu: turn `t_deja_vu` and/or `x_deja_vu` on and set `deja_vu` to 0.5 to loop the last `length` steps; lower is new randomness, higher jumps around the loop, and Locked loops regardless. `xy_clock` clocks X and Y from outside, `reset` restarts the loop, and `external` makes X sample `x_ext` instead. A typical patch: `x1` -> VCO pitch, `t1` -> ADSR gate. See `modules/random_sampler/demos/`.

## Modal Resonator (workshop, local only)

Modal Resonator (`ports.modal_resonator`, category Instrument) is a resonator with its own 1-, 2- or 4-voice polyphony (`polyphony` 0, 1, 2; not modulatable). `model` picks Modal (0), Sympathetic strings (1), String (2), FM voice (3), Quantized strings (4), String and reverb (5) or Chord synth (6). Each strum starts the next voice. With `strum` patched, its rising edges strum; with only `pitch` patched, a pitch move of more than 0.4 semitone strums; with only `in` patched, input transients strum; with nothing patched it stays silent. With `in` unpatched an internal exciter plays on each strum; otherwise `in` excites the active voice. `pitch` is 1.0/octave with 0 = C4 at the default `frequency` 30 (the coarse tuning, 0 to 60 semitones), and is limited to about -2.4..+2.8 octaves. `structure`, `brightness`, `damping` and `position` (0 to 1) shape the resonance; `fm` times `fm_amount` (-1 to 1) bends the pitch up to 48 semitones. Outputs `left` (Odd) and `right` (Even) split odd and even voices (with 1 voice: two pickups). A usable wiring: Notes to CV (`voices` 1) `pitch` and `gate` into `pitch` and `strum`, model 1. Latency is 0.5 ms at 48 kHz. See `modules/modal_resonator/demos/`.

## Modal Voice (workshop, local only)

Modal Voice (`ports.modal_voice`, category Instrument) is a polyphonic physical-modelling voice, up to 8 voices. Patch Notes to CV `pitch` and `gate` into it (0 V = middle C) and take `left`/`right` out as a stereo pair. Three exciters can be mixed: `bow` (sustained, with `bow_timbre`), `blow` (breath noise with `flow` and `blow_timbre`; above about 2/3 a reed/flute tube joins in) and `strike` (`mallet` picks samples, mallet, plectrum or particles; `strike_timbre` brightens it). `envelope` shapes the exciter: low is a short hit, high a sustained swell. `model` picks the resonator: Modal (0), String (1) or Strings (2, a five-string chord). `geometry` stretches the partials (Modal: plate to bell) or sets the chord (Strings), `brightness` and `damping` set tone and decay, `position` combs the partials, `space` the stereo width (no reverb; add Reverb after it). `strength` (parameter plus CV input) is the accent. `vibrato_depth` (cents), `vibrato_rate` and `vibrato_delay` add a vibrato that fades in after each gate; `bow_pressure` sets the bow friction curve (0.5 is the original; lower pressure bows louder, higher pressure quieter). The `blow` and `strike` audio inputs excite every voice. Latency is about 2 ms at 48 kHz. See `modules/modal_voice/demos/`.

## Shape LFO (workshop, local only)

Shape LFO (`essentials.shape_lfo`, category Motion) is a mono LFO with seven `shape`s: Sine, Triangle, Ramp up, Ramp down, Square, Random steps and Smooth random. With `sync` on Sync (the default) the cycle length is `division`, shown as musical values from `16` bars down to `1/64` (`1/4.` dotted, `1/8T` triplet; the default `1` is one bar), locked to the bar grid of the transport or of a `clock` cable (`clock_ppq` edges per beat). With `sync` on Hz the cycle runs at `rate` (0.01 to 40 Hz). `slow` makes either cycle 2^`slow` times longer (0 off, up to 5 = 32 times), for modulation over minutes: `rate` 0.18 with `slow` 5 is three minutes a cycle. `depth`, `offset` and `phase` (0 to 360°) shape the output `out`, which stays within -1..1; `phase` (out) is the cycle position 0..1 and `step` fires a 1 ms pulse at each cycle start. `skew` moves the Triangle's peak and sets the Square's high fraction.

The random shapes play a pattern of `steps` (1 to 16) values per cycle and fire `step` on every step. `change` (0 to 1) is the chance a step gets a new value each time the playhead enters it: 0 loops the same pattern forever, 0.3 lets it drift. `levels` snaps the values to 2..16 even levels (`Off` is continuous), which makes stepped melodies through a Quantizer. A fixed `seed` (1 to 65535) gives the same pattern on every run; Studio's dice button picks a new one. The `reset` input restarts the cycle and the pattern. Try `modules/shape_lfo/demos/steps-to-filter.json` (Random steps, 8 steps, Levels 8, 1 bar into a VCO pitch) and `sync-sine.json` (a 1/4 sine on a VCA).

Random (`essentials.random`) now labels its `division` the same way (`4 bars` ... `1/4` ... `1/32T`); its indices and patches are unchanged.

## Sound Field (workshop, local only)

Sound Field (`essentials.sound_field`, category Synth Voice) is a playable surface of built-in nature recordings and one live tile. It sounds by itself: patch `left` and `right` to an Output. Seven tiles lie on a field (x and y 0 to 1, left to right and top to bottom; a tile is 0.30 wide and 0.26 high, placed by its centre `t1_x`/`t1_y` to `t7_x`/`t7_y`). `t1_source` to `t7_source` choose what a tile holds: 0 Empty, 1 Live input, 2 and up the recordings. Four clouds of grains (`c1_` to `c4_`) play whatever lies under them: `x`, `y` and `reach` (0.005 to 0.5 field widths) place them, left to right across a tile being the time in the recording; `size` is the grain length (0.03 to 6 s), `density` how many grains sound at once (0.25 to 12; under 1 leaves gaps, good for single bird calls), `pitch` -24 to 24 semitones, `spread` the stereo width, `level` 0 to 1 (clouds 3 and 4 start at 0). `drift` and `drift_rate` let the clouds wander by themselves, `scatter` loosens timing and size, `reverse` is the chance that a grain plays backwards, `tone` darkens (-1) or thins (+1), `space` adds a small reverb, `level` is in dB. Long, dense grains (`size` over 1 s, `density` 4 or more) give a smooth bed; short `size` with a small `reach` freezes one moment into a tone. Modulate `c1_x` slowly to travel through a recording. For the live tile patch a signal into `live_left` (and `live_right`): it records the last 12 s all the time, or only while `record` is high if that is patched. `play` is 0 Off, 1 Tiles (clouds are silent where no tile holds a sound) or 2 Always (such clouds play the nearest tile, and the sound starts at once); write 2 for a drone, because an omitted `play` means 1. `level_cv` (0 to 1) fades the whole output. See `modules/sound_field/demos/`.

## Spectral Blur (workshop, local only)

Spectral Blur (`fx.spectral_blur`, category Effect) sweeps a patch between its separate parts and one slowly evolving wash. Patch audio into `left` (and `right`; one patched side feeds both) and take `left`/`right` out. `blur` is the whole idea: 0 is the untouched input, 1 only the wash, and the level holds in between, so modulate it with a slow `essentials.lfo` (parameter 0, LFO depth 0.5 and offset 0.5, amount 1) or an envelope. `time` (1 to 60 s) is how long the wash remembers, `spread` smears across pitch, `tone` (-1 to 1) tilts it dark or bright, `width` goes from mono (0) to fully decorrelated (1). A high `freeze` gate, or the `freeze` switch, holds the wash while new notes still pass in the direct sound. `mix` blends the untouched input back. The direct sound has no latency; a new note swells into the wash over about half a second.

## Glue (workshop, local only)

Glue (`essentials.glue`, category Dynamics) is a stereo bus compressor in the style of a VCA console bus compressor, with a second voice for slammed, pumping drums. Patch a stereo bus into `left`/`right` (the detector follows the louder side, so both sides get the same gain); patch `sidechain` to key it from another signal. `threshold` is -40 to 0 dB. `ratio`, `attack` and `release` are stepped like the hardware: ratio `1:1`, `1.5:1`, `2:1`, `4:1`, `10:1`, `20:1`; attack `0.1` to `30 ms`; release `0.1`, `0.3`, `0.6`, `1.2 s` or `Auto`, which releases fast after short peaks and slowly after sustained compression. `voice` picks `Glue` (soft knee, part feedback, gentle) or `Slam` (hard knee, faster Auto, harder drive). `sc_hpf` (20 to 500 Hz) keeps the kick from pumping the bus; `range` (1 to 40 dB) caps how deep it can compress; `colour` adds level-dependent harmonic drive that grows with gain reduction; `makeup` is -12 to +24 dB and `mix` blends in the dry signal for parallel compression. The card shows the gain reduction as a bar, and `gain_reduction` puts it out as CV (0 to 1 = 0 to 24 dB). Presets: Mix bus glue, Drum bus punch, Psych drum squash, Parallel smash and Warm drive. See `modules/glue/demos/` (a clock-driven kick and hats into Drum bus punch and into Psych drum squash).

## Ember (workshop, local only)

Ember (`essentials.ember`, category Effect) is a stereo character box for buses and drums. Patch audio into `left` (and `right`; an unpatched `right` reads `left`). `circuit` picks Clean, Tape, Iron, Tube, Diode, Clip, Fuzz or Fold, roughly from clean boost to wrecked; `drive` (0 to 40 dB) pushes it and `character` is each circuit's own control (Tube bias, Tape speed, Diode tone, Fuzz starve, Fold toward octave-up). `emphasis` tilts the highs (+) or lows (-) into the circuit and back out, so the distortion moves to that band. After the circuit come a resonant filter (`filter_type` Off, Low-pass, Band-pass, High-pass, Notch, Peak; `cutoff`, `resonance`) and `low`/`high` shelves voiced per circuit. The envelope follower (`env_attack`, `env_release`) adds `env_drive` dB of drive and moves the cutoff by `env_filter` octaves with the playing; it is also on the `env` output. `auto_gain` keeps the loudness steady while you turn drive; `width`, `output` and `mix` finish it. Latency is 37 frames. Start from a preset (Warm bus, Tape crisp, Tube drums, Fuzz wreck, Filtered grit, ...); see `modules/ember/demos/`.

## Channel Mixer (workshop, local only)

Channel Mixer (`essentials.channel_mixer`, category Mixing) joins up to eight mono or stereo sources into one stereo output and replaces chains of `essentials.mixer`, `essentials.vca` and pan modules at the end of a patch. Patch a mono source into `inN_l` alone (it plays on both sides, placed by `panN`) or a stereo source into `inN_l` and `inN_r` (one level for both sides; `panN` turns down the far side). `levelN` and `master` are -60 (silence) to 6 dB on a fader taper. To fade, patch an envelope, a macro or a 0..1 LFO into `levelN_cv`, where 0 is silent and 1 is the fader's level, or modulate `levelN` itself (start it at -60 and give a macro about 0.8 to bring the channel in). `panN` (-1 to 1) is modulatable; amount 0.5 of a bipolar LFO covers the whole width. `channels` (4 to 8) is how many strips the card shows; a patched channel always plays. The output is mixed down, so mix oscillators that still need a per-note filter with `essentials.mixer` instead.

## Ensemble (workshop, local only)

Ensemble (`essentials.ensemble`, category Effect) is a stereo chorus and string ensemble for pads, keys and plucks. Patch audio into `left` (an unpatched `right` reads `left`, so a mono voice comes out stereo) and take both outputs; sum a poly voice first or patch it straight in, the input sums. `mode` picks Chorus I, Chorus II, Chorus I+II, Strings or Orchestra. `depth` (0.5 is the classic sway, 1 is about seven times that) and `speed` (a multiplier) set the motion; `shimmer` adds the fast string-machine vibrato and `drift` a random wander. `size` spreads the lines in time, `warmth` darkens and saturates them, and `bloom` feeds them into each other (a flange at small sizes, a cloud at large ones). `width` never changes the mono sum, and the lowest notes (below 110-220 Hz, by mode) pass unchanged at any `mix`. Usable wiring: two detuned `essentials.chaos_lite` saws -> `essentials.mix_filter` -> `essentials.vca` (gain from `essentials.adsr`) -> Ensemble `left`, then `left`/`right` to `fx.reverb`. Presets: Classic one, Classic two, Spinning, String machine, Wide orchestra, Slow tide, Dark choir, Dissolve, Seasick, Silver flange. See `modules/ensemble/demos/`.

## Lush Reverb (workshop, local only)

Lush Reverb (`essentials.lush_reverb`, category Effect) is a huge, slowly moving stereo reverb for ambient patches, a port of CloudSeed (MIT, credits in its README). Patch audio into `left` (and `right`; an unpatched `right` reads `left`) and take both outputs. `space` picks Plate, Mirror, Fields, Plane, Drift or Hall; it is stepped and not modulatable. `size` (20 to 1000 ms) and `decay` (0.1 to 300 s) set the room and the tail. `smear` (-1 to 1) blurs attacks when positive and leaves separate echoes when negative; 0 is the space as designed. `bloom` (0 to 1) makes the sound swell in over up to 3 s. `motion` (0 to 4) and `rate` (0.1 to 4) scale the drift. `low_cut`/`high_cut` filter the input, `low_damp`/`high_damp`/`damp_freq` darken or thin the tail on every pass. `freeze` (0/1, modulatable: patch a gate) holds the tail without loss while new notes stay dry. `mix` is equal power and 1 is wet only. For a pluck that turns into a cloud: a short envelope on a voice, then `space` 1, `size` 420, `decay` 22, `smear` 0.8, `bloom` 0.6, `mix` 0.8. Demos: `modules/lush_reverb/demos/`.

## Tape (workshop, local only)

Tape (`essentials.tape`, category Effect) records what comes in, plays it straight back, and now and then is pulled back and has to catch up. Patch audio into `left` (and `right`; an unpatched `right` reads `left`). `often` (0 to 60 a minute) is how often it happens and `pull` (0.03 to 4 s) how much; `motion` goes from dragging through stopping to rewinding, `weight` makes the reels heavier, `catch_up` sets how eagerly it returns. `react` up waits for new notes, down waits for phrases to end. `snag` is the chance of a stutter instead and `vary` the unevenness of it all. `tuning` `Free`, `Octaves` or `Fifths` keeps the steady speeds in tune. A gate into `pull` (or `hold` on) pulls for as long as it lasts, and a `clock` cable makes automatic pulls start on its edges. `drive`, `age`, `wear`, `wow` and `flutter` are the tape; `time`, `repeats`, `smear` and `echo` are an echo recorded on the same tape, so it bends and wears with it. The `pulled` gate and `speed` CV (0 at normal speed, -1 stopped) let other modules follow. Keep `mix` at 1 unless you want it to comb against the dry sound. Start from a preset (Lazy reels, Rewind the phrase, Falling apart, ...); see `modules/tape/demos/`.

## Multi Filter (workshop, local only)

Multi Filter (`essentials.multi_filter`, category Filter) is a low-pass, band-pass or high-pass filter that works per voice. Patch audio into `left`; an unpatched `right` reads `left`, and a mono voice can take `left` out alone. With both sides patched it is a stereo filter under one set of controls. `mode` is 0 Low, 1 Band, 2 High and `slope` 0 for 12 dB or 1 for 24 dB per octave. `cutoff` (20 to 20000 Hz, log, about 10 octaves, so a modulation amount of 0.1 is one octave) takes envelopes, LFOs and audio-rate modulation; `resonance` 0 is flat and 1 rings at Q 25 without self-oscillating. `drive` saturates before the filter and is exactly off at 0. `pitch` (1 per octave, 0 = C4) moves the cutoff by `track`. `spread` (octaves between left and right) and `drift` (slow random wander per voice and side) turn a mono input into stereo, so take both outputs then. Usable wiring: `essentials.vco` `audio` -> `left`, the same pitch cable -> `pitch`, `essentials.adsr` `envelope` -> `cutoff` (amount 0.3), `left` -> `essentials.vca`. As a low cut after effects: `mode` 2, `cutoff` 150, `slope` 0, `resonance` 0, `drive` 0.

## Wavefolder (workshop, local only)

Wavefolder (`essentials.wavefolder`, category Effect) folds a voice back on itself for bright, moving west-coast timbres; it works per voice. Patch a sine or triangle voice into `in` (`essentials.vco` `audio` is a sine) and optionally a second source into `in_b`, summed at `b_level`. `mode` is 0 West (five folding cells after the classic timbre circuit, bright), 1 Serge (diode stages, round), 2 Lockhart (transistor stages, soft and warm), 3 Triangle (plain straight folds) or 4 Sine (smoothest). `fold` (0 to 1) is input gain 1x to 12x: at 0 a full-scale input just reaches the first fold, at 1 it folds four to six times a side. `symmetry` (-1 to 1) shifts the folds so one side folds first (even harmonics; near the ends an octave-up, rectified sound). `blend` mixes in the clean input in phase; `output` is -24 to +12 dB and the level stays about the same at any `fold`. Modulate `fold` with an envelope (amount 0.3 to 0.5) for a plucked brightness, or with an audio-rate oscillator for a complex-oscillator timbre; `fold` and `symmetry` follow cables sample by sample. Latency is 37 frames. Usable wiring: `essentials.vco` `audio` -> `essentials.vca` `audio` (with `essentials.adsr` `envelope` -> `gain_cv`) -> `in`, the same `envelope` -> `fold` (amount 0.4), `out` -> output. Presets: West coast, Serge bite, Lockhart soft, Triangle folds, Sine glass, Octave lean, Parallel warmth.
## FM Voice (workshop, local only)

FM Voice (`essentials.fm_voice`, category Synth Voice) is a polyphonic six-operator FM voice with 32 original DX7-style patches (Keys, Bells, Pads, Strings, Brass, Organ, Bass, Plucked, Lead, Texture) and its own envelopes, so it needs no ADSR or VCA. Patch `pitch`, `gate` and `velocity` from Notes to CV or MIDI to CV (one voice per channel) and take `out`. `patch` picks the voice from a named menu (stepped, not modulatable; takes effect at the next note). Every other control is an offset that leaves the patch as written at its default: `brightness` (-1 to 1, modulator levels, about ±18 dB; the `brightness_cv` input adds to it), `attack`, `decay`, `release` (-1 to 1, up to 8 times faster or slower; above 0 attack and release also get a minimum time of up to 3 s and 6 s), `detune` (0 to 1, operator spread up to about 14 cents), `feedback` (-1 to 1, ±4 steps), `velocity` (0 to 2x sensitivity; an unpatched `velocity` plays at 0.8), `vibrato` (0 to 1; the `mod` input adds to it), `transpose` (±24 st, stepped) and `level` (-24 to +12 dB). `trigger` restarts a held note, or plays a 0.2 s note when no gate is held. A usable wiring: MIDI to CV pitch/gate/velocity → FM Voice (Glass Pad, Release 0.4, Detune 0.4) → Ensemble → Lush Reverb → Output.

## Acid Voice (workshop, local only)

Acid Voice (`essentials.acid_voice`, category Synth Voice) is a monophonic acid bassline voice (per channel, up to 16) built on Open303's DSP core (Robin Schmidt, MIT): a saw/square oscillator into a resonant four-pole filter that a decay envelope sweeps, with its own amplitude envelope, so it needs no ADSR or VCA. It has no sequencer: `pitch` (1 per octave, 0 = C4) and `gate` play it, and the notes' accent and slide arrive as CV. A note is accented when `accent` is above 0.5 or `velocity` is at least about 0.79 (100/127), which makes it louder, wetter and shorter in the filter; accent is read once, at the note's start. `slide` is a flag. Slide Mode `Auto` (0) reads it the way the original sequencer did: if `slide` is patched, the flag on one note makes the next note glide in from it (the gate may drop for up to 30 ms between them); if `slide` is not patched, a note that starts while the gate is held (an overlapping key) glides. `Legato` (1) ignores `slide` and only glides overlapping notes. `Marks this note` (2) glides into the note that carries the flag. Without a glide, a new pitch under a held gate restarts the note. `trigger` starts a note again, or plays a 0.2 s note when no gate is held. Controls: `waveform` (0 saw to 1 square), `cutoff` (200 to 12000 Hz, log), `resonance`, `env_mod`, `accent` (0 to 100 %), `decay` and `accent_decay` (30 to 3000 ms, log), `slide_time` (5 to 500 ms), `level` (-24 to +12 dB, default -6 because Open303 peaks at 1.1 plain and 2.6 accented at 0 dB), `tune` (+-100 ct), `transpose` (+-24 st, stepped), `attack`, `accent_attack`, `amp_decay`, `fb_highpass` (the high-pass in the filter's feedback, lower is more bass under the resonance). Usable wiring: Groove `t1_pitch` -> `pitch`, `t1_gate` -> `gate` (gate length shorter than a full step), Mod 1 (sample and hold, 0..1) -> `accent`, Mod 2 -> `slide`; or MIDI to CV pitch/gate/velocity -> Acid Voice -> Output (hit a key hard for accent, overlap two keys to slide). Not listened to by a person yet.

## Drum Machine (workshop, local only)

Drum Machine (`essentials.drum_machine`, category Sequencer) is eight synthesized drum tracks (Kick, Snare, Clap, Closed Hat, Open Hat, Cymbal, and two Model tracks that pick Tom, Conga, Rim, Cowbell, Clave, FM or Metal) with a built-in step sequencer, so the common case needs no cables: take `mix_l`/`mix_r` to the output. The pattern lives in the `pattern` data slot (per track `length_<t>` 1..64, `speed_<t>` 1/8, 1/16, 1/32 or 1/16T, and `steps_<t>` rows with `on`, `accent`, `probability`, `ratchet`, `condition`, `nudge` and up to eight per-step parameter locks); an empty pattern is silent. Unpatched `clock` follows the transport (else 120 BPM); a patched `clock` counts `clock_ppq` edges per beat and `reset` restarts at step 0. Each track has its own mono output (after Level and Drive, before Pan); `mix_l`/`mix_r` carry every track whose own output has no cable (per-track `mix`: Auto, On, Off), `full_l`/`full_r` every unmuted track. `trigs` out (poly 8, channel n = track n, 1 ms pulses) and `accents` out (poly 8, 1 after an accented hit) can play other modules; a patched `trigs` in channel replaces that track's sequencer. Per track: `level`, `pan`, `drive`, `random` (per-hit level variation), `swing` (50-75 % on odd steps), `mute`, `mix`, and a beat-locked triangle LFO (`lfo_rate` 1/16 to 16 bars, `lfo_depth` -1..1, `lfo_dest` Level, Pan, Tune, Decay, Tone or Drive). Sound controls: `tune` (semitones), `decay` (seconds), `tone`, plus `attack`/`sweep` (Kick), `snappy` (Snare), `model`/`sweep` (Model tracks). Usable wiring: Drum Machine `mix_l`/`mix_r` → Output; `kick` → Saturator → Output (the kick then leaves Mix by itself); `trigs` → Poly Split channel 7 → Acid Voice `trigger` to play a bass from the Model 2 row.

## Sequencer (`essentials.sequencer`, workshop)
Four tracks of 1-64 steps, each with its own speed (`1/32`..`1/2`, `1/16T`, `1/8T`). Full reference:
`modules/sequencer/README.md`.
- **Ports.** In: `clock` (gate; patched = drives the steps at `clock_ppq` pulses per beat, default 4), `reset`
  (trigger: step 1 now), `run` (gate; patched = runs only while high), `pattern_in` (message events from a
  pattern generator). Out per track N: `tN_pitch` (V/oct, C4 = 0 V), `tN_gate`, `tN_velocity` (0-1), all poly
  with one channel per chord voice, and `tN_mod1`, `tN_mod2` (0-1, one channel).
- **Unpatched clock** follows the host transport: Stop in Studio stops the sequencer; all tracks stay in
  phase with the host bars.
- **Parameters.** `run` (immediate), `reset` (button), `swing` 50-75 %, `clock_ppq` 1-24, `tN_on` (starts or
  stops at the next bar line), `tN_mute` (immediate), `use_input` (play the Pattern In pattern when one arrived).
- **Pattern.** Data slot `pattern`, edited live in the Sequencer pane; every edit plays on the next step.
- **Wiring.** `t1_pitch` → VCO `pitch`; `t1_gate` → ADSR `gate`; ADSR `envelope` → VCA `gain_cv`; VCO `saw` →
  VCA `audio` → Output. For chords, patch the poly outputs into a poly voice (FM Voice `pitch`/`gate`/`velocity`).
  Demo: `modules/sequencer/demos/first-melody.json`.
