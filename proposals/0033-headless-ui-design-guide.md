<!-- SPDX-License-Identifier: GPL-3.0-only -->
# 0033: Headless Player UI design guide: what a design may assume

**Status:** accepted contract (Architect, 2026-12-01, for #939 item 3; A190, first filed as "A188" in PR #1123).
**Where the work lands:** `kalharbi11/wirescape-headless`, under that repository's AGENTS.md (a different
session reviews every PR). Lab builders cannot push there: the Codex lead or the owner's headless session
writes it. Design and layout judgement: the Claude reviewer under `needs/design-review`.

## 1. The deliverable
`docs/guides/UI_DESIGN.md`, linked from `docs/UI_GUIDE.md`, written for the owner working with an
independent agent on a menu design. It is a guide, not code. It adds no command, event, field or code to
the Player API. At most 200 lines.

## 2. Baseline a design may assume
- **The API at the pin the guide names.** The guide states the headless commit and `state.api` it was
  written against (today `289f070`, API `1.1`; #978 may bump it first). Everything a design reads or sends
  is in `docs/API.md` and the schema at that commit: `GET /api/v1/state`, `POST /api/v1/command`, the SSE
  stream `GET /api/v1/events` (`state`, `values` ≤ 30 Hz, `status` ≤ 4 Hz, `controller` only on request).
- **Nothing from lab `main` that the pin does not serve.** A feature the design wants and the pin lacks is
  written as "needs API 1.x: …" and is a request for a headless task, never a workaround in the page.
- **Clients ignore what they do not know** (API "Versioning"); a design never depends on an unknown field.

## 3. Rules a design must keep
1. The page never touches audio, the engine or its restart. It sends commands and draws what SSE says.
   It does not invent state: a press shows pending until the next `state` or `values` event.
2. Patches play without a script and without the page. Closing the page changes no sound.
3. Every refusal (`ok:false`) is shown with its `code` and `message`; `unavailable` reads as "not now".
4. Panic stays visible on every screen. Engine state (`starting|running|restarting|stalled|stopped`) is
   always visible.
5. 800 × 480 touch first: targets at least 48 × 48 CSS px, no hover-only action, no horizontal document
   scroll. Encoders and buttons are optional extras, never required.
6. A client that falls 256 events behind reconnects and redraws from the first `state`.

## 4. What the guide contains, in order
1. What the API can and cannot show (from §2), as a table a non-programmer can read.
2. The rules of §3.
3. A menu-structure template: setlist, pages, controls, macros, scripts, status, panic, settings
   (audio, MIDI). For each screen: which state fields and commands it uses.
4. Two or three structure alternatives (for example tabs, a setlist-first stack, a performance page
   with a drawer), each with what it costs and what it closes off. The owner picks; the guide does not.
5. How to build and review a design with no hardware: the fake Player, `fake.inject` for crash, stall and
   controller cases, Playwright screenshots at 800 × 480, the existing smoke test.
6. One worked example that is a second design, not the reference UI.

## 5. Evidence and limits
- Device-off only. Hardware results (Pi smoke, soak, knob latency, UI cost) stay unmeasured until the owner
  runs them; the guide never says "tested on hardware".
- Done when: the guide exists at the named pin, every command and field it names exists in that pin's
  schema (a reviewer checks by search), the worked example passes the existing smoke test against the fake
  Player, and the Claude reviewer has posted a `## Design review`.

**Overturned by** the owner choosing a different home for UI design work, or an API v2.

Signed: claude-architect, 2026-12-01
