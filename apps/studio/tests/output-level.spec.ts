// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot } from './helpers';

// Settings › Audio › Output level (capability outputGain, workshop output-level).

const calls = (page: import('@playwright/test').Page) =>
  page.evaluate(() => (window.__wirescapeTest.engineObject() as any).outputGainCalls as number[]);

test('OL1: Output level starts at 0 dB, sends a change, shows it, and 0 dB resets', async ({ page }) => {
  await boot(page);
  await page.getByTestId('open-settings').click();
  const slider = page.getByTestId('audio-level');
  await expect(slider).toBeVisible();
  await expect(slider).toHaveValue('0');
  await expect(page.getByTestId('audio-level-db')).toHaveText('0.0 dB');
  await slider.fill('-6');
  await slider.dispatchEvent('change');
  await expect(page.getByTestId('audio-level-db')).toHaveText('−6.0 dB');
  expect((await calls(page)).at(-1)).toBe(-6);
  expect(await page.evaluate(() => (window.__wirescapeTest.engineObject() as any).status.audio.outputGainDb)).toBe(-6);
  await page.getByTestId('audio-level-reset').click();
  await expect(slider).toHaveValue('0');
  expect((await calls(page)).at(-1)).toBe(0);
});

test('OL2: the slider shows the engine level when Settings opens', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => (window.__wirescapeTest.engineObject() as any).setOutputGain(4.5));
  await page.getByTestId('open-settings').click();
  await expect(page.getByTestId('audio-level')).toHaveValue('4.5');
  await expect(page.getByTestId('audio-level-db')).toHaveText('+4.5 dB');
});

test('OL3: no level control without the outputGain capability', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => { (window.__wirescapeTest.engineObject() as any).setOutputGain = undefined; });
  await page.getByTestId('open-settings').click();
  await expect(page.getByTestId('audio-buffer')).toBeVisible();
  await expect(page.getByTestId('audio-level')).toHaveCount(0);
});
