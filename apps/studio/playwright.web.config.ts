// SPDX-License-Identifier: GPL-3.0-only
import { defineConfig, devices } from '@playwright/test';

/**
 * Web demo tests: need public/web/wirescape.wasm (built by the web-demo workflow).
 * Every spec runs on Chromium (the system or runner browser, WIRESCAPE_CHROMIUM) and on
 * Playwright's own Firefox build (`npx playwright install firefox`). Pick one with --project.
 */
const executablePath = process.env.WIRESCAPE_CHROMIUM ?? '/opt/pw-browsers/chromium';
const base = process.env.WIRESCAPE_BASE ?? '/';
/** Set to test an already deployed site (the workflow's post-deploy check) instead of a local build. */
const live = process.env.WIRESCAPE_LIVE_URL;
const viewport = { width: 1600, height: 900 };

export default defineConfig({
  testDir: './tests-web',
  timeout: 60_000,
  expect: { timeout: 15_000 },
  workers: 1,
  reporter: [['list']],
  use: {
    baseURL: live ?? 'http://localhost:4174' + base,
    headless: true,
    trace: 'off',
  },
  projects: [
    {
      name: 'chromium',
      use: {
        ...devices['Desktop Chrome'], viewport,
        launchOptions: { executablePath, args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required',
          // Devices off: fake media devices and no permission prompts.
          '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream'] },
      },
    },
    {
      name: 'firefox',
      use: {
        ...devices['Desktop Firefox'], viewport,
        // The same policy as the Chromium flags: audio may start without a gesture, fake media
        // devices, no permission prompts. Web MIDI is always mocked by the specs that use it.
        launchOptions: { firefoxUserPrefs: {
          'media.autoplay.default': 0, 'media.autoplay.block-webaudio': false,
          'media.navigator.streams.fake': true, 'media.navigator.permission.disabled': true,
        } },
      },
    },
  ],
  webServer: live ? undefined : {
    command: 'VITE_WIRESCAPE_WEB=1 npm run build && npx vite preview --port 4174',
    url: 'http://localhost:4174' + base,
    reuseExistingServer: false,
    timeout: 180_000,
  },
});
