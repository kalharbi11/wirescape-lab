// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';

/** Browsers (iOS above all) stop the AudioContext on their own; the web app must bring it back. */
type Bridge = { context: AudioContext; peak: number; send(m: Record<string, unknown>): void };
const state = (page: Page) => page.evaluate(() =>
  (window as unknown as { __wirescapeWeb: Bridge }).__wirescapeWeb.context.state);

async function start(page: Page) {
  await page.goto('./');
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
  await expect.poll(() => state(page)).toBe('running');
}

test('audio the browser suspends resumes by itself while the page is visible', async ({ page }) => {
  await start(page);
  await page.evaluate(() => (window as unknown as { __wirescapeWeb: Bridge }).__wirescapeWeb.context.suspend());
  await expect.poll(() => state(page)).toBe('running');
  await page.evaluate(() => (window as unknown as { __wirescapeWeb: Bridge }).__wirescapeWeb
    .send({ v: 0, id: 'resume-on', type: 'noteOn', note: 60, velocity: 1 }));
  await expect.poll(() => page.evaluate(() =>
    (window as unknown as { __wirescapeWeb: Bridge }).__wirescapeWeb.peak)).toBeGreaterThan(0.001);
});

test('when only a tap may resume audio, a notice says so and the tap brings sound back', async ({ page }) => {
  await start(page);
  // Like iOS outside a gesture: resume() does nothing until the user taps.
  await page.evaluate(async () => {
    const ctx = (window as unknown as { __wirescapeWeb: Bridge }).__wirescapeWeb.context;
    const real = ctx.resume.bind(ctx);
    let allowed = false;
    window.addEventListener('pointerdown', () => { allowed = true; }, { capture: true });
    ctx.resume = () => (allowed ? real() : Promise.resolve());
    await ctx.suspend();
  });
  await expect(page.getByTestId('web-audio-paused')).toBeVisible();
  expect(await state(page)).toBe('suspended');
  await page.getByTestId('web-audio-paused').click();
  await expect.poll(() => state(page)).toBe('running');
  await expect(page.getByTestId('web-audio-paused')).toHaveCount(0);
});

test('Settings describes browser audio instead of calling it unavailable', async ({ page }) => {
  await start(page);
  await page.getByTestId('open-settings').click();
  await expect(page.getByTestId('audio-web-output')).toContainText('Browser audio');
  await expect(page.getByTestId('audio-no-devices')).toHaveCount(0);
});
