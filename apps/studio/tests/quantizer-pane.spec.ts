// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle } from './helpers';

// Quantizer card (variant A, Ring): pick root and scale by name, edit notes, one undo step per gesture.
const params = (page: Page) => page.evaluate(() => {
  const m = window.__wirescapeTest.state().modules.find((x: { id: number }) => x.id === 1);
  return (m?.parameters ?? {}) as Record<string, number>;
});

test('root and scale by name, note edit converts to Custom, undo is one step', async ({ page }, testInfo) => {
  const errors: string[] = [];
  page.on('pageerror', e => errors.push(e.message));
  await boot(page);
  await page.evaluate(() => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: 'essentials.quantizer' }], connections: [],
    ui: { positions: { 1: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Quantizer'));
  await settle(page, 6);
  await expect(page.locator('.qnt-pane')).toBeVisible();
  await expect(page.getByTestId('qnt-title')).toHaveText('C Major');
  await expect(page.getByTestId('qnt-live')).toHaveText('\u2014'); // idle: no readouts yet

  await testInfo.attach('quantizer card', { body: await page.getByTestId('module-1').screenshot(), contentType: 'image/png' });
  await page.getByTestId('qnt-root-2').click();
  await page.getByTestId('qnt-scale').click();
  await page.getByTestId('qnt-scale-4').click();
  await expect(page.getByTestId('qnt-title')).toHaveText('D Dorian');
  let p = await params(page);
  expect(p.root).toBe(2);
  expect(p.scale).toBe(4);

  // D Dorian = D E F G A B C; C# (pitch class 1) is out of scale.
  await page.getByTestId('qnt-note-1').click();
  await expect(page.getByTestId('qnt-title')).toHaveText('Custom');
  p = await params(page);
  expect(p.scale).toBe(13);
  const on = [2, 4, 5, 7, 9, 11, 0, 1]; // D Dorian plus the clicked C#
  for (let k = 0; k < 12; k++) expect(p[`n${k}`], `n${k}`).toBe(on.includes(k) ? 1 : 0);

  await page.getByTestId('undo').click();
  await settle(page);
  await expect(page.getByTestId('qnt-title')).toHaveText('D Dorian');
  p = await params(page);
  expect(p.scale).toBe(4);
  expect(p.root).toBe(2);
  expect(errors).toEqual([]);
});
