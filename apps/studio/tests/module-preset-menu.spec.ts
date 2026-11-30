// SPDX-License-Identifier: GPL-3.0-only
import { expect, test, type Page } from '@playwright/test';
import { boot, settle } from './helpers';

// A154 (#930): presets load from modules/<folder>/presets.json into the card-header dropdown.
const menu = (page: Page) => page.getByTestId('module-presets-1');
const add = async (page: Page, type: string) => {
  await boot(page);
  await page.evaluate(t => window.__wirescapeTest.addModule(t), type);
  await settle(page);
};

test('Chaos Lite offers its eight presets, in order, with the values it had in core code', async ({ page }, testInfo) => {
  await add(page, 'essentials.chaos_lite');
  const presets = await page.evaluate(() => window.__wirescapeTest.modulePresets['essentials.chaos_lite']);
  expect(presets.map((p: any) => p.name)).toEqual(['Warm fifth', 'Bent wire', 'Broken bell', 'Slow weather',
    'Basalt drone', 'Glass pluck', 'Iron rain', 'Tide choir']);
  expect(presets[0].params).toEqual({ shape_a: 2, shape_b: 2, detune: 7, body_mix: 0.15, roughness: 0 });
  expect(presets[3].params).toEqual({ lfo_target: 1, lfo_rate: 0.1, lfo_depth: 0.5, drift: 0.8, jitter: 0.2 });
  expect(presets[7].params).toEqual({
    shape_a: 2, shape_b: 2, detune: -4, octave_b: 0, pan_a: -0.4, pan_b: 0.4,
    body_mix: 0.43, feedback: 0.37, damping: 0.68, lfo_rate: 0.14,
    lfo_target: 2, lfo_depth: 0.4, lfo_self: 0.1, cutoff: 4200, level: 0.52,
  });
  await expect(menu(page).locator('option')).toHaveCount(9);
  const png = testInfo.outputPath('chaos-presets-open.png');
  await menu(page).focus();
  await page.getByTestId('module-1').screenshot({ path: png });
  await testInfo.attach('Chaos Lite card, Presets dropdown', { path: png, contentType: 'image/png' });
});

test('GUTTR offers its 11 presets and a module without a file shows no dropdown', async ({ page }, testInfo) => {
  await add(page, 'guttr');
  await expect(menu(page).locator('option')).toHaveCount(12);
  await expect(menu(page).locator('option').nth(1)).toHaveText('Clean voice');
  await menu(page).selectOption({ label: 'Chest growl' });
  await settle(page);
  await expect(menu(page)).toHaveValue('Chest growl');
  const png = testInfo.outputPath('guttr-presets.png');
  await page.getByTestId('module-1').screenshot({ path: png });
  await testInfo.attach('GUTTR card, Presets dropdown', { path: png, contentType: 'image/png' });
  await page.evaluate(() => window.__wirescapeTest.addModule('essentials.lfo'));
  await settle(page);
  await expect(page.getByTestId('module-presets-2')).toHaveCount(0);
});
