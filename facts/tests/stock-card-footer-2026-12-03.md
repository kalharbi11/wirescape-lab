<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Stock-card capture footer overlap

Date: 2026-12-03. Machine: Linux x86_64 Cloud, devices off.
Source: `7c1f5c2` (capture harness); base `7bccf65`.

PR #1352 artifact 15730450458 (run 47119447163), independently inspected in its review comment, has pixel-identical base1/base2 Chaos Lite light captures. Head differs in 1,785 pixels, all in the engine status text rectangle; the DOM/style JSON is identical. Base says RUNNING and head says STARTING.

The harness clips the card with four pixels of padding. The tall Chaos Lite card reaches behind the fixed status bar at the configured viewport. The changed harness grows the viewport to fit the whole card and asserts the padded card bottom is above the status bar.

Local validation at `7c1f5c2`:
- Studio production build: passed.
- `node --test apps/studio/tests-node/compare-cards.test.mjs`: 19 passed, 0 failed.
- Two independent Chaos Lite runs, light and dark: 4 PNG/DOM files compared, 0 differences.
- Full catalogue, light and dark: both test bodies passed, including the footer-clearance assertion on every card.

The local Playwright runner stalled before executing tests. A temporary direct Playwright driver executed the spec's test bodies against the built Studio localhost server with system Chromium. This is local evidence, not a hosted CI result. No audio/MIDI devices were used.

# Must-pass trust exports

After #1356 merged (`8c55a64`), run 47177236356 job 144506339052 at PR #1363 head `70474bf`, and run 47177345626 job 144506729060 at PR #1354 head `e839505`, still exit 2 before running commands. Both logs show empty `OWNER_LOGIN` and `APP_SLUG` values and `trust configuration missing`. The GitHub integration returns HTTP 403 for both repository-variable and agents-environment-variable list endpoints; variable configuration was not readable or changed in this session.
