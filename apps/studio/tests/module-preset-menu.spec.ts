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

// eq-presets (workshop): Mix Filter's shipped presets, and saving / deleting your own from the card.
test('Mix Filter offers Sub feed and Rumble cut; a user preset saves, persists, matches and deletes', async ({ page }, testInfo) => {
  await add(page, 'essentials.mix_filter');
  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  await expect(menu(page).locator('option')).toHaveText(['Custom', 'Sub feed', 'Rumble cut']);
  await menu(page).selectOption({ label: 'Sub feed' });
  await settle(page);
  const params = () => page.evaluate(() => window.__wirescapeTest.state().modules.find((m: any) => m.id === 1)?.parameters);
  expect(await params()).toMatchObject({ hp_freq: 25, lp_freq: 90, slope: 1 });
  await expect(page.getByTestId('preset-delete-1')).toBeHidden();

  await page.evaluate(() => window.__wirescapeTest.commitParam(1, 'lp_freq', 70));
  await settle(page);
  await expect(menu(page)).toHaveValue('');
  await page.getByTestId('preset-save-1').click();
  await page.getByTestId('preset-name-1').fill('Sub 70');
  await page.getByTestId('preset-name-1').press('Enter');
  await settle(page);
  await expect(menu(page)).toHaveValue('user:Sub 70');
  await expect(menu(page).locator('optgroup[label="My presets"] option')).toHaveText(['Sub 70']);
  await expect(page.getByTestId('preset-delete-1')).toBeVisible();
  const png = testInfo.outputPath('mix-filter-user-preset.png');
  await page.getByTestId('module-1').screenshot({ path: png });
  await testInfo.attach('Mix Filter card, user preset', { path: png, contentType: 'image/png' });

  // Escape cancels naming without saving.
  await page.getByTestId('preset-save-1').click();
  await page.getByTestId('preset-name-1').fill('Never');
  await page.getByTestId('preset-name-1').press('Escape');
  await expect(menu(page).locator('optgroup option')).toHaveText(['Sub 70']);

  // Persisted: a new card of the same module after a reload lists it and applies it.
  await boot(page);
  await page.evaluate(() => window.__wirescapeTest.addModule('essentials.mix_filter'));
  await settle(page);
  await expect(menu(page).locator('optgroup option')).toHaveText(['Sub 70']);
  await menu(page).selectOption({ label: 'Sub 70' });
  await settle(page);
  expect(await params()).toMatchObject({ hp_freq: 25, lp_freq: 70, slope: 1 });

  await page.getByTestId('preset-delete-1').click();
  await settle(page);
  await expect(menu(page).locator('optgroup')).toHaveCount(0);
  await expect(menu(page)).toHaveValue('');
  expect(await page.evaluate(() => JSON.parse(localStorage.getItem('wirescape.modulePresets.v1')!)))
    .toEqual({ format: 1, modules: {} });
});

test('a module without shipped presets shows only Save until it has one of its own', async ({ page }) => {
  await add(page, 'essentials.lfo');
  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  await page.evaluate(() => window.__wirescapeTest.addModule('essentials.lfo'));
  await settle(page);
  await expect(page.getByTestId('module-presets-2')).toHaveCount(0);
  await page.getByTestId('preset-save-2').click();
  await page.getByTestId('preset-name-2').fill('Mine');
  await page.getByTestId('preset-name-2').press('Enter');
  await settle(page);
  await expect(page.getByTestId('module-presets-2')).toHaveValue('user:Mine');
  await page.getByTestId('preset-delete-2').click();
  await settle(page);
  await expect(page.getByTestId('module-presets-2')).toHaveCount(0);
});
